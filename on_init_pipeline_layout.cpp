
///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
//  on_init_pipeline_layout : called once per game session, initialize pipeline layout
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
#include <unordered_map>


#include "loader_addon_shared.h"
#include "addon_functions.h"
#include "addon_objects.h"
#include "addon_logs.h"

#include "to_string.hpp"


using namespace reshade::api;

//----------------------------------------------------------------------------------------
// Saves the exact HLSL register/space <-> root parameter mapping of a pipeline_layout.
// Call this from the reshade::addon_event::init_pipeline_layout hook.
// This is the function that gives you the "clean" mapping that bind_descriptor_table
// cannot provide (it only knows heap offsets, not HLSL registers).
void save_pipeline_layout_in_list(
    reshade::api::device* device,
    uint32_t param_count,
    const reshade::api::pipeline_layout_param* params,
    reshade::api::pipeline_layout layout) {

    // already known (a layout can be reused by several pipelines): nothing to do
    if (g_shared_state->VREM_pipelines.saved_layouts.count(layout.handle) > 0)
        return;

    saved_pipeline_layout entry;
    entry.device = device;
    entry.layout = layout;
    entry.params.resize(param_count);

    for (uint32_t i = 0; i < param_count; i++) {
        const auto& p = params[i];
        entry.params[i].type = p.type;

        switch (p.type) {
        case reshade::api::pipeline_layout_param_type::descriptor_table:
        case reshade::api::pipeline_layout_param_type::descriptor_table_with_static_samplers: {

            const uint32_t range_count = p.descriptor_table.count;
            entry.params[i].ranges.resize(range_count);

            for (uint32_t r = 0; r < range_count; r++) {
                const auto& range = p.descriptor_table.ranges[r];
                entry.params[i].ranges[r] = saved_descriptor_range{
                    range.type,
                    range.dx_register_index,
                    range.dx_register_space,
                    range.count,
                    range.visibility
                };

            }
            break;
        }

        case reshade::api::pipeline_layout_param_type::push_constants: {
            entry.params[i].push_constants = p.push_constants;
            break;
        }

        case reshade::api::pipeline_layout_param_type::push_descriptors: {
            entry.params[i].push_descriptors = p.push_descriptors;
            break;
        }

        default:
            break;
        }
    }

    g_shared_state->VREM_pipelines.saved_layouts.emplace(layout.handle, std::move(entry));
}




#ifdef _DEBUG
extern "C" {
#endif

    // *******************************************************************************************************
    /// create_CB_layout()
    ///  create a CB layout for CB created or modified by VREM 


    //*******************************************************************************
    VREM_EXPORT void vrem_on_init_pipeline_layout(device* dev, uint32_t paramCount, const pipeline_layout_param* params, pipeline_layout layout) {

#if _DEBUG_LOGS
        //very verobse and also displayed in pipeline
        //log_init_pipeline_layout(paramCount, params, layout);

#endif
        if (layout.handle == 0 || paramCount == 0) return;

        // only used in log at this stage of VREM
        save_pipeline_layout_in_list(dev, paramCount, params, layout);

        auto is_cb = [](const pipeline_layout_param& q) {
            return q.type == pipeline_layout_param_type::push_descriptors
                && q.push_descriptors.type == descriptor_type::constant_buffer
                && q.push_descriptors.dx_register_index == (uint32_t)CBINDEX
                && q.push_descriptors.dx_register_space == (uint32_t)CBSPACE; };
        auto is_tex = [](const pipeline_layout_param& q) {
            return q.type == pipeline_layout_param_type::push_descriptors
                && q.push_descriptors.type == descriptor_type::shader_resource_view
                && q.push_descriptors.dx_register_index == (uint32_t)RVINDEX
                && q.push_descriptors.dx_register_space == (uint32_t)TEXSPACE; };

        // a modified layout ends with [CB, SRV array]
        const bool ours = paramCount >= 2 && is_cb(params[paramCount - 2]) && is_tex(params[paramCount - 1]);

        auto& cb = g_shared_state->VREM_cb;
        {
            std::unique_lock lock(cb.mutex);
            if (ours) {
                cb.layout_param_index[layout.handle] = paramCount - 2;
                cb.layout_tex_index[layout.handle] = paramCount - 1;
            }
            else {
                // handle reused by a layout that is not ours : remove the old entries
                cb.layout_param_index.erase(layout.handle);
                cb.layout_tex_index.erase(layout.handle);
            }
        }

#if _DEBUG_LOGS
        if (ours) {
            std::stringstream s;
            s << "addon - init_pipeline_layout : layout 0x" << std::hex << layout.handle << std::dec
                << " cb_index=" << (paramCount - 2) << " tex_index=" << (paramCount - 1) << "; ";
            reshade::log::message(reshade::log::level::info, s.str().c_str());
        }
#endif
    }
#ifdef _DEBUG
}
#endif


