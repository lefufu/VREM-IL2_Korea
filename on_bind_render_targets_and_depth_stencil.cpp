
///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
// on_bind_render_targets_and_depth_stencil : store render target for technique rendering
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

#ifdef _DEBUG
extern "C" {
#endif
	//*******************************************************************************
	VREM_EXPORT void vrem_on_bind_render_targets_and_depth_stencil(command_list* cmd_list, uint32_t count, const resource_view* rtvs, resource_view dsv)
	{

		//reshade::log::message(reshade::log::level::info, "***** addon - vrem_on_bind_render_targets_and_depth_stencil started");
			
#ifdef _DEBUG
		// Save the first render target view for technique rendering if not already done
		if (count > 0 && rtvs != nullptr && flag_capture)
		{
			a_shared.g_current_rtv = rtvs[0];
		}

#endif
		CmdData* const data = cmd_list->get_private_data<CmdData>();
		if (data == nullptr) return;
		auto& st = *data;

#ifdef _DEBUG
		// ************************************************************************************************
		// export of all render targets when the option is active (independent of shader actions).
		// The set of render targets bound before is exported when it changes, if it has been drawn,
		// so the content is the result of the pass.
		if (g_shared_state->save_rt_flag && flag_capture)
		{
			const uint32_t n = (rtvs != nullptr) ? (count < CmdData::RT_EXPORT_MAX ? count : CmdData::RT_EXPORT_MAX) : 0;

			bool same = (n == st.rt_cur_count);
			for (uint32_t i = 0; same && i < n; ++i)
				same = (rtvs[i].handle == st.rt_cur[i].handle);

			if (!same)
			{
				if (st.rt_drawn && st.rt_cur_count > 0)
					export_render_targets(cmd_list, st.rt_cur, st.rt_cur_count, st.rt_last_pipeline);

				st.rt_drawn = false;
				st.rt_last_pipeline = 0;
				st.rt_cur_count = n;
				for (uint32_t i = 0; i < n; ++i) st.rt_cur[i] = rtvs[i];
			}
		}
		else
		{
			st.rt_cur_count = 0;
			st.rt_drawn = false;
			st.rt_last_pipeline = 0;
		}
#endif
		
		// ************************************************************************************************
		// copy render target if tracking	
		// 
		// 
		// if (a_shared.track_for_render_target && a_shared.count_display > -1 && !a_shared.cb_inject_values.mapMode && count > 0 && (a_shared.VREM_setting[SET_TECHNIQUE]))
		//if (a_shared.track_for_render_target && a_shared.count_display > -1 && count > 0 && ( (a_shared.VREM_setting[SET_TECHNIQUE] && g_shared_state->technique_enabled) || (a_shared.VREM_setting[SET_MISC] && a_shared.cb_inject_values.maskLabels)))
		// if (a_shared.track_for_render_target && a_shared.count_display > -1 && count > 0)


		if (st.track_RT)
		//if (a_shared.trackRT)
		{
			//hanlde cases with rendere target null
			if (count > 0 && rtvs != nullptr && rtvs[0].handle != 0)
				//if (rtvs[0].handle != 0 && dsv != 0)
			{
				saved_RenderTargetView RTView;
				// only first render target view to get
				device* dev = cmd_list->get_device();
				resource scr_resource = dev->get_resource_from_view(rtvs[0]);

				if (scr_resource.handle != 0)
				{
					resource_desc src_resource_desc = dev->get_resource_desc(scr_resource);

					// get information of render target
					/*last_RTV_saved.copied = true;
					last_RTV_saved.RV = rtvs[0];
					last_RTV_saved.width = src_resource_desc.texture.width;
					last_RTV_saved.height = src_resource_desc.texture.height;
					*/
					st.last_RTV_saved.copied = true;
					st.last_RTV_saved.RV = rtvs[0];
					st.last_RTV_saved.width = src_resource_desc.texture.width;
					st.last_RTV_saved.height = src_resource_desc.texture.height;

					/*
					a_shared.last_RTV_saved.copied = true;
					a_shared.last_RTV_saved.RV = rtvs[0];
					a_shared.last_RTV_saved.width = src_resource_desc.texture.width;
					a_shared.last_RTV_saved.height = src_resource_desc.texture.height;

					a_shared.cb_inject_values.renderTX = src_resource_desc.texture.width;
					a_shared.cb_inject_values.renderTY = src_resource_desc.texture.height;
					*/

#if _DEBUG_LOGS  			
					log_renderTarget_depth(count, rtvs, dsv, cmd_list, current_RTV_handle);
#endif			
				}
				else
				{
					log_empy_render_target();
				}
			}
			else
				log_empy_render_target();


		}

		// ************************************************************************************************
		// engage technique rendering if requested

		if (st.injectRT_in_next_bindRT && a_shared.VREM_setting[SET_TECHNIQUE])
		{
			st.injectRT_in_next_bindRT = false;
			render_technique(a_shared.count_display, cmd_list);

		}


		// ************************************************************************************************
		// log for shader hunting
		if (g_shared_state->shader_hunter)
		{
#if _DEBUG_LOGS  
			log_renderTarget_depth(count, rtvs, dsv, cmd_list, current_RTV_handle);
#endif
		}

		//reshade::log::message(reshade::log::level::info, "***** addon - vrem_on_bind_render_targets_and_depth_stencil ended");
	}
#ifdef _DEBUG
}
#endif