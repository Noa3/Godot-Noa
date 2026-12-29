/**************************************************************************/
/*  dlss_plugin.cpp                                                       */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "dlss_plugin.h"

#include <godot_cpp/classes/dir_access.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

// clang-format off
// NGX's headers expect the Vulkan types to be declared before they are included.
#include <vulkan/vulkan.h>

// Headers of NVIDIA's NGX SDK. They come from the SDK the developer downloaded (see build.py);
// they are not part of this repository.
#include <nvsdk_ngx_helpers_vk.h>
#include <nvsdk_ngx_helpers_dlssd_vk.h>

#include <nvsdk_ngx_helpers.h>
#include <nvsdk_ngx_vk.h>
// clang-format on

#include <algorithm>
#include <cmath>
#include <string>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

using namespace godot;

namespace {

// DLSS needs the NGX project id to look like a GUID. The developer can set their own in the project settings
// (rendering/scaling_3d/dlss/project_id); NVIDIA hands out application ids to studios that ask for one.
const char *SETTING_PROJECT_ID = "rendering/scaling_3d/dlss/project_id";
// DLSS model presets (letters, see NVIDIA's programming guide). "default" lets NGX choose, which for Performance and Ultra
// Performance means the newest second generation models (presets M and L). On the first RTX 5090 run those two gave a black
// picture, so the shipped default is the long established preset K for Super Resolution and D for Ray Reconstruction.
const char *SETTING_PRESET = "rendering/scaling_3d/dlss/render_preset";
const char *SETTING_RR_PRESET = "rendering/scaling_3d/dlss/rr_render_preset";
// 0 = off, 1 = NGX's log lines go to the console, 2 = verbose. Read when the game starts.
const char *SETTING_LOG_LEVEL = "rendering/scaling_3d/dlss/log_level";
// Ray Reconstruction is off until it is shown to work on real hardware (the first RTX 5090 run gave a black picture).
// Set this to true to try it.
const char *SETTING_RAY_RECONSTRUCTION = "rendering/scaling_3d/dlss/ray_reconstruction";

bool ray_reconstruction_enabled() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	return ps && ps->has_setting(SETTING_RAY_RECONSTRUCTION) && bool(ps->get_setting(SETTING_RAY_RECONSTRUCTION));
}

// Switches for trying out what makes Ray Reconstruction show a picture: one setting with a comma separated list, for example
// "matrices,frame_time=16.7". Debugging only; every token is explained in the package README. The default is an empty list.
const char *SETTING_RR_DEBUG = "rendering/scaling_3d/dlss/rr_debug";

struct RRDebugOptions {
	bool no_mv_low_res = false; // Do not tell NGX that the motion vectors are at render resolution.
	int depth_inverted = -1; // -1: as the engine says, 0: normal depth, 1: reversed depth.
	bool no_spec_mv = false; // Do not hand over the specular motion vectors.
	// The world to view and view to clip matrices. 1: as NVIDIA's own Godot integration does it (the camera projection, row
	// major); 2: the same transposed; 3: with the view to clip matrix the GPU uses (flipped y, reversed depth); 0: none.
	int matrices = 1;
	float frame_time_ms = -1.0f; // -1: the engine's frame time.
	float pre_exposure = 1.0f;
	float exposure_scale = 1.0f;
	bool no_jitter = false; // Hand over a jitter of zero.
	bool reset = false; // Tell NGX to reset its history every frame.
	bool jitter_neg = false; // Hand over the negated jitter.
};

String rr_debug_string() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	if (ps && ps->has_setting(SETTING_RR_DEBUG)) {
		return String(ps->get_setting(SETTING_RR_DEBUG)).strip_edges();
	}
	return String();
}

RRDebugOptions parse_rr_debug(const String &p_text) {
	RRDebugOptions o;
	PackedStringArray tokens = p_text.split(",", false);
	for (const String &raw : tokens) {
		const String token = raw.strip_edges().to_lower();
		const int eq = token.find("=");
		const String key = eq >= 0 ? token.substr(0, eq) : token;
		const String value = eq >= 0 ? token.substr(eq + 1) : String();
		if (key == "no_mv_low_res") {
			o.no_mv_low_res = true;
		} else if (key == "depth_inverted") {
			o.depth_inverted = value.to_int() ? 1 : 0;
		} else if (key == "no_spec_mv") {
			o.no_spec_mv = true;
		} else if (key == "no_matrices") {
			o.matrices = 0;
		} else if (key == "matrices") {
			o.matrices = 1;
		} else if (key == "matrices_t") {
			o.matrices = 2;
		} else if (key == "matrices_gpu") {
			o.matrices = 3;
		} else if (key == "frame_time") {
			o.frame_time_ms = value.to_float();
		} else if (key == "pre_exposure") {
			o.pre_exposure = value.to_float();
		} else if (key == "exposure_scale") {
			o.exposure_scale = value.to_float();
		} else if (key == "no_jitter") {
			o.no_jitter = true;
		} else if (key == "reset") {
			o.reset = true;
		} else if (key == "jitter_neg") {
			o.jitter_neg = true;
		} else if (!key.is_empty()) {
			UtilityFunctions::print("DLSS package: unknown rr_debug token '", token, "'.");
		}
	}
	return o;
}

// The value NGX takes for a preset letter: A is 1 ... K is 11. 0 is "let NGX choose".
int preset_from_setting(const char *p_setting, const char *p_default) {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	String letter = p_default;
	if (ps && ps->has_setting(p_setting)) {
		letter = String(ps->get_setting(p_setting));
	}
	letter = letter.strip_edges().to_upper();
	if (letter.is_empty() || letter[0] < 'A' || letter[0] > 'O' || letter == "DEFAULT") {
		return 0;
	}
	return (int)(letter[0] - 'A') + 1;
}

String preset_name(int p_preset) {
	return p_preset <= 0 ? String("default") : String::chr((char32_t)('A' + p_preset - 1));
}

void NVSDK_CONV ngx_log_callback(const char *p_message, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature) {
	UtilityFunctions::print("NGX: ", String::utf8(p_message).strip_edges());
}

std::wstring to_wide(const String &p_string) {
	std::wstring ret;
	ret.reserve(p_string.length());
	for (int64_t i = 0; i < p_string.length(); i++) {
		ret.push_back((wchar_t)p_string[i]);
	}
	return ret;
}

// The same GUID for the same project name, so NVIDIA's per-application data stays stable between runs.
String guid_from_text(const String &p_text) {
	uint64_t h1 = 1469598103934665603ULL;
	uint64_t h2 = 1099511628211ULL;
	CharString utf8 = p_text.utf8();
	for (int i = 0; i < utf8.length(); i++) {
		h1 = (h1 ^ (uint8_t)utf8[i]) * 1099511628211ULL;
		h2 = (h2 + (uint8_t)utf8[i]) * 14029467366897019727ULL;
	}
	char buf[40];
	snprintf(buf, sizeof(buf), "%08x-%04x-%04x-%04x-%012llx", (uint32_t)(h1 >> 32), (uint32_t)((h1 >> 16) & 0xffff), (uint32_t)(0x4000 | (h1 & 0x0fff)), (uint32_t)(0x8000 | ((h2 >> 48) & 0x3fff)), (unsigned long long)(h2 & 0xffffffffffffULL));
	return String(buf);
}

String get_project_id() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	String id;
	if (ps && ps->has_setting(SETTING_PROJECT_ID)) {
		id = ps->get_setting(SETTING_PROJECT_ID);
	}
	if (id.is_empty()) {
		String name = ps ? String(ps->get_setting("application/config/name", "Godot-Noa project")) : String("Godot-Noa project");
		id = guid_from_text("godot-noa:" + name);
	}
	return id;
}

// NGX writes logs and caches there. It has to exist and be writable.
std::wstring get_data_path() {
	String dir = OS::get_singleton()->get_user_data_dir().path_join("nvidia_ngx");
	DirAccess::make_dir_recursive_absolute(dir);
	return to_wide(dir);
}

// Folders that NGX searches for libnvidia-ngx-dlss.so besides the folder of the executable:
// the folder of this extension (build.py puts the runtime library there).
std::wstring get_library_dir() {
	String path = ProjectSettings::get_singleton()->globalize_path("res://");
	String ext = OS::get_singleton()->get_executable_path().get_base_dir();
	return to_wide(ext.is_empty() ? path : ext);
}

struct NGXSetup {
	std::wstring data_path;
	std::wstring lib_dir;
	const wchar_t *paths[1];
	NVSDK_NGX_FeatureCommonInfo common = {};
	NVSDK_NGX_FeatureDiscoveryInfo info = {};
	std::string project_id;
	std::string engine_version;

	explicit NGXSetup(NVSDK_NGX_Feature p_feature = NVSDK_NGX_Feature_SuperSampling) {
		data_path = get_data_path();
		lib_dir = get_library_dir();
		paths[0] = lib_dir.c_str();
		common.PathListInfo.Path = paths;
		common.PathListInfo.Length = 1;
		ProjectSettings *ps = ProjectSettings::get_singleton();
		const int log_level = ps && ps->has_setting(SETTING_LOG_LEVEL) ? (int)ps->get_setting(SETTING_LOG_LEVEL) : 0;
		if (log_level > 0) {
			common.LoggingInfo.LoggingCallback = ngx_log_callback;
			common.LoggingInfo.MinimumLoggingLevel = log_level >= 2 ? NVSDK_NGX_LOGGING_LEVEL_VERBOSE : NVSDK_NGX_LOGGING_LEVEL_ON;
			common.LoggingInfo.DisableOtherLoggingSinks = false;
		}
		CharString id = get_project_id().utf8();
		project_id = id.get_data();
		Dictionary version = Engine::get_singleton() ? Engine::get_singleton()->get_version_info() : Dictionary();
		engine_version = String(version.get("string", "4.9")).utf8().get_data();
		info.SDKVersion = NVSDK_NGX_Version_API;
		info.FeatureID = p_feature;
		info.Identifier.IdentifierType = NVSDK_NGX_Application_Identifier_Type_Project_Id;
		info.Identifier.v.ProjectDesc.ProjectId = project_id.c_str();
		info.Identifier.v.ProjectDesc.EngineType = NVSDK_NGX_ENGINE_TYPE_CUSTOM;
		info.Identifier.v.ProjectDesc.EngineVersion = engine_version.c_str();
		info.ApplicationDataPath = data_path.c_str();
		info.FeatureInfo = &common;
	}
};

PackedStringArray to_names(uint32_t p_count, VkExtensionProperties *p_props) {
	PackedStringArray ret;
	for (uint32_t i = 0; i < p_count; i++) {
		ret.push_back(String(p_props[i].extensionName));
	}
	return ret;
}

PFN_vkGetInstanceProcAddr get_vk_gipa() {
#ifdef _WIN32
	HMODULE lib = GetModuleHandleA("vulkan-1.dll");
	return lib ? (PFN_vkGetInstanceProcAddr)GetProcAddress(lib, "vkGetInstanceProcAddr") : nullptr;
#else
	// Godot has loaded the Vulkan loader already; RTLD_NOLOAD returns the same library.
	void *lib = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_NOLOAD);
	if (!lib) {
		lib = dlopen("libvulkan.so", RTLD_LAZY | RTLD_NOLOAD);
	}
	return lib ? (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr") : nullptr;
#endif
}

bool is_depth_format(VkFormat p_format) {
	switch (p_format) {
		case VK_FORMAT_D16_UNORM:
		case VK_FORMAT_X8_D24_UNORM_PACK32:
		case VK_FORMAT_D32_SFLOAT:
		case VK_FORMAT_D16_UNORM_S8_UINT:
		case VK_FORMAT_D24_UNORM_S8_UINT:
		case VK_FORMAT_D32_SFLOAT_S8_UINT:
			return true;
		default:
			return false;
	}
}

// The quality presets and the ratio of render size to output size they stand for.
const NVSDK_NGX_PerfQuality_Value PRESETS[] = {
	NVSDK_NGX_PerfQuality_Value_UltraPerformance,
	NVSDK_NGX_PerfQuality_Value_MaxPerf,
	NVSDK_NGX_PerfQuality_Value_Balanced,
	NVSDK_NGX_PerfQuality_Value_MaxQuality,
	NVSDK_NGX_PerfQuality_Value_UltraQuality,
	NVSDK_NGX_PerfQuality_Value_DLAA,
};

// The render sizes DLSS wants for one quality mode. Super Resolution allows a range around the optimal size, Ray
// Reconstruction does not (no dynamic resolution), and both want the optimal size exactly when the feature is created.
NVSDK_NGX_Result get_optimal_settings(bool p_rr, NVSDK_NGX_Parameter *p_capabilities, unsigned int p_width, unsigned int p_height, NVSDK_NGX_PerfQuality_Value p_preset, unsigned int &r_opt_w, unsigned int &r_opt_h, unsigned int &r_max_w, unsigned int &r_max_h, unsigned int &r_min_w, unsigned int &r_min_h) {
	float sharpness = 0.0f;
	if (!p_rr) {
		return NGX_DLSS_GET_OPTIMAL_SETTINGS(p_capabilities, p_width, p_height, p_preset, &r_opt_w, &r_opt_h, &r_max_w, &r_max_h, &r_min_w, &r_min_h, &sharpness);
	}
	// NVIDIA's helper for this lives in headers that need Direct3D or CUDA; this is the same code.
	void *callback = nullptr;
	NVSDK_NGX_Parameter_GetVoidPointer(p_capabilities, NVSDK_NGX_Parameter_DLSSDOptimalSettingsCallback, &callback);
	if (!callback) {
		return NVSDK_NGX_Result_FAIL_OutOfDate;
	}
	NVSDK_NGX_Parameter_SetUI(p_capabilities, NVSDK_NGX_Parameter_Width, p_width);
	NVSDK_NGX_Parameter_SetUI(p_capabilities, NVSDK_NGX_Parameter_Height, p_height);
	NVSDK_NGX_Parameter_SetI(p_capabilities, NVSDK_NGX_Parameter_PerfQualityValue, p_preset);
	NVSDK_NGX_Parameter_SetI(p_capabilities, NVSDK_NGX_Parameter_RTXValue, false);
	NVSDK_NGX_Result res = ((PFN_NVSDK_NGX_DLSS_GetOptimalSettingsCallback)callback)(p_capabilities);
	if (NVSDK_NGX_FAILED(res)) {
		return res;
	}
	NVSDK_NGX_Parameter_GetUI(p_capabilities, NVSDK_NGX_Parameter_OutWidth, &r_opt_w);
	NVSDK_NGX_Parameter_GetUI(p_capabilities, NVSDK_NGX_Parameter_OutHeight, &r_opt_h);
	r_max_w = r_min_w = r_opt_w;
	r_max_h = r_min_h = r_opt_h;
	return res;
}

} // namespace

DLSSPlugin::~DLSSPlugin() {
	// The engine calls _shutdown, but a plug-in that was never initialized has nothing to free.
}

String DLSSPlugin::_get_name() const {
	return "dlss";
}

String DLSSPlugin::_get_display_name() const {
	return "NVIDIA DLSS";
}

int32_t DLSSPlugin::_get_features() const {
	return FEATURE_UPSCALING | (rr_available && ray_reconstruction_enabled() ? FEATURE_RAY_RECONSTRUCTION : 0);
}

String DLSSPlugin::_get_license_url() const {
	return "https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt";
}

String DLSSPlugin::_get_license_notice() const {
	return String(
				   "This game uses NVIDIA DLSS through NVIDIA's NGX SDK, which is under the NVIDIA RTX SDKs License.\n"
				   "Before you ship, the license asks you to:\n"
				   "- show the NVIDIA logo on the splash screen, in the about box and in the credits (the license says how),\n"
				   "- tell NVIDIA before a commercial release,\n"
				   "- ship NVIDIA's runtime library only inside your game, and only for systems with an NVIDIA GPU,\n"
				   "- pass on terms that are at least as protective as NVIDIA's to the people you give the game to.\n"
				   "NVIDIA may also use screenshots of your game for marketing. Read the full license: ") +
			_get_license_url();
}

// Super Resolution and Ray Reconstruction may ask for different extensions; the plug-in offers both, so it asks for the union.
static const NVSDK_NGX_Feature FEATURES[] = { NVSDK_NGX_Feature_SuperSampling, NVSDK_NGX_Feature_RayReconstruction };

PackedStringArray DLSSPlugin::_get_vulkan_instance_extensions() const {
	PackedStringArray ret;
	for (NVSDK_NGX_Feature feature : FEATURES) {
		NGXSetup setup(feature);
		uint32_t count = 0;
		VkExtensionProperties *props = nullptr;
		NVSDK_NGX_Result res = NVSDK_NGX_VULKAN_GetFeatureInstanceExtensionRequirements(&setup.info, &count, &props);
		if (NVSDK_NGX_FAILED(res) || props == nullptr) {
			continue;
		}
		for (const String &name : to_names(count, props)) {
			if (!ret.has(name)) {
				ret.push_back(name);
			}
		}
	}
	return ret;
}

PackedStringArray DLSSPlugin::_get_vulkan_device_extensions(int64_t p_instance, int64_t p_physical_device) const {
	PackedStringArray ret;
	for (NVSDK_NGX_Feature feature : FEATURES) {
		NGXSetup setup(feature);
		uint32_t count = 0;
		VkExtensionProperties *props = nullptr;
		NVSDK_NGX_Result res = NVSDK_NGX_VULKAN_GetFeatureDeviceExtensionRequirements((VkInstance)p_instance, (VkPhysicalDevice)p_physical_device, &setup.info, &count, &props);
		if (NVSDK_NGX_FAILED(res) || props == nullptr) {
			continue;
		}
		for (const String &name : to_names(count, props)) {
			if (!ret.has(name)) {
				ret.push_back(name);
			}
		}
	}
	return ret;
}

bool DLSSPlugin::_initialize(const Dictionary &p_device_info) {
	if (initialized) {
		return true;
	}
	if (String(p_device_info.get("api", "")) != "vulkan") {
		return false;
	}
	// 0x10DE is NVIDIA's PCI vendor id.
	if (String(p_device_info.get("vendor", "")).to_lower().find("nvidia") < 0 && int64_t(p_device_info.get("vendor_id", 0)) != 0x10DE && String(p_device_info.get("vendor", "")) != "") {
		return false;
	}

	vk_instance = p_device_info.get("instance", 0);
	vk_device = p_device_info.get("device", 0);
	int64_t physical_device = p_device_info.get("physical_device", 0);
	if (!vk_instance || !vk_device || !physical_device) {
		return false;
	}

	// Everything NGX asked for must have been enabled when the instance and the device were created. Missing ones
	// are the first thing to look at when a feature is created but gives no picture.
	{
		ProjectSettings *ps = ProjectSettings::get_singleton();
		const bool verbose = ps && ps->has_setting(SETTING_LOG_LEVEL) && (int)ps->get_setting(SETTING_LOG_LEVEL) > 0;
		if (p_device_info.has("enabled_instance_extensions") && p_device_info.has("enabled_device_extensions")) {
			PackedStringArray enabled_instance = p_device_info["enabled_instance_extensions"];
			PackedStringArray enabled_device = p_device_info["enabled_device_extensions"];
			PackedStringArray wanted_instance = _get_vulkan_instance_extensions();
			PackedStringArray wanted_device = _get_vulkan_device_extensions(vk_instance, physical_device);
			PackedStringArray missing;
			for (const String &name : wanted_instance) {
				if (!enabled_instance.has(name)) {
					missing.push_back("instance " + name);
				}
			}
			for (const String &name : wanted_device) {
				if (!enabled_device.has(name)) {
					missing.push_back("device " + name);
				}
			}
			if (!missing.is_empty()) {
				UtilityFunctions::print("DLSS package: NGX asked for Vulkan extensions that are not enabled: ", missing);
			}
			if (verbose) {
				UtilityFunctions::print("DLSS package: NGX asked for the instance extensions ", wanted_instance, " and the device extensions ", wanted_device, ".");
				UtilityFunctions::print("DLSS package: enabled device features of packages: ", p_device_info.get("enabled_features", PackedStringArray()), ", ", enabled_device.size(), " device and ", enabled_instance.size(), " instance extensions in total.");
			}
		} else if (verbose) {
			UtilityFunctions::print("DLSS package: this engine does not report its enabled Vulkan extensions.");
		}
	}

	NGXSetup setup;
	PFN_vkGetInstanceProcAddr gipa = get_vk_gipa();
	NVSDK_NGX_Result res = NVSDK_NGX_VULKAN_Init_with_ProjectID(setup.project_id.c_str(), NVSDK_NGX_ENGINE_TYPE_CUSTOM, setup.engine_version.c_str(), setup.data_path.c_str(), (VkInstance)vk_instance, (VkPhysicalDevice)physical_device, (VkDevice)vk_device, gipa, nullptr, &setup.common, NVSDK_NGX_Version_API);
	if (NVSDK_NGX_FAILED(res)) {
		UtilityFunctions::print("DLSS package: NGX did not start (", String::num_int64((int64_t)res, 16), "). The NVIDIA driver is probably too old or the library libnvidia-ngx-dlss.so was not found next to the game.");
		return false;
	}

	res = NVSDK_NGX_VULKAN_GetCapabilityParameters(&capabilities);
	if (NVSDK_NGX_FAILED(res) || capabilities == nullptr) {
		NVSDK_NGX_VULKAN_Shutdown1((VkDevice)vk_device);
		capabilities = nullptr;
		return false;
	}

	int needs_update = 0;
	NVSDK_NGX_Parameter_GetI(capabilities, NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &needs_update);
	int available = 0;
	NVSDK_NGX_Parameter_GetI(capabilities, NVSDK_NGX_Parameter_SuperSampling_Available, &available);
	if (needs_update || !available) {
		needs_driver_update = needs_update != 0;
		UtilityFunctions::print(needs_update ? "DLSS package: this NVIDIA driver is too old for DLSS." : "DLSS package: DLSS is not available on this GPU.");
		NVSDK_NGX_VULKAN_DestroyParameters(capabilities);
		capabilities = nullptr;
		NVSDK_NGX_VULKAN_Shutdown1((VkDevice)vk_device);
		return false;
	}

	// Ray Reconstruction needs its own runtime library (libnvidia-ngx-dlssd.so); without it only upscaling is offered.
	int rr_ok = 0;
	NVSDK_NGX_Parameter_GetI(capabilities, NVSDK_NGX_Parameter_SuperSamplingDenoising_Available, &rr_ok);
	rr_available = rr_ok != 0;

	initialized = true;
	return true;
}

void DLSSPlugin::_wait_idle() const {
	PFN_vkGetInstanceProcAddr gipa = get_vk_gipa();
	if (!gipa || !vk_instance || !vk_device) {
		return;
	}
	PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa((VkInstance)vk_instance, "vkGetDeviceProcAddr");
	if (!gdpa) {
		return;
	}
	PFN_vkDeviceWaitIdle wait_idle = (PFN_vkDeviceWaitIdle)gdpa((VkDevice)vk_device, "vkDeviceWaitIdle");
	if (wait_idle) {
		wait_idle((VkDevice)vk_device);
	}
}

void DLSSPlugin::_release_view(ViewState &p_view) {
	if (p_view.feature) {
		NVSDK_NGX_VULKAN_ReleaseFeature(p_view.feature);
		p_view.feature = nullptr;
	}
	if (p_view.params) {
		NVSDK_NGX_VULKAN_DestroyParameters(p_view.params);
		p_view.params = nullptr;
	}
}

void DLSSPlugin::_shutdown() {
	if (!initialized) {
		return;
	}
	_wait_idle();
	for (Context *context : contexts) {
		for (ViewState &view : context->views) {
			_release_view(view);
		}
		memdelete(context);
	}
	contexts.clear();
	if (capabilities) {
		NVSDK_NGX_VULKAN_DestroyParameters(capabilities);
		capabilities = nullptr;
	}
	NVSDK_NGX_VULKAN_Shutdown1((VkDevice)vk_device);
	initialized = false;
	rr_available = false;
}

Vector2i DLSSPlugin::_get_render_size(const Vector2i &p_target_size, float p_scale) const {
	Vector2i wanted(MAX(1, (int)std::ceil(p_target_size.x * p_scale)), MAX(1, (int)std::ceil(p_target_size.y * p_scale)));
	if (!initialized || !capabilities) {
		return wanted;
	}

	// DLSS wants exactly the optimal size of one of its quality modes when the feature is created, and Ray
	// Reconstruction has no dynamic resolution at all. So the scale is rounded to the mode whose optimal size is
	// closest, never anything in between. (Super Resolution alone would accept a range around the optimal size.)
	const bool rr = rr_available && ray_reconstruction_enabled();
	Vector2i best = wanted;
	int64_t best_distance = INT64_MAX;
	for (NVSDK_NGX_PerfQuality_Value preset : PRESETS) {
		unsigned int opt_w = 0, opt_h = 0, max_w = 0, max_h = 0, min_w = 0, min_h = 0;
		NVSDK_NGX_Result res = get_optimal_settings(rr, capabilities, p_target_size.x, p_target_size.y, preset, opt_w, opt_h, max_w, max_h, min_w, min_h);
		if (NVSDK_NGX_FAILED(res) || opt_w == 0 || opt_h == 0) {
			continue;
		}
		Vector2i candidate((int)opt_w, (int)opt_h);
		int64_t distance = std::abs((int64_t)candidate.x - wanted.x) + std::abs((int64_t)candidate.y - wanted.y);
		if (distance < best_distance) {
			best_distance = distance;
			best = candidate;
		}
	}
	return Vector2i(MIN(best.x, p_target_size.x), MIN(best.y, p_target_size.y));
}

int64_t DLSSPlugin::_create_context(const Dictionary &p_info) {
	ERR_FAIL_COND_V(!initialized, 0);
	Vector2i render_size = p_info.get("render_size", Vector2i());
	Vector2i target_size = p_info.get("target_size", Vector2i());
	int view_count = MAX(1, (int)p_info.get("view_count", 1));
	ERR_FAIL_COND_V(render_size.x <= 0 || render_size.y <= 0 || target_size.x <= 0 || target_size.y <= 0, 0);

	// Pick the preset DLSS has to be told about: the one whose optimal render size is closest to ours.
	const bool rr = rr_available && ray_reconstruction_enabled();
	int64_t best_distance = INT64_MAX;
	NVSDK_NGX_PerfQuality_Value quality = NVSDK_NGX_PerfQuality_Value_Balanced;
	for (NVSDK_NGX_PerfQuality_Value preset : PRESETS) {
		unsigned int opt_w = 0, opt_h = 0, max_w = 0, max_h = 0, min_w = 0, min_h = 0;
		if (NVSDK_NGX_FAILED(get_optimal_settings(rr, capabilities, target_size.x, target_size.y, preset, opt_w, opt_h, max_w, max_h, min_w, min_h)) || opt_w == 0) {
			continue;
		}
		int64_t distance = std::abs((int64_t)opt_w - render_size.x) + std::abs((int64_t)opt_h - render_size.y);
		if (distance < best_distance) {
			best_distance = distance;
			quality = preset;
		}
	}
	if (best_distance != 0) {
		UtilityFunctions::print("DLSS package: the render size ", render_size.x, "x", render_size.y, " is not the optimal size of any DLSS quality mode (closest is off by ", String::num_int64(best_distance), " pixels); DLSS may give a wrong picture.");
	}
	if (rr_available) {
		// Both libraries should agree on the sizes; print it when they do not.
		unsigned int sr_w = 0, sr_h = 0, rr_w = 0, rr_h = 0, dummy_a = 0, dummy_b = 0, dummy_c = 0, dummy_d = 0;
		if (!NVSDK_NGX_FAILED(get_optimal_settings(false, capabilities, target_size.x, target_size.y, quality, sr_w, sr_h, dummy_a, dummy_b, dummy_c, dummy_d)) && !NVSDK_NGX_FAILED(get_optimal_settings(true, capabilities, target_size.x, target_size.y, quality, rr_w, rr_h, dummy_a, dummy_b, dummy_c, dummy_d)) && (sr_w != rr_w || sr_h != rr_h)) {
			UtilityFunctions::print("DLSS package: the optimal size of quality mode ", (int)quality, " is ", String::num_int64(sr_w), "x", String::num_int64(sr_h), " for Super Resolution and ", String::num_int64(rr_w), "x", String::num_int64(rr_h), " for Ray Reconstruction.");
		}
	}

	Context *context = memnew(Context);
	context->render_size = render_size;
	context->target_size = target_size;
	context->perf_quality = (int)quality;
	context->views.resize(view_count);
	contexts.push_back(context);
	return (int64_t)(uintptr_t)context;
}

void DLSSPlugin::_destroy_context(int64_t p_context) {
	Context *context = (Context *)(uintptr_t)p_context;
	ERR_FAIL_NULL(context);
	auto it = std::find(contexts.begin(), contexts.end(), context);
	ERR_FAIL_COND(it == contexts.end());
	// The GPU may still be working on the last frame that used these features.
	_wait_idle();
	for (ViewState &view : context->views) {
		_release_view(view);
	}
	contexts.erase(it);
	memdelete(context);
}

bool DLSSPlugin::_needs_decoded_motion_vectors() const {
	return true;
}

bool DLSSPlugin::_is_ready(int64_t p_context) const {
	const Context *context = (const Context *)(uintptr_t)p_context;
	return context && !context->failed;
}

namespace {

struct TextureRef {
	NVSDK_NGX_Resource_VK resource = {};
	bool valid = false;
};

TextureRef make_resource(const Variant &p_texture, bool p_read_write) {
	TextureRef ret;
	if (p_texture.get_type() != Variant::DICTIONARY) {
		return ret;
	}
	Dictionary texture = p_texture;
	VkImageView view = (VkImageView)(int64_t)texture.get("view", 0);
	VkImage image = (VkImage)(int64_t)texture.get("image", 0);
	if (!view || !image) {
		return ret;
	}
	VkFormat format = (VkFormat)(int64_t)texture.get("native_format", 0);
	VkImageSubresourceRange range = {};
	range.aspectMask = is_depth_format(format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	range.baseMipLevel = 0;
	range.levelCount = 1;
	range.baseArrayLayer = 0;
	range.layerCount = 1;
	ret.resource = NVSDK_NGX_Create_ImageView_Resource_VK(view, image, range, format, (unsigned int)(int)texture.get("width", 0), (unsigned int)(int)texture.get("height", 0), p_read_write);
	ret.valid = true;
	return ret;
}

} // namespace

void DLSSPlugin::_evaluate(int64_t p_context, const Dictionary &p_params) {
	Context *context = (Context *)(uintptr_t)p_context;
	ERR_FAIL_NULL(context);
	if (context->failed) {
		return;
	}

	VkCommandBuffer cmd = (VkCommandBuffer)(int64_t)p_params.get("command_buffer", 0);
	ERR_FAIL_COND(!cmd);
	int view_index = p_params.get("view", 0);
	ERR_FAIL_INDEX(view_index, (int)context->views.size());
	ViewState &view = context->views[view_index];

	bool reverse_depth = p_params.get("reverse_depth", true);
	Dictionary exposure_dict = p_params.get("exposure", Dictionary());
	bool has_exposure = p_params.get("exposure", Variant()).get_type() == Variant::DICTIONARY;

	// The path traced renderer hands over guide buffers when it wants Ray Reconstruction: it denoises and upscales in one step.
	Dictionary guides = p_params.get("guides", Dictionary());
	TextureRef diffuse_albedo = make_resource(guides.get("diffuse_albedo", Variant()), false);
	TextureRef specular_albedo = make_resource(guides.get("specular_albedo", Variant()), false);
	TextureRef normal_roughness = make_resource(guides.get("normal_roughness", Variant()), false);
	TextureRef specular_mvec = make_resource(guides.get("specular_motion_vectors", Variant()), false);
	const bool use_rr = rr_available && diffuse_albedo.valid && specular_albedo.valid && normal_roughness.valid;
	if (!guides.is_empty() && !use_rr) {
		WARN_PRINT_ONCE("DLSS package: guide buffers were passed but Ray Reconstruction is not available; upscaling without denoising.");
	}
	// Ray Reconstruction has no exposure input; DLSS Super Resolution does (otherwise it measures exposure itself).
	if (use_rr) {
		has_exposure = false;
	}

	// NGX creates a feature on a command buffer, so it happens here, on the first frame (and again if the
	// depth convention, the exposure input or the feature itself changed, because those are creation flags).
	const int wanted_preset = use_rr ? preset_from_setting(SETTING_RR_PRESET, "default") : preset_from_setting(SETTING_PRESET, "K");
	// Switches for finding out why Ray Reconstruction shows no picture (empty by default, see rr_debug_string()).
	const String debug_text = use_rr ? rr_debug_string() : String();
	const RRDebugOptions dbg = parse_rr_debug(debug_text);
	if (dbg.depth_inverted >= 0) {
		reverse_depth = dbg.depth_inverted == 1;
	}
	if (view.feature && (view.reverse_depth != reverse_depth || view.has_exposure != has_exposure || view.ray_reconstruction != use_rr || view.preset != wanted_preset || view.debug_options != debug_text)) {
		_wait_idle();
		_release_view(view);
	}
	if (!view.feature) {
		NVSDK_NGX_Result res = NVSDK_NGX_VULKAN_AllocateParameters(&view.params);
		if (NVSDK_NGX_FAILED(res) || !view.params) {
			context->failed = true;
			ERR_FAIL_MSG("DLSS package: could not allocate NGX parameters.");
		}
		// The model preset is a creation time hint, the same for every quality mode.
		{
			static const char *const sr_hints[] = {
				NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,
				NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance,
				NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance, NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraQuality
			};
			static const char *const rr_hints[] = {
				NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_DLAA, NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_Quality,
				NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_Balanced, NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_Performance,
				NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_UltraPerformance, NVSDK_NGX_Parameter_RayReconstruction_Hint_Render_Preset_UltraQuality
			};
			for (const char *hint : (use_rr ? rr_hints : sr_hints)) {
				NVSDK_NGX_Parameter_SetUI(view.params, hint, (unsigned int)wanted_preset);
			}
		}
		// The engine renders in linear HDR, with motion vectors at render resolution and not jittered.
		// NGX refuses Ray Reconstruction without the HDR flag ("HDR Color required"), so the flag is always set.
		int flags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR;
		if (!dbg.no_mv_low_res) {
			flags |= NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
		}
		if (reverse_depth) {
			flags |= NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
		}
		if (use_rr) {
			NVSDK_NGX_DLSSD_Create_Params create = {};
			create.InDenoiseMode = NVSDK_NGX_DLSS_Denoise_Mode_DLUnified;
			// The engine packs roughness into the alpha channel of the normals buffer.
			create.InRoughnessMode = NVSDK_NGX_DLSS_Roughness_Mode_Packed;
			create.InUseHWDepth = NVSDK_NGX_DLSS_Depth_Type_HW;
			create.InWidth = context->render_size.x;
			create.InHeight = context->render_size.y;
			create.InTargetWidth = context->target_size.x;
			create.InTargetHeight = context->target_size.y;
			create.InPerfQualityValue = (NVSDK_NGX_PerfQuality_Value)context->perf_quality;
			create.InFeatureCreateFlags = flags;
			res = NGX_VULKAN_CREATE_DLSSD_EXT1((VkDevice)vk_device, cmd, 1, 1, &view.feature, view.params, &create);
		} else {
			NVSDK_NGX_DLSS_Create_Params create = {};
			create.Feature.InWidth = context->render_size.x;
			create.Feature.InHeight = context->render_size.y;
			create.Feature.InTargetWidth = context->target_size.x;
			create.Feature.InTargetHeight = context->target_size.y;
			create.Feature.InPerfQualityValue = (NVSDK_NGX_PerfQuality_Value)context->perf_quality;
			if (!has_exposure) {
				flags |= NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
			}
			create.InFeatureCreateFlags = flags;
			res = NGX_VULKAN_CREATE_DLSS_EXT1((VkDevice)vk_device, cmd, 1, 1, &view.feature, view.params, &create);
		}
		if (NVSDK_NGX_FAILED(res) || !view.feature) {
			context->failed = true;
			_release_view(view);
			ERR_FAIL_MSG("DLSS package: NGX could not create the DLSS feature (result 0x" + String::num_int64((int64_t)res, 16) + "). DLSS is off for this viewport; the plain scaled picture is shown.");
		}
		view.reverse_depth = reverse_depth;
		view.has_exposure = has_exposure;
		view.ray_reconstruction = use_rr;
		view.preset = wanted_preset;
		view.debug_options = debug_text;
		view.first_evaluate_logged = false;
		view.needs_reset = true;
		// One line per created feature, so a test can see which one runs (Super Resolution or Ray Reconstruction).
		UtilityFunctions::print("DLSS package: created ", use_rr ? "Ray Reconstruction" : "Super Resolution", " feature, ", context->render_size.x, "x", context->render_size.y, " -> ", context->target_size.x, "x", context->target_size.y, ", quality mode ", context->perf_quality, ", model preset ", preset_name(wanted_preset), ", create flags 0x", String::num_int64(flags, 16), debug_text.is_empty() ? String() : String(", rr_debug ") + debug_text);
	}

	TextureRef color = make_resource(p_params.get("color", Variant()), false);
	TextureRef depth = make_resource(p_params.get("depth", Variant()), false);
	TextureRef velocity = make_resource(p_params.get("velocity", Variant()), false);
	TextureRef output = make_resource(p_params.get("output", Variant()), true);
	TextureRef exposure = has_exposure ? make_resource(exposure_dict, false) : TextureRef();
	ERR_FAIL_COND_MSG(!color.valid || !depth.valid || !velocity.valid || !output.valid, "DLSS package: a texture the engine passed has no image view.");

	Vector2i render_size = p_params.get("render_size", context->render_size);
	Vector2 jitter = p_params.get("jitter", Vector2());
	// The history of a new feature is empty: tell NGX to start from scratch on its first frame.
	const int reset = (bool(p_params.get("reset_accumulation", false)) || view.needs_reset || dbg.reset) ? 1 : 0;
	view.needs_reset = false;
	// The engine's velocity is in units of the screen; NGX wants pixels (the same convention FSR 2 uses).
	const float mv_scale_x = (float)render_size.x;
	const float mv_scale_y = (float)render_size.y;
	const float frame_time_ms = dbg.frame_time_ms >= 0.0f ? dbg.frame_time_ms : float(p_params.get("delta_time", 0.0)) * 1000.0f;
	if (dbg.jitter_neg) {
		jitter = -jitter;
	}
	if (dbg.no_jitter) {
		jitter = Vector2();
	}
	// Matrices as 16 floats. NVIDIA's Godot integration (through Streamline) hands over row major matrices built from the
	// camera projection (not jittered) and the inverse of the camera transform: element [r][c] is columns[c][r] of Godot's
	// Projection. "matrices_t" stores the transpose, "matrices_gpu" uses the view to clip matrix of the GPU instead.
	float world_to_view[16] = {};
	float view_to_clip[16] = {};
	if (dbg.matrices != 0) {
		const Projection w2v = p_params.get("world_to_view", Projection());
		const Projection v2c = dbg.matrices == 3 ? Projection(p_params.get("view_to_clip", Projection())) : Projection(p_params.get("cam_projection", Projection()));
		for (int c = 0; c < 4; c++) {
			for (int r = 0; r < 4; r++) {
				const int index = dbg.matrices == 2 ? c * 4 + r : r * 4 + c;
				world_to_view[index] = w2v.columns[c][r];
				view_to_clip[index] = v2c.columns[c][r];
			}
		}
	}

	NVSDK_NGX_Result res;
	bool eval_has_spec_mv = false;
	if (use_rr) {
		NVSDK_NGX_VK_DLSSD_Eval_Params eval = {};
		eval.pInDiffuseAlbedo = &diffuse_albedo.resource;
		eval.pInSpecularAlbedo = &specular_albedo.resource;
		eval.pInNormals = &normal_roughness.resource; // Roughness is in the alpha channel (packed mode).
		eval.pInColor = &color.resource;
		eval.pInOutput = &output.resource;
		eval.pInDepth = &depth.resource;
		eval.pInMotionVectors = &velocity.resource;
		eval.pInMotionVectorsReflections = specular_mvec.valid && !dbg.no_spec_mv ? &specular_mvec.resource : nullptr;
		if (dbg.matrices != 0) {
			eval.pInWorldToViewMatrix = world_to_view;
			eval.pInViewToClipMatrix = view_to_clip;
		}
		eval.InPreExposure = dbg.pre_exposure;
		eval.InExposureScale = dbg.exposure_scale;
		eval_has_spec_mv = eval.pInMotionVectorsReflections != nullptr;
		eval.InJitterOffsetX = jitter.x;
		eval.InJitterOffsetY = jitter.y;
		eval.InRenderSubrectDimensions.Width = (unsigned int)render_size.x;
		eval.InRenderSubrectDimensions.Height = (unsigned int)render_size.y;
		eval.InReset = reset;
		eval.InMVScaleX = mv_scale_x;
		eval.InMVScaleY = mv_scale_y;
		eval.InFrameTimeDeltaInMsec = frame_time_ms;
		res = NGX_VULKAN_EVALUATE_DLSSD_EXT(cmd, view.feature, view.params, &eval);
	} else {
		NVSDK_NGX_VK_DLSS_Eval_Params eval = {};
		eval.Feature.pInColor = &color.resource;
		eval.Feature.pInOutput = &output.resource;
		eval.Feature.InSharpness = 0.0f; // Sharpening is no longer part of DLSS.
		eval.pInDepth = &depth.resource;
		eval.pInMotionVectors = &velocity.resource;
		eval.pInExposureTexture = exposure.valid ? &exposure.resource : nullptr;
		eval.InPreExposure = 1.0f;
		eval.InExposureScale = 1.0f;
		eval.InJitterOffsetX = jitter.x;
		eval.InJitterOffsetY = jitter.y;
		eval.InRenderSubrectDimensions.Width = (unsigned int)render_size.x;
		eval.InRenderSubrectDimensions.Height = (unsigned int)render_size.y;
		eval.InReset = reset;
		eval.InMVScaleX = mv_scale_x;
		eval.InMVScaleY = mv_scale_y;
		eval.InFrameTimeDeltaInMsec = frame_time_ms;
		res = NGX_VULKAN_EVALUATE_DLSS_EXT(cmd, view.feature, view.params, &eval);
	}
	if (!view.first_evaluate_logged) {
		view.first_evaluate_logged = true;
		// Exposure: Ray Reconstruction ignores the exposure texture and takes only the two factors; Super Resolution takes the
		// engine's exposure texture (or measures it itself) and the two factors, which are 1 here.
		const String exposure_text = use_rr ? String("pre-exposure ") + String::num(dbg.pre_exposure) + ", exposure scale " + String::num(dbg.exposure_scale) + ", exposure texture none (not used by Ray Reconstruction)" : String(exposure.valid ? "pre-exposure 1, exposure scale 1, exposure texture from the engine" : "pre-exposure 1, exposure scale 1, exposure texture none (auto exposure)");
		const ProjectSettings *ps = ProjectSettings::get_singleton();
		if (ps && ps->has_setting(SETTING_LOG_LEVEL) && (int)ps->get_setting(SETTING_LOG_LEVEL) > 0) {
			if (use_rr && dbg.matrices != 0) {
				String w2v_text, v2c_text;
				for (int i = 0; i < 16; i++) {
					w2v_text += String::num(world_to_view[i]) + (i < 15 ? " " : "");
					v2c_text += String::num(view_to_clip[i]) + (i < 15 ? " " : "");
				}
				UtilityFunctions::print("DLSS package: Ray Reconstruction matrices as handed over (16 floats, memory order): world to view [", w2v_text, "], view to clip [", v2c_text, "]");
			}
			UtilityFunctions::print("DLSS package: first ", use_rr ? "Ray Reconstruction" : "Super Resolution", " evaluate returned 0x", String::num_int64((int64_t)res, 16), ": render ", render_size.x, "x", render_size.y, ", jitter (", jitter.x, ", ", jitter.y, "), frame time ", frame_time_ms, " ms, reset ", reset, ", reverse depth ", reverse_depth ? "yes" : "no", ", motion vector scale ", mv_scale_x, " x ", mv_scale_y, ", specular motion vectors ", eval_has_spec_mv ? "yes" : "no", ", matrices ", dbg.matrices, ", ", exposure_text);
		}
	}
	if (NVSDK_NGX_FAILED(res)) {
		context->failed = true;
		ERR_FAIL_MSG("DLSS package: NGX failed to evaluate DLSS (result 0x" + String::num_int64((int64_t)res, 16) + "). DLSS is off for this viewport; the plain scaled picture is shown.");
	}
}
