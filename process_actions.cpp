
///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
//  process_actions : do all actions associated to shaders in draw or bind pipeline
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


// *******************************************************************************************************
// process shader when pipeline is bound, to replace shader
//
bool process_action_bind(CmdData &cmddata, FilteredPipelineData pipe_data, command_list* commandList, pipeline_stage stages, pipeline currentPipeline)
{
	// true if an action for draw is associated with at least one shader of the pipeline
	bool return_value = false;
	bool to_replace = false;

	// check all shaders to replace by the clone if and set the flag for draw if needed
	for (const auto& shader : pipe_data.shader_definitions)
	{

		// all actions need processing in on_draw()
		if (shader.action != action_null)
		{
			return_value = true;
		}

		//**************************************************
		if (shader.action & action_replace_bind)
		{
			to_replace = true;
		}

		//**************************************************
		if (shader.action & action_dump)
		{
			if (g_shared_state->save_texture_flag) cmddata.flag_texture_dump = true;
			if (g_shared_state->save_cb_flag) cmddata.flag_cb_dump = true;

		}

		//**************************************************
		if (shader.action & action_log)
		{
			if (shader.feature == Feature::SkyVS)
			{
				a_shared.sky = true;
			}

			if (shader.feature == Feature::GlobalPS)
			{
				a_shared.count_display = a_shared.count_display +1 ;
				if (a_shared.cb_inject_values.max_display < a_shared.count_display) a_shared.cb_inject_values.max_display = a_shared.count_display;
#ifdef _DEBUG
				log_increase_count_display();
#endif
			}

			if (shader.feature == Feature::Sight && a_shared.VREM_setting[SET_SIGHT])
			{
				
				if (a_shared.count_display == a_shared.cb_inject_values.eye_sight)
				{
					cmddata.do_not_draw = true;
				}
#ifdef _DEBUG
				log_increase_count_display();
#endif
			}

			if (shader.feature == Feature::CockpitPS)
			{

				if (a_shared.sky)
				{
					a_shared.cb_inject_values.inCockpit = 1.0;
#ifdef _DEBUG
					log_in_cockpit();
#endif
				}
			}

			

		}

		
		//**************************************************
		// if ((shader.action & action_track_RT) && a_shared.sky)
		if ((shader.action & action_track_RT))
		{
			//engage render target tracking
			//if (shader.feature == Feature::GlobalpreVS)
			{
						
				//crash si les 2 linges ci-dessous ne sont pas commentées !!!
				cmddata.track_RT = true;
				cmddata.last_RTV_saved.copied = false;
				/*
				a_shared.trackRT = true;
				a_shared.last_RTV_saved.copied = false;
				*/

#ifdef _DEBUG
				log_track_for_RT("render target tracking engaged");
#endif
			}
		}


		//**************************************************
		if ((shader.action & action_renderTechnique) && a_shared.sky)
		{
			//engage render target request
			{

				//crash si les 2 linges ci-dessous ne sont pas commentées !!!
				cmddata.track_RT = false;
				cmddata.authorizeRT_in_next_draw = true;

				/*
				a_shared.trackRT = false;
				a_shared.last_RTV_saved.copied = true;
				*/

#ifdef _DEBUG
				log_track_for_RT("render target request engaged");
#endif
			}
		}

	}

	// replace the pipeline if needed
	if (to_replace && pipe_data.cloned_pipeline.handle != 0)
	{
		
		commandList->bind_pipeline(stages, pipe_data.cloned_pipeline);
		// log infos
#if _DEBUG_LOGS  
		log_pipeline_replaced(currentPipeline.handle, pipe_data.cloned_pipeline.handle);
#endif
	}

	return return_value;
}

//*******************************************************************************************************
// process action in draw for the shader/pipeline if needed

bool process_actions_draw(command_list* commandList)
{
	CmdData* const data = commandList->get_private_data<CmdData>();
	if (data == nullptr) return false;
	auto& state = *data;

	//display draw by default
	bool skip_draw = false;

	//push CB if needed
	vrem_cb_push(commandList, shader_stage::all_graphics);

	//push textures if needed
	if (a_shared.sky)
	{
		//DISABLED
		vrem_copy_at_draw(commandList);
		vrem_tex_push(commandList);
	}

	//**************************************************
	if (state.authorizeRT_in_next_draw)
	{
		// request rendering in next on_bind_render_targets_and_depth_stencil() call
		{
			state.track_RT = false;
			state.authorizeRT_in_next_draw = false;
			state.injectRT_in_next_bindRT = true;

			//a_shared.trackRT = false;

#ifdef _DEBUG
			log_effect_requested(state);
#endif
		}
	}

	//**************************************************
	if (state.do_not_draw)
	{
		skip_draw = true;
#ifdef _DEBUG
		log_skip_draw();
#endif
		

	}

#ifdef _DEBUG
	// dump bound textures / constant buffers requested by action_dump (capture frame only)
	if (flag_capture && (state.flag_texture_dump || state.flag_cb_dump))
		dump_bound_descriptors(commandList);
#endif

	return skip_draw;
}
