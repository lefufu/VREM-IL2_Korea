///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
//  function for texture management
// ----------------------------------------------------------------------------------------
// 
// (c) Lefuneste.
//
// All rights reserved.
// https://github.com/xxx
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met :
//
//  * Redistributions of source code must retain the above copyright notice, this
//	  list of conditions and the following disclaimer.
//
//  * Redistributions in binary form must reproduce the above copyright notice,
//    this list of conditions and the following disclaimer in the documentation
//    and / or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
// DISCLAIMED.IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
// FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
// DAMAGES(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
// OR TORT(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
// 
// This software is using part of code or algorithms provided by
// * Crosire https://github.com/crosire/reshade  
// * FransBouma https://github.com/FransBouma/ShaderToggler
// * ShortFuse https://github.com/clshortfuse/renodx
// 
/////////////////////////////////////////////////////////////////////////

#include <reshade.hpp>
#include <shared_mutex>
#include <atomic>
#include <vector>
#include <sstream>

#include "loader_addon_shared.h"
#include "addon_functions.h"
#include "addon_objects.h"
#include "addon_logs.h"

using namespace reshade::api;

static std::shared_mutex g_tex_mutex;                 // draws are recorded by several threads
static std::atomic<uint64_t> g_frame{ 0 };
static std::atomic<uint64_t> g_last_src[TEXCOUNT];    // fallback : last source copied for each slot

static resource      g_dummy = {};
static resource_view g_dummy_view = {};               // bound in the slots without copy


// *******************************************************************************************************
/// inject texture for techniques
void vrem_tex_bind_technique(command_list* cmd)
{
	effect_runtime* runtime = g_shared_state->runtime;
	if (runtime == nullptr) return;

	const CmdData* const data = cmd->get_private_data<CmdData>();
	if (data == nullptr) return;
	const auto& st = *data;

	resource_view views[TEXCOUNT] = {};
	{
		std::shared_lock lock(g_tex_mutex);

		for (uint32_t slot = 0; slot < (uint32_t)TEXCOUNT; ++slot)
			if (const resource_DS_copy* c = find_slot_copy(st, slot))
				views[slot] = c->texresource_view;
	}

	for (uint32_t slot = 0; slot < (uint32_t)TEXCOUNT; ++slot) {
		const char* name = TEX_SLOT_BINDINGS[slot].semantic;
		// if (name == nullptr || views[slot].handle == 0 || views[slot].handle == g_bound_view[slot]) continue;
		if (name == nullptr || views[slot].handle == 0) continue;
		runtime->update_texture_bindings(name, views[slot], views[slot]);
		//g_bound_view[slot] = views[slot].handle;
	}
}

//*******************************************************************************
// find texture info for a slot
const resource_DS_copy* find_slot_copy(const CmdData& st, uint32_t slot)
{
	uint64_t src = st.slot_src[slot];                 // source copied in this command list
	if (src == 0) src = g_last_src[slot].load();      // otherwise the last one copied for this slot
	if (src == 0) return nullptr;

	auto it = a_shared.mod_textures.find(src);
	return (it != a_shared.mod_textures.end() && it->second.copied) ? &it->second : nullptr;
}


//*******************************************************************************
// root descriptors (SetGraphicsRoot*View) pushed by the game : keep the last one of each root parameter.
// Call it from the push_descriptors event handler, before any return.
void track_root_descriptors(command_list* cmd, pipeline_layout layout, uint32_t param_index, const descriptor_table_update& update)
{
	if (param_index >= ROOT_PARAM_MAX || update.count == 0 || update.descriptors == nullptr) return;

	CmdData* const data = cmd->get_private_data<CmdData>();
	if (data == nullptr) return;
	auto& rd = data->root_desc[param_index];

	rd.layout = layout;
	rd.type = update.type;
	rd.valid = false;

	if (update.type == descriptor_type::constant_buffer) {
		rd.range = static_cast<const buffer_range*>(update.descriptors)[0];
		rd.valid = rd.range.buffer.handle != 0;
	}
	else if (update.type == descriptor_type::shader_resource_view) {
		rd.view = static_cast<const resource_view*>(update.descriptors)[0];
		rd.valid = rd.view.handle != 0;
	}
}

//*******************************************************************************
// 1x1 texture : an empty slot of the SRV array must still point to a valid descriptor
static bool ensure_dummy(device* dev)
{
	if (g_dummy_view.handle != 0) return true;

	const resource_desc d(1, 1, 1, 1, format::r8g8b8a8_unorm, 1, memory_heap::default_, resource_usage::shader_resource);
	if (!dev->create_resource(d, nullptr, resource_usage::shader_resource, &g_dummy)) return false;
	if (!dev->create_resource_view(g_dummy, resource_usage::shader_resource,
		resource_view_desc(resource_view_type::texture_2d, format::r8g8b8a8_unorm, 0, 1, 0, 1), &g_dummy_view)) {
		dev->destroy_resource(g_dummy);
		g_dummy = {};
		return false;
	}
	return true;
}

static void destroy_copy(device* dev, resource_DS_copy& c)
{
	if (c.texresource_view.handle != 0) dev->destroy_resource_view(c.texresource_view);
	if (c.texresource.handle != 0)      dev->destroy_resource(c.texresource);
	c = {};
}

// the copy of a source is reused as long as size and format do not change
// (caller holds g_tex_mutex in unique mode)
static bool ensure_copy(device* dev, command_queue* queue, resource_DS_copy& c, const resource_desc& src)
{
	if (c.texresource.handle != 0 && c.width == src.texture.width &&
		c.height == src.texture.height && c.fmt == src.texture.format)
		return true;

	if (c.texresource.handle != 0) {                   // handle reused by another resource : rare
		if (queue) queue->wait_idle();                 // frames in flight may still read the old copy
		destroy_copy(dev, c);
	}

	resource_desc d = src;
	d.heap = memory_heap::default_;
	d.usage = resource_usage::shader_resource | resource_usage::copy_dest;
	d.flags = resource_flags::none;

	if (!dev->create_resource(d, nullptr, resource_usage::shader_resource, &c.texresource)) return false;

	// typeless source (depth, ...) : the SRV needs a typed format
	const format srv_fmt = format_to_default_typed(src.texture.format);
	if (!dev->create_resource_view(c.texresource, resource_usage::shader_resource,
		resource_view_desc(resource_view_type::texture_2d, srv_fmt, 0, 1, 0, 1), &c.texresource_view)) {
		dev->destroy_resource(c.texresource);
		c = {};
		return false;
	}
	c.dx12_copy = true;
	c.width = src.texture.width; c.height = src.texture.height; c.fmt = src.texture.format;
	return true;
}

// src_state = state of the source at this point of the frame
//   SRV bound for a draw  -> resource_usage::shader_resource
static void copy_source(command_list* cmd, uint32_t slot, resource src, resource_usage src_state)
{
	device* dev = cmd->get_device();
	const resource_desc sd = dev->get_resource_desc(src);
	if (sd.type != resource_type::texture_2d) return;
	if (sd.texture.samples > 1) {
		static bool logged = false;
		if (!logged) { logged = true; reshade::log::message(reshade::log::level::info, "addon - copy_texture : MSAA source skipped; "); }
		return;
	}

	command_queue* queue = g_shared_state->runtime ? g_shared_state->runtime->get_command_queue() : nullptr;

	std::unique_lock lock(g_tex_mutex);

	resource_DS_copy& c = a_shared.mod_textures[src.handle];           // key = source handle
	if (!ensure_copy(dev, queue, c, sd)) {
		a_shared.mod_textures.erase(src.handle);
		return;
	}

	cmd->barrier(src, src_state, resource_usage::copy_source);
	cmd->barrier(c.texresource, resource_usage::shader_resource, resource_usage::copy_dest);
	cmd->copy_resource(src, c.texresource);
	cmd->barrier(c.texresource, resource_usage::copy_dest, resource_usage::shader_resource);
	cmd->barrier(src, resource_usage::copy_source, src_state);

	c.copied = true;
	c.last_frame = g_frame.load();

	// which source feeds this slot in this pass (command list), and fallback for other command lists
	if (CmdData* const data = cmd->get_private_data<CmdData>())
		data->slot_src[slot] = src.handle;

	g_last_src[slot] = src.handle;
}

//*******************************************************************************
// layout of the pipeline being drawn (same rule as find_bound_descriptor)
static uint64_t current_layout_handle(CmdData& st)
{
	uint64_t layout_handle = 0;
	{
		auto& cbd = g_shared_state->VREM_cb;
		std::shared_lock lk(cbd.mutex);
		auto pl = cbd.pipeline_layout.find(st.pipeline.handle);
		if (pl != cbd.pipeline_layout.end()) layout_handle = pl->second;
	}
	return layout_handle ? layout_handle : st.layout.handle;
}

//*******************************************************************************
// SRV registers (space, reg) declared by the layout, sorted. Our own SRV array (TEXSPACE) is excluded.
static bool layout_srv_list(uint64_t layout_handle, std::vector<std::pair<uint32_t, uint32_t>>& out)
{
	auto& vp = g_shared_state->VREM_pipelines;
	std::shared_lock lk(vp.layouts_mutex);
	auto it = vp.saved_layouts.find(layout_handle);
	if (it == vp.saved_layouts.end()) return false;

	for (const saved_layout_param& sp : it->second.params) {
		if (sp.type == pipeline_layout_param_type::descriptor_table ||
			sp.type == pipeline_layout_param_type::descriptor_table_with_flags) {

			for (const saved_descriptor_range& rg : sp.ranges) {
				if (rg.type != descriptor_type::shader_resource_view) continue;
				if (rg.count > 64 || rg.dx_register_space == (uint32_t)TEXSPACE) continue;   // unbounded array / ours
				for (uint32_t k = 0; k < rg.count; ++k)
					out.emplace_back(rg.dx_register_space, rg.dx_register_index + k);
			}
		}
		else if (sp.type == pipeline_layout_param_type::push_descriptors &&
			sp.push_descriptors.type == descriptor_type::shader_resource_view &&
			sp.push_descriptors.dx_register_space != (uint32_t)TEXSPACE) {
			out.emplace_back(sp.push_descriptors.dx_register_space, sp.push_descriptors.dx_register_index);
		}
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return true;
}


//*******************************************************************************
// called from the draw events : copy the textures bound by the marker shader, one per slot.
// In VR the bound texture differs for each eye : each pass copies its own source.
void vrem_copy_at_draw(command_list* cmd)
{
	CmdData* const data = cmd->get_private_data<CmdData>();
	if (data == nullptr) return;
	auto& st = *data;

	if (st.copy_count == 0) return;

	const uint32_t count = st.copy_count;
	st.copy_count = 0;                                 // once per bind

	device* dev = cmd->get_device();

	// SRV of the layout of the pipeline being drawn
	std::vector<std::pair<uint32_t, uint32_t>> srv;    // (space, register)
	layout_srv_list(current_layout_handle(st), srv);
	const int32_t n = (int32_t)srv.size();

	uint32_t applied = 0;

	for (uint32_t i = 0; i < count; ++i) {

		const tex_copy_def req = st.copy_req[i];

		if (req.srv_count != 0 && req.srv_count != (uint32_t)n) continue;   // rule of another variant

		const int32_t idx = req.src_index >= 0 ? req.src_index : n + req.src_index;
		if (idx < 0 || idx >= n) continue;                                   // out of the list : not applicable

		const uint32_t space = srv[idx].first;
		const uint32_t reg = srv[idx].second;
		++applied;

		tracked_descriptor t;
		if (!find_bound_descriptor(cmd, descriptor_type::shader_resource_view, reg, space, t) || t.view.handle == 0)
		{
			static bool logged[TEXCOUNT] = {};
			if (!logged[req.slot]) {
				logged[req.slot] = true;
#ifdef _DEBUG
				std::stringstream s;
				s << "addon - copy_texture : slot " << req.slot << " index " << req.src_index
					<< " -> t" << reg << " space" << space << " not bound; ";
				reshade::log::message(reshade::log::level::info, s.str().c_str());
#endif
			}
			continue;
		}

		const resource src = dev->get_resource_from_view(t.view);
		if (src.handle == 0) continue;

		copy_source(cmd, req.slot, src, resource_usage::shader_resource);

		static int n2 = 0;
#ifdef _DEBUG
		if (n2++ < 10) {
			std::stringstream s;
			s << "addon - copy_texture : slot " << req.slot << " <- index " << req.src_index
				<< " (t" << reg << ", layout SRV count=" << n << ") src res 0x" << std::hex << src.handle << "; ";
			reshade::log::message(reshade::log::level::info, s.str().c_str());
		}
#endif
	}

	if (applied == 0) {
		static int n3 = 0;
#ifdef _DEBUG
		if (n3++ < 5) {
			std::stringstream s;
			s << "addon - copy_texture : no rule matches this pipeline (layout SRV count=" << n << "); ";
			reshade::log::message(reshade::log::level::info, s.str().c_str());
		}
#endif
	}
}
//*******************************************************************************
// called from the draw events : give the copies of the current pass to the consumer shader
void vrem_tex_push(command_list* cmd)
{
	CmdData* const data = cmd->get_private_data<CmdData>();
	if (data == nullptr) return;
	auto& st = *data;

	if (!st.tex_active) return;

	device* dev = cmd->get_device();

	resource_view views[TEXCOUNT] = {};
	bool any = false;
	{
		std::shared_lock lock(g_tex_mutex);
		for (uint32_t slot = 0; slot < (uint32_t)TEXCOUNT; ++slot) {
			/*
			uint64_t src = st.slot_src[slot];                 // source copied in this command list
			if (src == 0) src = g_last_src[slot].load();      // otherwise the last one copied for this slot
			if (src == 0) continue;

			auto it = a_shared.mod_textures.find(src);
			if (it != a_shared.mod_textures.end() && it->second.copied) {
				views[slot] = it->second.texresource_view;
				any = true;
			}
			*/
			if (const resource_DS_copy* copy = find_slot_copy(st, slot)) {
				views[slot] = copy->texresource_view;
				any = true;
			}

		}
	}
	if (!any) return;

	if (!ensure_dummy(dev)) return;
	for (auto& v : views)
		if (v.handle == 0) v = g_dummy_view;

	descriptor_table_update upd = {};
	upd.binding = 0;
	upd.count = TEXCOUNT;
	upd.type = descriptor_type::shader_resource_view;
	upd.descriptors = views;

	cmd->push_descriptors(shader_stage::pixel, st.tex_layout, st.tex_index, upd);

	static int n = 0;
#ifdef _DEBUG
	if (n++ < 5) {
		std::stringstream s;
		s << "addon - tex push : layout=0x" << std::hex << st.tex_layout.handle << std::dec
			<< " param_index=" << st.tex_index << "; ";
		reshade::log::message(reshade::log::level::info, s.str().c_str());
	}
#endif
}

//*******************************************************************************
// at each present : destroy the copies of sources that are not refreshed anymore
void vrem_texture_copy_frame(device* dev, command_queue* queue)
{
	constexpr uint64_t MAX_AGE = 300;               // frames
	const uint64_t frame = ++g_frame;

	std::vector<uint64_t> old;
	{
		std::shared_lock lock(g_tex_mutex);
		for (const auto& [src, c] : a_shared.mod_textures)
			if (c.dx12_copy && frame - c.last_frame > MAX_AGE) old.push_back(src);
	}
	if (old.empty()) return;

	if (queue) queue->wait_idle();                  // rare : only when a source disappeared

	std::unique_lock lock(g_tex_mutex);
	for (uint64_t src : old) {
		auto it = a_shared.mod_textures.find(src);
		if (it == a_shared.mod_textures.end()) continue;
		destroy_copy(dev, it->second);
		a_shared.mod_textures.erase(it);
		for (auto& l : g_last_src)
			if (l.load() == src) l = 0;
	}
}

//*******************************************************************************
// reload or device destroyed : the GPU may still read the copies
void release_texture_copies(device* dev, command_queue* queue)
{
	if (dev == nullptr) return;
	if (queue) queue->wait_idle();

	std::unique_lock lock(g_tex_mutex);
	for (auto it = a_shared.mod_textures.begin(); it != a_shared.mod_textures.end(); ) {
		if (it->second.dx12_copy) {
			destroy_copy(dev, it->second);
			it = a_shared.mod_textures.erase(it);
		}
		else ++it;
	}
	for (auto& l : g_last_src) l = 0;

	if (g_dummy_view.handle != 0) dev->destroy_resource_view(g_dummy_view);
	if (g_dummy.handle != 0)      dev->destroy_resource(g_dummy);
	g_dummy_view = {};
	g_dummy = {};
}

//*******************************************************************************
// copied textures : the marker shader copies at its draw, the consumer receives the copies at its draw
void vrem_tex_prepare(CmdData& st, const pipeline& pipe, const FilteredPipelineData& data)
{
	bool inject = false;
	for (const auto& def : data.shader_definitions)
	{
		//DISABLED
		if (def.action & action_injectText) inject = true;
		
		//DISABLED
		if (def.action & action_get_text)
		//if (0 == 1)
		{
			//if (a_shared.cb_inject_values.inCockpit)
			{
				for (const tex_copy_def& c : def.tex_copies)
				{
					if (c.slot >= (uint32_t)TEXCOUNT || st.copy_count >= COPY_REQ_MAX) continue;
					st.copy_req[st.copy_count++] = c;
				}
			}
			/* else
			{
				if (g_shared_state->debug_log && flag_capture)
				{
					std::stringstream s;
					s << " *** addon - vrem_tex_prepare, texture côpy skipped as in cockipt false;";
					reshade::log::message(reshade::log::level::info, s.str().c_str());
				}
			} */

		}
	}

	if (!inject) return;

	auto& cb = g_shared_state->VREM_cb;
	std::shared_lock lock(cb.mutex);

	auto pl = cb.pipeline_layout.find(pipe.handle);
	if (pl == cb.pipeline_layout.end()) return;
	auto li = cb.layout_tex_index.find(pl->second);
	if (li == cb.layout_tex_index.end()) return;

	st.tex_layout.handle = pl->second;
	st.tex_index = li->second;
	st.tex_active = true;
}