/**************************************************************************/
/*  xess_plugin.cpp                                                       */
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

#include "xess_plugin.h"

#include <godot_cpp/core/error_macros.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

// clang-format off
// XeSS' Vulkan header expects the Vulkan types to be declared before it is included.
#include <vulkan/vulkan.h>

// Headers of Intel's XeSS SDK (MIT licence). They come from the SDK that build.py downloaded.
#include <xess/xess.h>
#include <xess/xess_vk.h>
// clang-format on

#include <algorithm>
#include <cmath>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

using namespace godot;

namespace {

const char *LICENSE_URL = "https://github.com/intel/xess/blob/main/LICENSE.txt";

// Quality presets, from the largest render size to the smallest.
const xess_quality_settings_t PRESETS[] = {
	XESS_QUALITY_SETTING_AA,
	XESS_QUALITY_SETTING_ULTRA_QUALITY_PLUS,
	XESS_QUALITY_SETTING_ULTRA_QUALITY,
	XESS_QUALITY_SETTING_QUALITY,
	XESS_QUALITY_SETTING_BALANCED,
	XESS_QUALITY_SETTING_PERFORMANCE,
	XESS_QUALITY_SETTING_ULTRA_PERFORMANCE,
};

PFN_vkGetInstanceProcAddr get_vk_gipa() {
#ifdef _WIN32
	HMODULE lib = GetModuleHandleA("vulkan-1.dll");
	return lib ? (PFN_vkGetInstanceProcAddr)GetProcAddress(lib, "vkGetInstanceProcAddr") : nullptr;
#else
	void *lib = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_NOLOAD);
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

bool make_view_info(const Variant &p_texture, xess_vk_image_view_info &r_info) {
	if (p_texture.get_type() != Variant::DICTIONARY) {
		return false;
	}
	Dictionary texture = p_texture;
	VkImageView view = (VkImageView)(int64_t)texture.get("view", 0);
	VkImage image = (VkImage)(int64_t)texture.get("image", 0);
	if (!view || !image) {
		return false;
	}
	VkFormat format = (VkFormat)(int64_t)texture.get("native_format", 0);
	r_info = {};
	r_info.imageView = view;
	r_info.image = image;
	r_info.subresourceRange.aspectMask = is_depth_format(format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
	r_info.subresourceRange.baseMipLevel = 0;
	r_info.subresourceRange.levelCount = 1;
	r_info.subresourceRange.baseArrayLayer = 0;
	r_info.subresourceRange.layerCount = 1;
	r_info.format = format;
	r_info.width = (unsigned int)(int)texture.get("width", 0);
	r_info.height = (unsigned int)(int)texture.get("height", 0);
	return true;
}

} // namespace

String XeSSPlugin::_get_name() const {
	return "xess";
}

String XeSSPlugin::_get_display_name() const {
	return "Intel XeSS";
}

int32_t XeSSPlugin::_get_features() const {
	return FEATURE_UPSCALING;
}

String XeSSPlugin::_get_license_url() const {
	return LICENSE_URL;
}

String XeSSPlugin::_get_license_notice() const {
	return String(
				   "This game uses the Intel XeSS SDK (libxess.dll), which is under the Intel Simplified Software License.\n"
				   "When you ship it with your game, the licence asks you to:\n"
				   "- reproduce Intel's copyright notice and the licence terms with the library (the XESS-LICENSE.txt file of the package) in your game's\n"
				   "  documentation or credits,\n"
				   "- not use Intel's name or its suppliers' names to endorse or promote your game without written permission,\n"
				   "- not modify, decompile or reverse engineer the library.\n"
				   "Read the full licence: ") +
			LICENSE_URL;
}

PackedStringArray XeSSPlugin::_get_vulkan_instance_extensions() const {
	PackedStringArray ret;
	uint32_t count = 0;
	const char *const *names = nullptr;
	uint32_t min_api = 0;
	if (xessVKGetRequiredInstanceExtensions(&count, &names, &min_api) != XESS_RESULT_SUCCESS || !names) {
		return ret;
	}
	for (uint32_t i = 0; i < count; i++) {
		ret.push_back(String(names[i]));
	}
	return ret;
}

PackedStringArray XeSSPlugin::_get_vulkan_device_extensions(int64_t p_instance, int64_t p_physical_device) const {
	PackedStringArray ret;
	uint32_t count = 0;
	const char *const *names = nullptr;
	if (xessVKGetRequiredDeviceExtensions((VkInstance)p_instance, (VkPhysicalDevice)p_physical_device, &count, &names) != XESS_RESULT_SUCCESS || !names) {
		return ret;
	}
	for (uint32_t i = 0; i < count; i++) {
		ret.push_back(String(names[i]));
	}
	return ret;
}

PackedStringArray XeSSPlugin::_get_vulkan_device_features() const {
	// mutableDescriptorType is required; XeSS-SR's own list says shaderStorageImageWriteWithoutFormat (the engine enables it
	// anyway), and shaderInt8 and shaderIntegerDotProduct as optional speed-ups.
	PackedStringArray ret;
	ret.push_back("mutable_descriptor_type");
	ret.push_back("shader_integer_dot_product");
	return ret;
}

bool XeSSPlugin::_initialize(const Dictionary &p_device_info) {
	if (initialized) {
		return true;
	}
	if (String(p_device_info.get("api", "")) != "vulkan") {
		return false;
	}
	vk_instance = p_device_info.get("instance", 0);
	vk_physical_device = p_device_info.get("physical_device", 0);
	vk_device = p_device_info.get("device", 0);
	if (!vk_instance || !vk_physical_device || !vk_device) {
		return false;
	}
	PackedStringArray enabled = p_device_info.get("enabled_features", PackedStringArray());
	if (!enabled.has("mutable_descriptor_type")) {
		UtilityFunctions::print("XeSS package: this GPU or driver does not offer VK_EXT_mutable_descriptor_type, which XeSS needs.");
		return false;
	}

	xess_result_t res = xessVKCreateContext((VkInstance)vk_instance, (VkPhysicalDevice)vk_physical_device, (VkDevice)vk_device, &probe);
	if (res != XESS_RESULT_SUCCESS || !probe) {
		UtilityFunctions::print("XeSS package: XeSS cannot run on this GPU or driver (result ", (int)res, ").");
		probe = nullptr;
		return false;
	}
	initialized = true;
	return true;
}

void XeSSPlugin::_wait_idle() const {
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

void XeSSPlugin::_release_view(ViewState &p_view) {
	if (p_view.xess) {
		xessDestroyContext(p_view.xess);
		p_view.xess = nullptr;
	}
}

void XeSSPlugin::_shutdown() {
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
	if (probe) {
		xessDestroyContext(probe);
		probe = nullptr;
	}
	initialized = false;
}

Vector2i XeSSPlugin::_get_render_size(const Vector2i &p_target_size, float p_scale) const {
	Vector2i wanted(MAX(1, (int)std::ceil(p_target_size.x * p_scale)), MAX(1, (int)std::ceil(p_target_size.y * p_scale)));
	if (!initialized || !probe) {
		return wanted;
	}
	// XeSS renders at the size of one of its presets. Take the preset whose size is closest to the wanted one.
	xess_2d_t output = { (uint32_t)p_target_size.x, (uint32_t)p_target_size.y };
	Vector2i best = wanted;
	int64_t best_distance = INT64_MAX;
	for (xess_quality_settings_t preset : PRESETS) {
		xess_2d_t input = {};
		if (xessGetInputResolution(probe, &output, preset, &input) != XESS_RESULT_SUCCESS || input.x == 0 || input.y == 0) {
			continue;
		}
		int64_t distance = std::abs((int64_t)input.x - wanted.x) + std::abs((int64_t)input.y - wanted.y);
		if (distance < best_distance) {
			best_distance = distance;
			best = Vector2i((int)input.x, (int)input.y);
		}
	}
	return Vector2i(MIN(best.x, p_target_size.x), MIN(best.y, p_target_size.y));
}

bool XeSSPlugin::_init_view(Context *p_context, ViewState &p_view, bool p_reverse_depth) {
	xess_result_t res = xessVKCreateContext((VkInstance)vk_instance, (VkPhysicalDevice)vk_physical_device, (VkDevice)vk_device, &p_view.xess);
	if (res != XESS_RESULT_SUCCESS || !p_view.xess) {
		p_view.xess = nullptr;
		return false;
	}

	// The engine renders in linear HDR. Motion vectors come at render resolution (the default), depth is needed for them.
	uint32_t flags = XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE;
	if (p_reverse_depth) {
		flags |= XESS_INIT_FLAG_INVERTED_DEPTH;
	}
	xess_vk_init_params_t params = {};
	params.outputResolution = { (uint32_t)p_context->target_size.x, (uint32_t)p_context->target_size.y };
	params.qualitySetting = (xess_quality_settings_t)p_context->quality;
	params.initFlags = flags;
	params.creationNodeMask = 0;
	params.visibleNodeMask = 0;
	params.tempBufferHeap = VK_NULL_HANDLE;
	params.tempTextureHeap = VK_NULL_HANDLE;
	params.pipelineCache = VK_NULL_HANDLE;
	res = xessVKInit(p_view.xess, &params);
	if (res != XESS_RESULT_SUCCESS) {
		_release_view(p_view);
		return false;
	}
	// The engine's velocity is in units of the screen; XeSS wants pixels (the same convention FSR 2 and DLSS use here).
	xessSetVelocityScale(p_view.xess, (float)p_context->render_size.x, (float)p_context->render_size.y);
	p_view.reverse_depth = p_reverse_depth;
	return true;
}

int64_t XeSSPlugin::_create_context(const Dictionary &p_info) {
	ERR_FAIL_COND_V(!initialized, 0);
	Vector2i render_size = p_info.get("render_size", Vector2i());
	Vector2i target_size = p_info.get("target_size", Vector2i());
	int view_count = MAX(1, (int)p_info.get("view_count", 1));
	ERR_FAIL_COND_V(render_size.x <= 0 || render_size.y <= 0 || target_size.x <= 0 || target_size.y <= 0, 0);

	// Pick the preset whose render size is closest to ours.
	xess_2d_t output = { (uint32_t)target_size.x, (uint32_t)target_size.y };
	int64_t best_distance = INT64_MAX;
	xess_quality_settings_t quality = XESS_QUALITY_SETTING_BALANCED;
	for (xess_quality_settings_t preset : PRESETS) {
		xess_2d_t input = {};
		if (xessGetInputResolution(probe, &output, preset, &input) != XESS_RESULT_SUCCESS || input.x == 0) {
			continue;
		}
		int64_t distance = std::abs((int64_t)input.x - render_size.x) + std::abs((int64_t)input.y - render_size.y);
		if (distance < best_distance) {
			best_distance = distance;
			quality = preset;
		}
	}

	Context *context = memnew(Context);
	context->render_size = render_size;
	context->target_size = target_size;
	context->quality = (int)quality;
	context->views.resize(view_count);
	// XeSS builds its pipelines in xessVKInit, which blocks. Doing it here keeps the first frame free of it.
	for (ViewState &view : context->views) {
		if (!_init_view(context, view, true)) {
			for (ViewState &created : context->views) {
				_release_view(created);
			}
			memdelete(context);
			ERR_FAIL_V_MSG(0, "XeSS package: XeSS could not be initialized for this size.");
		}
	}
	contexts.push_back(context);
	return (int64_t)(uintptr_t)context;
}

void XeSSPlugin::_destroy_context(int64_t p_context) {
	Context *context = (Context *)(uintptr_t)p_context;
	ERR_FAIL_NULL(context);
	auto it = std::find(contexts.begin(), contexts.end(), context);
	ERR_FAIL_COND(it == contexts.end());
	// The GPU may still be working on the last frame that used these contexts.
	_wait_idle();
	for (ViewState &view : context->views) {
		_release_view(view);
	}
	contexts.erase(it);
	memdelete(context);
}

bool XeSSPlugin::_needs_decoded_motion_vectors() const {
	return true;
}

bool XeSSPlugin::_is_ready(int64_t p_context) const {
	const Context *context = (const Context *)(uintptr_t)p_context;
	return context && !context->failed;
}

void XeSSPlugin::_evaluate(int64_t p_context, const Dictionary &p_params) {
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

	// The depth convention is an initialization flag; the engine never changes it, but be safe.
	bool reverse_depth = p_params.get("reverse_depth", true);
	if (view.reverse_depth != reverse_depth) {
		_wait_idle();
		_release_view(view);
		if (!_init_view(context, view, reverse_depth)) {
			context->failed = true;
			ERR_FAIL_MSG("XeSS package: XeSS could not be re-initialized.");
		}
	}

	xess_vk_execute_params_t exec = {};
	ERR_FAIL_COND_MSG(!make_view_info(p_params.get("color", Variant()), exec.colorTexture) ||
					!make_view_info(p_params.get("depth", Variant()), exec.depthTexture) ||
					!make_view_info(p_params.get("velocity", Variant()), exec.velocityTexture) ||
					!make_view_info(p_params.get("output", Variant()), exec.outputTexture),
			"XeSS package: a texture the engine passed has no image view.");

	Vector2i render_size = p_params.get("render_size", context->render_size);
	Vector2 jitter = p_params.get("jitter", Vector2());
	exec.jitterOffsetX = jitter.x;
	exec.jitterOffsetY = jitter.y;
	exec.exposureScale = 1.0f;
	exec.resetHistory = bool(p_params.get("reset_accumulation", false)) ? 1 : 0;
	exec.inputWidth = (uint32_t)render_size.x;
	exec.inputHeight = (uint32_t)render_size.y;

	xess_result_t res = xessVKExecute(view.xess, cmd, &exec);
	if (res != XESS_RESULT_SUCCESS) {
		context->failed = true;
		ERR_FAIL_MSG("XeSS package: XeSS failed to run (result " + String::num_int64((int64_t)res) + ").");
	}
}
