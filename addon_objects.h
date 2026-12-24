///////////////////////////////////////////////////////////////////////
//
// Reshade IL2 Korea VREM addon. VR Enhancer Mod for IL2 KOREA using reshade
// "hot" reload of mod possible using a Reshade addon as launcher (loaded with the game)
// and a dll containing the mod logic itselve. Mod settings are in uniforms of a technique
// 
// ----------------------------------------------------------------------------------------
//  VREM mod object class & struct definition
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

#include <reshade.hpp>
#include <unordered_map>

#include "addon_injection.h"
#include "loader_addon_shared.h"

extern SharedState* g_shared_state;
extern bool addon_init;


//*****************************************************************************
// mod parameters
// 

// maximum number of pipeline to be replaced
//static uint32_t  MAX_PIPELINES = 1024;
constexpr uint32_t SLOT_SIZE = (sizeof(ShaderInjectData) + 255) & ~255u;
constexpr uint64_t BUFFER_SIZE = 2 * SLOT_SIZE;

constexpr uint32_t MAX_PARAMS = 64;

#define MAXNAMECHAR 30

//name of ini file to save techniques status
inline std::string technique_iniFileName = "techniques.ini";

// number of CB modified by VREM (used for an array allocation)
static const int NUMBER_OF_MODIFIED_CB = 2;

// number value that can be modified in a CB (for backup)
static const int MAX_OF_MODIFIED_VALUES = 3;

// to use for all tables related to CB (pipeline_layout,...)
static const int MOD_CB_NB = 0;
static const int CPERFRAME_CB_NB = 1;

// CB index in saved layout for VREM settings
static const int SETTINGS_CB_NB = 0;

// maximum size of all CB
static const int MAX_CBSIZE = 152;

// maximum number of pipeline to save in debug mode
// static const int MAX_PIPELINE = 500;

// index of values to change in CB
// index of gAtmIntensity in the float array mapped for cPerFrame (cb6) 
#define FOG_INDEX 11 // c2.w => 2*4 + 3 = 11
// #define OPACITY_INDEX 55 // 13.z => 13*4+3 = 55
#define GCOCKPITIBL_INDEX_X 30*4
#define GCOCKPITIBL_INDEX_Y 30*4+1

// size of CB
#define CPERFRAME_SIZE 152 //in float

// number of frame before enabling technique
#define FRAME_BEFORE_TECHNIQUE 5

//texture for stopwatch
inline const wchar_t* STOPWATCH_TEXT_NAME = L"stopwatch.png";

// only one value to save for CPerFrame
static const int  GATMINTENSITY_SAVE = 0;
static const int  GCOCKPITIBL_X_SAVE = 1;
static const int  GCOCKPITIBL_Y_SAVE = 1;

// for descriptor table update
#define DESCRIPTOR_TABLE_SIZE 16
static const int ROOT_PARAM_MAX = 32;
static const int ROOT_CB_DUMP_SIZE = 4096;

static constexpr uint32_t COPY_REQ_MAX = 8;

constexpr size_t CHAR_BUFFER_SIZE = 256;


//for hunting shaders
constexpr uint32_t CONSTANT_HASH = 0x00000001;
constexpr const wchar_t* CONSTANT_COLOR_NAME = L"full_red.cso";
extern thread_local bool g_creating_replacement;

//*****************************************************************************
//mod actions (not as a class for easier use of &)
// 
// null = nothing to do
static const uint32_t action_null = 0b000000000;
//replace = the shader will be replaced by a modded one during init
static const uint32_t action_replace = 0b000000001;
// skip : the shader is to be skipped after a count of draw
static const uint32_t action_skip = 0b000000010;
//log : the shader will trigger logging of resources 
static const uint32_t action_log = 0b000000100;
//identify : the shader will be used to identify a configuration of the game (eg VR,..)
static const uint32_t action_track_RT = 0b000001000;
//inject Texture : the shader need to have textures pushed as additional parameters 
static const uint32_t action_injectText = 0b000010000;
//inject count : the shader will trigger call count 
static const uint32_t action_count = 0b000100000;
//replace_bind = the shader will be replaced by a modded one during bind
static const uint32_t action_replace_bind = 0b001000000;
//inject constant buffer (if not sttings)
static const uint32_t action_injectCB = 0b010000000;
// dump texture or resources (for hunting in debug version)
static const uint32_t action_dump = 0b100000000;
// get texture 
static const uint32_t action_get_text = 0b1000000000;
// get texture 
static const uint32_t action_renderTechnique = 0b10000000000;
// inject parameters from settings
static const uint32_t action_inject_settings = 0b100000000000;

//for logging and debugging : mapping between action flag and name for display
struct ActionFlag {
	uint32_t value;
	const char* name;
};

static const ActionFlag action_flags[] = {
	{ action_replace, "replace" },
	{ action_skip, "skip" },
	{ action_log, "log" },
	{ action_track_RT, "track render target" },
	{ action_injectText, "injectText" },
	{ action_count, "count" },
	{ action_replace_bind, "replace_bind" },
	{ action_injectCB, "injectCB" },
	{ action_dump, "dump" },
	{ action_get_text, "action_get_text" },
	{ action_renderTechnique, "action_renderTechnique" },
	{ action_inject_settings, "inject_settings" },

};


//*****************************************************************************
// mod features
enum class Feature : uint32_t
{
	//null
	Null = 0,
	// Rotor : disable rotor when in cockpit view
	Sight = 1,
	// GlobalPS : global effects, change color, sharpen, ... for cockpit or outside
	GlobalPS = 2,
	// Label : mask labels by cockpit frame
	Label = 3,
	// Get stencil : copy texture t4 from global illum shader
	GetStencil = 4,
	// IHADSS : handle feature for AH64 IHADSS
	Markers = 5,
	// define if VRMode
	VRMode = 6,
	// define if view is in welcome screen or map
	GlobalpreVS = 7,
	// cockpit PS to allow technique injection
	CockpitPS = 8,
	// haze control & flag MSAA
	CloudPS = 9,
	// remove A10C instrument reflect
	NoReflect = 11,
	// NS430 
	NS430 = 12,
	// NVG
	NVG = 13,
	//GUI 
	GUI = 14,
	// Reshade effects
	GlobalVS1 = 15,
	GlobalVS1b = 16,
	GUI_MFD = 17,
	// VS of 1sd global color change PS for VR
	VS_global1 = 18,
	VS_global1_MSAA = 19,
	// VS of 2nd global color change PS
	VS_global2 = 21,
	// PS of sky to not modify gAtmInstensity
	SkyVS = 22,
	// VS ofglobal illum MSAA
	VS_light_MSAA = 23,
	// VS visor
	PS_visor = 24,
	// Testing : for testing purpose
	Testing = 30
};

// mapping between technique name and feature for debug display
inline std::unordered_map<Feature, std::string> debug_feature_name = {
	{Feature::Null, "Null"},
	{Feature::Sight, "Sight"},
	{Feature::GlobalPS, "GlobalPS"},
	{Feature::Label, "Label"},
	{Feature::GetStencil, "GetStencil"},
	{Feature::Markers, "Markers"},
	{Feature::VRMode, "VRMode"},
	{Feature::GlobalpreVS, "GlobalpreVS"},
	{Feature::CockpitPS, "CockpitPS"},
	{Feature::CloudPS, "CloudPS"},
	{Feature::NoReflect, "NoReflect"},
	{Feature::NS430, "NS430"},
	{Feature::NVG, "NVG"},
	{Feature::GUI, "GUI"},
	{Feature::GlobalVS1, "GlobalVS1"},
	{Feature::GlobalVS1b, "GlobalVS1b"},
	{Feature::Testing, "Testing"},
	{Feature::VS_global2, "VS_global2"},
	{Feature::VS_global1, "VS_global1"},
	{Feature::SkyVS, "SkyVS"},
	{Feature::GUI_MFD, "GUI_MFD"},
	{Feature::VS_global1_MSAA, "VS_global1_MSAA"},
	{Feature::VS_light_MSAA, "VS_light_MSAA"},
	{Feature::PS_visor, "PS_visor"},
	
};

//*****************************************************************************
// mod settings
#define VREM_SETTINGS_NAME "VREM_settings.fx"

// mapping SETTINGS value are in get_settings_from_uniforms (used to filter activie pipelines)
// !!! a_shared.VREM_setting[SET_TECHNIQUE] is duplicated in loader_addon_shared as technique list is managed in imgui !!!

static const int SETTINGS_SIZE = 12;

constexpr uint8_t SET_DEFAULT = 0;
constexpr uint8_t SET_SIGHT = 1;
constexpr uint8_t SET_TECHNIQUE = 2;
constexpr uint8_t SET_MASKING = 3;
constexpr uint8_t SET_STOPWATCH = 4;
constexpr uint8_t SET_DEBUG = 10;

// 
// update mapping between technique name and feature at bottom of the file

//*****************************************************************************
// Key mapping

//pilote note on/off: K
//static const uint32_t VK_PILOTE_NOTE = 0x4B; //'k'
// static const uint32_t VK_PILOTE_NOTE_MOD = VK_SHIFT;
static const uint32_t VK_TEST_VS = VK_DIVIDE;
static const uint32_t VK_NIGHT_MODE = 0x55; //'u'
static const uint32_t VK_NIGHT_MODE_MOD = VK_CONTROL;
static const uint32_t VK_STOPWATCH = 0x4A; // 'j'
static const uint32_t VK_STOPWATCH_MOD_START = VK_SHIFT;
static const uint32_t VK_STOPWATCH_MOD_RESET = VK_CONTROL;



//*****************************************************************************
// not to be modified : declaration of class & objects used for the mod logic and shared between functions
// 
// for private_data 

// static thread_local std::vector<pipeline_layout_param> s_params;
// static thread_local uint32_t s_added_index;

struct Pipeline_Hash_and_Actions {
	uint32_t hash;
	uint32_t action;
	Feature feature;
};

/*struct pipeline_info {
	reshade::api::pipeline_layout layout;
	uint32_t                      param_index;
};
*/

extern reshade::api::resource      g_buf;
extern uint8_t* g_ptr;
extern reshade::api::buffer_range  g_range[2];
//extern ShaderInjectData            g_settings;
// extern std::atomic<bool>           g_dirty;
// extern std::unordered_map<uint64_t, pipeline_info> g_pipeline_info;

extern std::unordered_map<uint64_t, uint32_t>      g_layout_param_index;
extern std::shared_mutex                           g_mutex;

// last descriptor pushed by the game as a root descriptor (SetGraphicsRoot*View), per root parameter
struct root_descriptor {
	reshade::api::pipeline_layout layout = {};
	reshade::api::descriptor_type type = {};
	reshade::api::resource_view   view = {};     // SRV
	reshade::api::buffer_range    range = {};    // CBV
	bool                          valid = false;
};

// one texture copy requested by a shader. The source is a position in the list of the SRV of the
// layout (sorted by space then register, our own SRV array excluded) :
//   >= 0 : n-th SRV from the first one (0 = first)
//   <  0 : n-th SRV from the last one  (-1 = last, -2 = second to last)
struct tex_copy_def {
	int32_t  src_index;                    // position of the source texture
	uint32_t slot;                         // destination slot (0..TEXCOUNT-1)
	uint32_t srv_count = 0;                // 0 = any layout, otherwise only if the layout has exactly this number of SRV
};

struct saved_RenderTargetView {
	bool copied = false;
	reshade::api::resource_view RV = {};
	uint32_t width = 0;
	uint32_t height = 0;
};

struct __declspec(uuid("13A636BD-08E1-4A42-BFD4-E7102EE0E6E0"))
	CmdData {
	bool do_not_draw = false;
	reshade::api::pipeline         pipeline = {};
	reshade::api::pipeline_layout  layout = {};
	reshade::api::descriptor_table tables[DESCRIPTOR_TABLE_SIZE] = {};
	root_descriptor root_desc[ROOT_PARAM_MAX];

	uint32_t table_count = 0;
	Feature current_feature = Feature::Null;
	uint32_t current_action = 0;
	uint32_t current_hash = 0;
	uint64_t current_handle = 0;
	bool to_process_in_draw = false;
	std::vector<Pipeline_Hash_and_Actions> current_hashes;
	uint64_t slot_src[TEXCOUNT] = {};     // slot -> source handle copied by this command list

	// mod settings CB : to be pushed before the draw
	bool                          cb_active = false;
	reshade::api::pipeline_layout cb_layout = {};
	uint32_t                      cb_index = 0;
	uint32_t                      eye = 0;       // 0 = left, 1 = right
	bool flag_texture_dump = false;
	bool flag_cb_dump = false;

	// textures copied for the mod shaders
	// bool                          copy_pending = false;   // the bound pipeline is the copy marker
	bool                          tex_active = false;     // the bound pipeline consumes the copies
	reshade::api::pipeline_layout tex_layout = {};
	uint32_t                      tex_index = 0;

	// texture copies requested by the bound pipeline (filled at bind, executed at draw)
	uint32_t     copy_count = 0;
	tex_copy_def copy_req[COPY_REQ_MAX];

	//for render target
	// request tracking in bind_pipeline
	bool track_RT = false;
	// request draw to enable call
	bool authorizeRT_in_next_draw = false;
	// request techniqe call in next bind_render_target
	bool injectRT_in_next_bindRT = false;
	// RT saved
	saved_RenderTargetView last_RTV_saved;

	// debug : export of all render targets (independent of shader actions)
	static constexpr uint32_t RT_EXPORT_MAX = 8;
	reshade::api::resource_view rt_cur[RT_EXPORT_MAX] = {};   // render targets currently bound
	uint32_t rt_cur_count = 0;
	bool     rt_drawn = false;                                // at least one draw since the last bind
	uint64_t rt_last_pipeline = 0;                            // pipeline (VS + PS) of the last draw with these render targets
	// !!! rt_cur_count, rt_drawn and rt_last_pipeline must be reset when the command list is reset !!!
};


// structure to contain actions to process shader/pipeline
struct Shader_Definition {
	uint32_t action; //what is to be done for the pipeline/shader
	Feature feature; // to class pipeline/shader by mod feature
	wchar_t replace_filename[MAXNAMECHAR]; //file name of the modded shader, used only for action "replace"
	uint32_t draw_count; //used only for action "skip"
	//reshade::api::pipeline substitute_pipeline; //cloned pipeline/shader with code changed
	uint32_t hash;
	std::vector<uint32_t> VREM_options;
	std::vector<tex_copy_def> tex_copies;       // used only for action "copy_texture"

	// Constructor

	// default Constructor needed for unordered map
	Shader_Definition()
		: action(0), feature(Feature{}), draw_count(0), hash(0) {
		replace_filename[0] = L'\0';
	}

	Shader_Definition(uint32_t act, Feature feat, const wchar_t* filename, uint32_t count)
		: action(act), feature(feat), draw_count(count) {
		wcsncpy_s(replace_filename, filename, MAXNAMECHAR);
		hash = 0;
		
	}

	// Constructeur avec paramètres (avec liste)
	Shader_Definition(uint32_t act, Feature feat, const wchar_t* filename, uint32_t count,
		std::initializer_list<uint32_t> list)
		: action(act), feature(feat), draw_count(count), hash(0), VREM_options(list) {
		wcsncpy_s(replace_filename, filename, MAXNAMECHAR);
	}

	// Constructor with a list of texture copies
	Shader_Definition(uint32_t act, Feature feat, const wchar_t* filename, uint32_t count,
		std::initializer_list<uint32_t> list, std::initializer_list<tex_copy_def> copies)
		: action(act), feature(feat), draw_count(count), hash(0), VREM_options(list), tex_copies(copies) {
		wcsncpy_s(replace_filename, filename, MAXNAMECHAR);
	}
};

// a class to host all global variables shared between reshade on_* functions. 
// 

// for resource handling
struct resource_trace {
	bool created = false;
	bool copied = false;
	reshade::api::resource texresource;
};

struct resourceview_trace {
	bool created = false;
	bool compiled = false;
	reshade::api::resource_view texresource_view;
	uint32_t width;
	uint32_t height;
	// bool depth_exported_for_technique;
};

//to handle created resources, for texture copy or texture read from file
struct resource_DS_copy {
	bool copied = false;
	reshade::api::resource texresource = {};
	reshade::api::resource_view texresource_view = {};
	reshade::api::resource_view texresource_view_stencil = {}; //for depth stencil resource
	// DX12 copies
	bool dx12_copy = false;          // created by texture_copy.cpp (others belong to the DS code)
	uint64_t last_frame = 0;         // last frame where the copy was refreshed (garbage collection)
	uint32_t width = 0;
	uint32_t height = 0;
	reshade::api::format fmt = reshade::api::format::unknown;
};


struct __declspec(uuid("6598CABA-191D-4E3C-8D3E-F61427F2BA51")) addon_shared
{

	// DX11 pipeline_layout for VREM CB (only used if thet need to be modified)
	reshade::api::pipeline_layout saved_pipeline_layout_CB[NUMBER_OF_MODIFIED_CB];

	// VREM settings values to be used to select shaders to be processed
	float VREM_setting[SETTINGS_SIZE] = { 0 };

	// VREM injection values to be used to inject in shaders
	struct ShaderInjectData cb_inject_values;

	// to avoid "holes" in count_display, as the PS used to increment can be called 2 time consecutivelly
	Feature last_feature = Feature::Null;


	// counter for the current display (eye + quad view)
	short int count_display = 0;
	short int max_count_display = 0;

	//track mask for inside/outside view
	bool not_track_mask_anymore = false;
	
	
	// flag for drawing or not

	bool track_for_render_target = false;

	bool render_technique = false;
	bool draw_passed = false;
	uint32_t count_draw = 0;

	//to flag import of .cso
	bool cso_imported = false;

	//to flag technique compiled
	bool technique_compiled = false;

	// to flag PS shader is used for 2D mirror of VR and not VR rendering
	int mirror_VR = -1;

	// to copy texture
	// DX11 pipeline_layout for ressource view
	reshade::api::pipeline_layout saved_pipeline_layout_RV = {};
	// reshade::api::descriptor_table_update update;

	// textures copied for the mod shaders (DX12) : key = handle of the SOURCE resource
	// obsolete ??
	std::unordered_map<uint64_t, resource_DS_copy> copied_textures = {};
	// textures copied for the mod shaders (DX12) : key = handle of the SOURCE resource
	std::unordered_map<uint64_t, resource_DS_copy> mod_textures = {};

	// for constant buffer modification
	float dest_CB_array[NUMBER_OF_MODIFIED_CB][MAX_CBSIZE];
	bool CB_copied[NUMBER_OF_MODIFIED_CB];
	float orig_values[NUMBER_OF_MODIFIED_CB][MAX_OF_MODIFIED_VALUES];
	bool track_for_CB[NUMBER_OF_MODIFIED_CB];

	// to avoid doing things before 3D rendering started
	bool cockpit_rendering_started = false;

	// render target for technique 
	// store resource_views
	// std::unordered_map<uint64_t, saved_RenderTargetView> saved_RenderTargetViews = {};

	// flag to ensure preprocessor variables will be setup once
	bool init_preprocessor = false;

	//for techniques
	//map of technique selected 
	//std::vector<technique_trace> technique_vector;
	// to share uniform / texture only if needed
	bool uniform_needed = false;
	bool texture_needed = false;
	effect_technique VR_only_technique_handle;
	// for MSAA management (no way to detect it by resolution)
	float MSAAxfactor = 1.0;
	float MSAAyfactor = 1.0;
	// to compute super/down sampling factor
	float renderTargetX = -1.0;
	float SSfactor = 1.0;

	bool flag_re_enabled = false;

	// render target (all(0)/outer(1)/inner(2)) for effect
	int effect_target_QV = 0;
	// for technique refresh
	bool button_technique = false;
	bool VRonly_technique = false;
	bool init_VRonly_technique = false;
	bool button_preprocess = false;

	// for shader hunting
	//list of PS handle 
	// std::vector <uint64_t> PSshader_list;
	//current index in the list
	// int32_t PSshader_index = 0;
	// fixed color pipeline for replacing any PS during hunting
	uint64_t first_PS_pipeline_handle = 0;
	pipeline cloned_constant_color_pipeline = {};

	//for saving texture & CB
	//bool flag_texture_dump = false;
	uint32_t ps_hash_for_text_dump = 0;
	// bool flag_cb_dump = false;
	uint32_t ps_hash_for_cb_dump = 0;

	// render targets
	resource_view g_current_rtv = {};
	uint32_t draw_counter = 0;
	uint32_t last_pipeline_hash_PS = 0;
	bool technique_status_loaded = false;

	//flag to not engage technique too soon
	uint32_t wait_for_technique = 0;

	//texture readed from file
	bool texture_to_read = false;

	//flag to confirm the game is no more in hangar/welcome screen (to avoid technique injection too soon)
	bool sky = false;
	//bool inCockpit = false;

	//bool trackRT = false;
	//saved_RenderTargetView last_RTV_saved;

};

struct FilteredPipelineData {
	pipeline cloned_pipeline;
	std::vector<Shader_Definition> shader_definitions;
};

extern struct addon_shared a_shared;

extern std::unordered_map<uint32_t, Shader_Definition> shader_by_hash;
//extern std::unordered_map<uint64_t, Shader_Definition> filtered_pipeline;
//extern std::unordered_map<uint64_t, std::vector<Shader_Definition>> filtered_pipeline;
extern std::unordered_map<uint64_t, FilteredPipelineData> filtered_pipeline;
extern std::unordered_map<uint64_t, reshade::api::pipeline> cloned_pipeline_list;


// not in a_shared in order to try to avoid issue if multi threaded...not sure it would work
extern bool request_capture;   // demande utilisateur
extern bool flag_capture;      // capture ACTIVE (ex-capturing)
extern bool frame_started;     // au moins un bind_pipeline vu

// to skip draw call if some shader are to be skipped
extern bool do_not_draw;

// for DX12 CB



//*****************************************************************************
// add here variables to track and handle texture copy or technique injection
// 
// for logging shader_resource_view in push_descriptors() to get depthStencil 
// extern bool track_for_texture;
inline bool track_for_texture = false;

// current depth Stencil handle
inline uint64_t current_DepthStencil_handle = 0;

// current NS430 Stencil handle			 
//inline uint64_t current_Photo_handle = 0;
// not used but maintained for code example
// inline uint64_t current_StopWatch_handle = 0;

// track render target
// extern bool track_for_render_target; 
// current render target view handle
//inline saved_RenderTargetView last_RTV_saved;
inline uint64_t current_RTV_handle = 0;

//*****************************************************************************
// definition of action triggered by shaders/pipeline

inline  std::unordered_map<uint32_t, Shader_Definition> shader_by_hash =
{
	
	//before test
	//sky VS to get cockpit mode
	{ 0xe74f36ac, Shader_Definition(action_log, Feature::SkyVS , L"", 0, {SET_DEFAULT}) },
	
	//cockpit PS to allow technique injection
	{ 0xec23321c, Shader_Definition(action_log, Feature::CockpitPS , L"", 0, {SET_DEFAULT}) },
	

	//illum to get stencil
	// VS
	{ 0x2f94c836, Shader_Definition(action_log | action_get_text, Feature::GUI, L"", 0, {SET_MASKING, SET_TECHNIQUE}, { {-8, 0}, {-6, 1} }) },

	// VS just before first global PS, to use for getting render target
	{ 0x1b0972e3 , Shader_Definition(action_track_RT , Feature::GlobalpreVS , L"", 0, {SET_TECHNIQUE}) },
#if _DEBUG
	//global PS, to use for setting eye, request technique injection and debug output
	{ 0x8393f5c, Shader_Definition(action_log | action_replace | action_injectText | action_inject_settings| action_renderTechnique, Feature::GlobalPS , L"global_PS.cso", 0, {SET_DEFAULT}) },
	//{ 0x8393f5c, Shader_Definition(action_log | action_injectText | action_inject_settings | action_renderTechnique, Feature::GlobalPS , L"", 0, {SET_DEFAULT}) },
#else
	{ 0x8393f5c, Shader_Definition(action_log | action_injectText | action_inject_settings | action_renderTechnique, Feature::GlobalPS , L"", 0, {SET_DEFAULT}) },
#endif

	//sight PS
	{ 0xe91e9d20, Shader_Definition(action_log | action_replace | action_inject_settings, Feature::Sight , L"sight_PS.cso", 0, {SET_SIGHT}) },
	//{ 0xe91e9d20, Shader_Definition(action_log, Feature::Sight , L"", 0, {SET_SIGHT}) },

	//marker PS
	// // { 0x14ac74c1, Shader_Definition(action_replace | action_injectText | action_inject_settings, Feature::Markers , L"markers_PS.cso", 0, {SET_MASKING}) },
	{ 0x14ac74c1, Shader_Definition( action_injectText | action_inject_settings, Feature::Markers , L"", 0, {SET_MASKING}) },


	// test external
	//{ 0x7828350d, Shader_Definition(action_log | action_dump, Feature::Testing , L"", 0, {SET_DEFAULT}) },
	// 
	// { 0xbaf52bc8, Shader_Definition(action_log | action_replace | action_inject_settings | action_dump, Feature::GUI, L"hangar_test_PS.cso", 0, {SET_DEFAULT}) },
	
	/*
	//sky VS to get cockpit mode
{ 0xe74f36ac, Shader_Definition(action_log | action_renderTechnique, Feature::SkyVS , L"", 0, {SET_DEFAULT}) },

{ 0x5d2a3ef6, Shader_Definition(action_log | action_track_RT, Feature::CloudPS , L"", 0, {SET_DEFAULT}) },

//cockpit PS to allow technique injection
{ 0xec23321c, Shader_Definition(action_log, Feature::CockpitPS , L"", 0, {SET_DEFAULT}) },


//illum to get stencil
// VS
{ 0x2f94c836, Shader_Definition(action_log | action_get_text, Feature::GUI, L"", 0, {SET_MASKING, SET_TECHNIQUE}, { {-8, 0}, {-6, 1} }) },

// VS just before first global PS, to use for getting render target
// { 0x1b0972e3 , Shader_Definition(action_track_RT , Feature::GlobalpreVS , L"", 0, {SET_TECHNIQUE}) },

#if _DEBUG
//global PS, to use for setting eye, request technique injection and debug output
{ 0x8393f5c, Shader_Definition(action_log | action_replace | action_injectText | action_inject_settings , Feature::GlobalPS , L"global_PS.cso", 0, {SET_DEFAULT}) },
#else
	{ 0x8393f5c, Shader_Definition(action_log | action_injectText | action_inject_settings | action_renderTechnique, Feature::GlobalPS , L"", 0, {SET_DEFAULT}) },
#endif

	//sight PS
	{ 0xe91e9d20, Shader_Definition(action_log | action_replace | action_inject_settings, Feature::Sight , L"sight_PS.cso", 0, {SET_SIGHT}) },
	//{ 0xe91e9d20, Shader_Definition(action_log, Feature::Sight , L"", 0, {SET_SIGHT}) },

	//marker PS
	{ 0x14ac74c1, Shader_Definition(action_replace | action_injectText | action_inject_settings, Feature::Markers , L"markers_PS.cso", 0, {SET_MASKING}) },
	*/

};

//*****************************************************************************
// mapping between variable name in technique and variable in CB to inject in shader

//used to differenciate VREM technique rendering from reshade own swap chain rendering 
#define UNIF_TECH_DISPLAY "unif_tech_display"
// name of VREM specific techniques
#define TECH_PRE "VREM_"

// settings
// values in a_shared.VREM_setting[SET_*]
inline std::unordered_map<std::string, int> settings_mapping = {
	{"set_default", SET_DEFAULT},
	{"set_sight", SET_SIGHT},
	{"set_masking", SET_MASKING },
	{"set_technique", SET_TECHNIQUE },
	{"set_debug", SET_DEBUG},
};

//variables 
static const std::unordered_map<std::string, float*> var_mapping = {
	//to read settings
	// sight
	{"var_sight",&a_shared.cb_inject_values.eye_sight },
	{"var_sightstrength",&a_shared.cb_inject_values.sightstrength },
	

	//debug
	{"var_testmask",& a_shared.cb_inject_values.testMask },
	{"var_minmask",&a_shared.cb_inject_values.minMask },
	{"var_maxmask",&a_shared.cb_inject_values.maxMask },
	

	// to share variables from addon to technique 
	{UNIF_TECH_DISPLAY, &a_shared.cb_inject_values.tech_display},
	
};

//*****************************************************************************
// for techniques
//to identify the texture usage in technique
#define DEPTH_NAME "DepthBufferTex"
#define STENCIL_NAME "StencilBufferTex"
//#define QV_TARGET_NAME "VREMQuadViewTarget"
//#define VR_ONLY_NAME "VREM_technique_in_VR_only"
//#define VR_ONLY_EFFECT "VRONLY_VREM.fx"
/*#define QVALL 0
#define QVOUTER 1
#define QVINNER 2
*/

//to inject textures in technique
// texture slot -> semantic used in the techniques (.fx). nullptr = slot not exposed to techniques
struct tex_slot_binding {
	const char* semantic;
	bool        stencil;     // read the stencil plane if the source is a depth-stencil
};
inline constexpr tex_slot_binding TEX_SLOT_BINDINGS[TEXCOUNT] = {
	{ "STENCIL",   true },    // slot 0
	{ "DEPTH", true  },    // slot 1
};


/*
// to trigger render targfet tracking depending on settings (no single options)
inline bool settings_for_render_target()
{
	return (	
		(a_shared.VREM_setting[SET_TECHNIQUE] && g_shared_state->technique_enabled) || (a_shared.VREM_setting[SET_MISC] && a_shared.cb_inject_values.maskLabels)
		);
}
*/