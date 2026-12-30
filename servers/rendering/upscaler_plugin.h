/**************************************************************************/
/*  upscaler_plugin.h                                                     */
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

#pragma once

#include "core/object/gdvirtual.gen.h"
#include "core/object/object.h"
#include "core/object/ref_counted.h"
#include "core/os/mutex.h"
#include "core/string/ustring.h"
#include "core/templates/local_vector.h"
#include "core/variant/dictionary.h"

// Temporal upscalers that come from a downloadable package (for example the
// NVIDIA DLSS package or the AMD FSR 4 package) plug into the renderer through
// this interface. The package is a GDExtension: it derives from UpscalerPlugin,
// registers an instance with UpscalerRegistry while the extension initializes at
// the SERVERS level (before the Vulkan instance and device are created), and the
// renderer then calls it like any built-in upscaler.
//
// The engine itself ships no vendor code. Without a package, the registry is
// empty and the "Plugin" scaling mode falls back to FSR 2.

class UpscalerPlugin : public RefCounted {
	GDCLASS(UpscalerPlugin, RefCounted);

public:
	enum Feature {
		FEATURE_UPSCALING = 1 << 0,
		FEATURE_RAY_RECONSTRUCTION = 1 << 1,
		FEATURE_FRAME_GENERATION = 1 << 2,
	};

protected:
	static void _bind_methods();

	// Identification. The name is the stable id that project settings and scripts use.
	GDVIRTUAL0RC_REQUIRED(String, _get_name)
	GDVIRTUAL0RC(String, _get_display_name)
	GDVIRTUAL0RC(int, _get_features)
	// License terms the developer has to follow before shipping a game with this package.
	GDVIRTUAL0RC(String, _get_license_notice)
	GDVIRTUAL0RC(String, _get_license_url)

	// Called before the Vulkan instance or device exist. Return the extensions the vendor library needs.
	GDVIRTUAL0RC(PackedStringArray, _get_vulkan_instance_extensions)
	GDVIRTUAL2RC(PackedStringArray, _get_vulkan_device_extensions, int64_t, int64_t) // VkInstance, VkPhysicalDevice.
	// Names of Vulkan device features the vendor library needs (see UpscalerRegistry::collect_vulkan_device_features).
	GDVIRTUAL0RC(PackedStringArray, _get_vulkan_device_features)

	// Called once on the render thread after the device exists. `device_info` has the keys
	// "api", "instance", "physical_device", "device", "queue", "queue_family_index", "device_name"
	// and "vendor". Return false when this GPU or driver cannot run the plugin.
	GDVIRTUAL1R(bool, _initialize, Dictionary)
	GDVIRTUAL0(_shutdown)

	// Resolution handling. The returned size is the internal render size to use for the requested
	// output size and scale (0.5 = half the pixels per axis). Default: unchanged.
	GDVIRTUAL2RC(Vector2i, _get_render_size, Vector2i, float)

	// Per viewport state. `info` has "render_size", "target_size", "view_count" and "features".
	GDVIRTUAL1R(int64_t, _create_context, Dictionary)
	GDVIRTUAL1(_destroy_context, int64_t)

	// True when the plugin wants the engine's motion vector decode pass (replaces the
	// "invalid" marker of the engine's velocity buffer by zero motion). Default: true.
	GDVIRTUAL0RC(bool, _needs_decoded_motion_vectors)

	// Runs inside the render graph with the native command buffer. See the class reference
	// for the keys of `params`. May be called with different `params` every frame.
	GDVIRTUAL2(_evaluate, int64_t, Dictionary)

	// True once the first valid frame was produced (the engine shows the unscaled frame before).
	GDVIRTUAL1RC(bool, _is_ready, int64_t)

public:
	String get_name() const;
	String get_display_name() const;
	BitField<Feature> get_features() const;
	String get_license_notice() const;
	String get_license_url() const;
	PackedStringArray get_vulkan_instance_extensions() const;
	PackedStringArray get_vulkan_device_extensions(uint64_t p_instance, uint64_t p_physical_device) const;
	PackedStringArray get_vulkan_device_features() const;
	bool initialize(const Dictionary &p_device_info);
	void shutdown();
	Size2i get_render_size(const Size2i &p_target_size, float p_scale) const;
	int64_t create_context(const Dictionary &p_info);
	void destroy_context(int64_t p_context);
	bool needs_decoded_motion_vectors() const;
	void evaluate(int64_t p_context, const Dictionary &p_params);
	bool is_ready(int64_t p_context) const;
};

VARIANT_BITFIELD_CAST(UpscalerPlugin::Feature);

class UpscalerRegistry : public Object {
	GDCLASS(UpscalerRegistry, Object);

	static UpscalerRegistry *singleton;

	struct Entry {
		Ref<UpscalerPlugin> plugin;
		bool initialized = false; // initialize() was called.
		bool available = false; // initialize() returned true.
	};

	mutable Mutex mutex;
	LocalVector<Entry> entries;
	String active_name;
	bool device_info_set = false;
	uint32_t generation = 0; // Bumped whenever the set of usable plugins or the active plugin changes.
	Dictionary device_info;
	PackedStringArray enabled_vulkan_features;
	PackedStringArray enabled_vulkan_instance_extensions;
	PackedStringArray enabled_vulkan_device_extensions;

	int _find(const String &p_name) const;
	String _resolve_active_name_locked() const;

protected:
	static void _bind_methods();

public:
	static UpscalerRegistry *get_singleton() { return singleton; }

	// Scripting / GDExtension API.
	Error register_plugin(const Ref<UpscalerPlugin> &p_plugin);
	void unregister_plugin(const Ref<UpscalerPlugin> &p_plugin);
	PackedStringArray get_plugin_names() const;
	PackedStringArray get_available_plugin_names() const;
	Ref<UpscalerPlugin> get_plugin(const String &p_name) const;
	bool is_plugin_available(const String &p_name) const;
	void set_active_plugin(const String &p_name);
	String get_active_plugin_name() const;

	// Engine side.
	// Vulkan extensions requested by all registered plugins. Called by the Vulkan drivers.
	PackedStringArray collect_vulkan_instance_extensions() const;
	PackedStringArray collect_vulkan_device_extensions(uint64_t p_instance, uint64_t p_physical_device) const;
	// Vulkan device features requested by all registered plugins, by name. The Vulkan driver knows how to enable these:
	// "mutable_descriptor_type" (VK_EXT_mutable_descriptor_type) and "shader_integer_dot_product" (VK_KHR_shader_integer_dot_product).
	PackedStringArray collect_vulkan_device_features() const;
	// The Vulkan driver reports which of the requested features it enabled; plugins see them as "enabled_features" in the device info.
	void set_enabled_vulkan_features(const PackedStringArray &p_features);
	// The Vulkan extensions the engine enabled, so a package can check that everything its vendor library asked for is there.
	void set_enabled_vulkan_extensions(const PackedStringArray &p_instance_extensions, const PackedStringArray &p_device_extensions);
	// Called by the renderer when the device exists (render thread). Initializes plugins, also those registered later.
	void initialize_for_device(const Dictionary &p_device_info);
	// The plugin the scaling mode "Plugin" uses right now, or null when none is usable.
	Ref<UpscalerPlugin> get_active_plugin() const;
	bool has_any_plugin() const;
	// Changes whenever the set of usable plugins or the active plugin changes.
	uint32_t get_generation() const;
	void shutdown_plugins();

	UpscalerRegistry();
	~UpscalerRegistry();
};
