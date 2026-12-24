///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
// launcher and addon shared structures definition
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



#pragma once

#include <unordered_map>
#include <chrono>
#include <reshade.hpp>
#include <set>
#include <vector>
#include <string>	
#include <deque>
#include <shared_mutex>

// name of addon .dll
#define VREM_ADDON_NAME "Korea_VREM.dll"

#ifdef _DEBUG
#define _DEBUG_LOGS 1
#else
#define _DEBUG_LOGS 0
#endif

#define _DEBUG_CRASH 0

using namespace reshade::api;

// handled pipeline types
// no more used for DX12
constexpr  reshade::api::pipeline_stage ALLOWED_STAGES = pipeline_stage::pixel_shader | pipeline_stage::vertex_shader;
static const std::set<pipeline_subobject_type> ALLOWED_SHADERS = {
    pipeline_subobject_type::vertex_shader,
    pipeline_subobject_type::pixel_shader
};

//max number of objects in pipeline (to filter some case with invalid number
#define MAX_PIPELINE_OBJECTS 15


// Structure to store all pipeline infos
struct save_pipeline {
    reshade::api::device* device;
    reshade::api::pipeline_layout layout;
    reshade::api::pipeline pipeline;

    // subobjects copy
    //std::vector<reshade::api::pipeline_subobject> subobjects;
	reshade::api::pipeline_subobject subobjects[MAX_PIPELINE_OBJECTS] = {};																	   
    uint32_t subobject_count;

    // store data pointed by subobjects
    std::vector<uint8_t> vs_bytecode;
    std::vector<uint8_t> ps_bytecode;
    std::vector<uint8_t> gs_bytecode;
    std::vector<uint8_t> hs_bytecode;
    std::vector<uint8_t> ds_bytecode;

    reshade::api::shader_desc vs_desc;
    reshade::api::shader_desc ps_desc;
    reshade::api::shader_desc gs_desc;
    reshade::api::shader_desc hs_desc;
    reshade::api::shader_desc ds_desc;

    std::vector<reshade::api::input_element> input_elements;
    reshade::api::primitive_topology topology;
    reshade::api::rasterizer_desc rasterizer;
    reshade::api::blend_desc blend;
    reshade::api::depth_stencil_desc depth_stencil;
    std::vector<reshade::api::format> render_target_formats;
    reshade::api::format depth_stencil_format;

    // metadata for identification
    uint32_t vs_hash;
    uint32_t ps_hash;
    uint32_t hash[MAX_PIPELINE_OBJECTS];

	//for DX12 pipeline cloning
    std::vector<reshade::api::dynamic_state> dynamic_states;
};


struct PipeLine_Definition {
    reshade::api::pipeline_subobject_type type;
    uint32_t hash;
    uint64_t handle;
};


//added for DX12 support
// 
// A resolved descriptor_range entry (stable copy, no pointers back into the API)
struct saved_descriptor_range {
    reshade::api::descriptor_type type;
    uint32_t dx_register_index;
    uint32_t dx_register_space;
    uint32_t count;
    reshade::api::shader_stage visibility;
};

// One root parameter of the pipeline_layout, whatever its type
struct saved_layout_param {
    reshade::api::pipeline_layout_param_type type;
    std::vector<saved_descriptor_range> ranges;          // valid if type == descriptor_table(_with_static_samplers)
    reshade::api::constant_range push_constants{};       // valid if type == push_constants
    reshade::api::descriptor_range push_descriptors{};   // valid if type == push_descriptors
};

// The full root signature (pipeline_layout), resolved once and for all
struct saved_pipeline_layout {
    reshade::api::device* device = nullptr;
    reshade::api::pipeline_layout layout{};
    std::vector<saved_layout_param> params;
};

struct tracked_descriptor {
    reshade::api::descriptor_type type = {};
    reshade::api::resource_view   view = {};
    reshade::api::buffer_range    range = {};
    bool                          valid = false;
};

// Structure for data that should be kept between mod reload
struct PersistentPipelineData {
    std::deque<save_pipeline> saved_pipelines;
    std::unordered_map<uint64_t, saved_pipeline_layout> saved_layouts;
    std::shared_mutex layouts_mutex;

	// descriptor heap handle -> slots written to that heap
    std::unordered_map<uint64_t, std::vector<tracked_descriptor>> descriptor_heaps;
    std::shared_mutex heaps_mutex;
};

// for technique uniform mapping
struct uniform_mapping {
    std::string name;
    float* vrem_variable;
	effect_uniform_variable unif_variable;
};


// for technique settings
struct technique_trace {
    effect_technique technique;
    std::string name;
    std::string eff_name;
    // bool VR_technique_status;
	bool reshade_technique_status;
    std::vector<uniform_mapping> uniform;
    int quad_view_target; // 0 : all, 1 Outer, 2 Innner
    bool is_VREM;
};


// Structure to hold shared variables

// for constant buffer and textures injected in shaders for mod settings
struct PersistentCBData {
    reshade::api::resource     buf = {};
    uint8_t* ptr = nullptr;            // permanently mapped pointer to the buffer
    reshade::api::buffer_range range[2] = {};            // [0] left, [1] right
    std::unordered_map<uint64_t, uint32_t> layout_param_index; // layout   -> index of the CB param
    std::unordered_map<uint64_t, uint32_t> layout_tex_index;   // layout   -> index of the SRV array param
    std::unordered_map<uint64_t, uint64_t> pipeline_layout;    // pipeline -> layout
    std::shared_mutex          mutex;
};
// shared variables between addon and launcher
struct SharedState {
    reshade::api::device* device = {};
    reshade::api::effect_runtime* runtime = nullptr;
    
    // for fps used to test the logic
    float last_fps_limit = 0;
    std::chrono::high_resolution_clock::time_point s_last_time_point;
    // to know when overlay is active and so update uniforms
    bool overlay_is_open = false;

    // debug flag
#ifdef _DEBUG
    bool debug = true;
#else
	bool debug = false;
#endif

#if _DEBUG_LOGS
    uint32_t debug_log = 1;
	// log level : 0 = no log, 1 = info, 2 = verbose
#else
    uint32_t debug_log = 0;
#endif

    // capture button
    bool button_capture = false;

	// flag to setup generation of filtered pipeline list and cloning
	bool filtered_pipeline_to_setup = true;
  
    PersistentPipelineData VREM_pipelines = {};
    PersistentCBData VREM_cb = {};

    reshade::api::pipeline_layout DX11_layout = {};

    // for hunting
	bool shader_hunter = false;
    // bool save_cso = false;
    //flag for shader marking (0=>hidden, 1=>color)
	int color_PS = 0;
	int number_of_pipelines = 0;
    int PSshader_index = 0;
    std::vector <uint64_t> PSshader_list;

	bool init_done = false;

    //for saving texture & CB
	bool save_texture_flag = false;
    wchar_t g_vrem_base_path[MAX_PATH] = {};
    bool  save_cb_flag = false;
	bool  save_rt_flag = false;

    //technique definition
    bool technique_enabled = false;
    std::vector<technique_trace> technique_vector;
    bool request_update_file = false;
    bool no_double = true;
	bool preprocessor_exported = false;
	bool is_VR = false;
    
    //to debug issue in loader
    bool loader_capture = false;
};
