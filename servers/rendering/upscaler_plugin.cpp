/**************************************************************************/
/*  upscaler_plugin.cpp                                                   */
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

#include "upscaler_plugin.h"

#include "core/config/project_settings.h"
#include "core/object/class_db.h" // IWYU pragma: keep. `GDVIRTUAL_BIND` macro.

/* UpscalerPlugin */

void UpscalerPlugin::_bind_methods() {
	GDVIRTUAL_BIND(_get_name);
	GDVIRTUAL_BIND(_get_display_name);
	GDVIRTUAL_BIND(_get_features);
	GDVIRTUAL_BIND(_get_license_notice);
	GDVIRTUAL_BIND(_get_license_url);
	GDVIRTUAL_BIND(_get_vulkan_instance_extensions);
	GDVIRTUAL_BIND(_get_vulkan_device_extensions, "instance", "physical_device");
	GDVIRTUAL_BIND(_get_vulkan_device_features);
	GDVIRTUAL_BIND(_initialize, "device_info");
	GDVIRTUAL_BIND(_shutdown);
	GDVIRTUAL_BIND(_get_render_size, "target_size", "scale");
	GDVIRTUAL_BIND(_create_context, "info");
	GDVIRTUAL_BIND(_destroy_context, "context");
	GDVIRTUAL_BIND(_needs_decoded_motion_vectors);
	GDVIRTUAL_BIND(_evaluate, "context", "params");
	GDVIRTUAL_BIND(_is_ready, "context");

	BIND_BITFIELD_FLAG(FEATURE_UPSCALING);
	BIND_BITFIELD_FLAG(FEATURE_RAY_RECONSTRUCTION);
	BIND_BITFIELD_FLAG(FEATURE_FRAME_GENERATION);
}

String UpscalerPlugin::get_name() const {
	String ret;
	GDVIRTUAL_CALL(_get_name, ret);
	return ret;
}

String UpscalerPlugin::get_display_name() const {
	String ret;
	if (GDVIRTUAL_CALL(_get_display_name, ret) && !ret.is_empty()) {
		return ret;
	}
	return get_name();
}

BitField<UpscalerPlugin::Feature> UpscalerPlugin::get_features() const {
	int ret = FEATURE_UPSCALING;
	GDVIRTUAL_CALL(_get_features, ret);
	return ret;
}

String UpscalerPlugin::get_license_notice() const {
	String ret;
	GDVIRTUAL_CALL(_get_license_notice, ret);
	return ret;
}

String UpscalerPlugin::get_license_url() const {
	String ret;
	GDVIRTUAL_CALL(_get_license_url, ret);
	return ret;
}

PackedStringArray UpscalerPlugin::get_vulkan_instance_extensions() const {
	PackedStringArray ret;
	GDVIRTUAL_CALL(_get_vulkan_instance_extensions, ret);
	return ret;
}

PackedStringArray UpscalerPlugin::get_vulkan_device_extensions(uint64_t p_instance, uint64_t p_physical_device) const {
	PackedStringArray ret;
	GDVIRTUAL_CALL(_get_vulkan_device_extensions, (int64_t)p_instance, (int64_t)p_physical_device, ret);
	return ret;
}

PackedStringArray UpscalerPlugin::get_vulkan_device_features() const {
	PackedStringArray ret;
	GDVIRTUAL_CALL(_get_vulkan_device_features, ret);
	return ret;
}

bool UpscalerPlugin::initialize(const Dictionary &p_device_info) {
	bool ret = false;
	GDVIRTUAL_CALL(_initialize, p_device_info, ret);
	return ret;
}

void UpscalerPlugin::shutdown() {
	GDVIRTUAL_CALL(_shutdown);
}

Size2i UpscalerPlugin::get_render_size(const Size2i &p_target_size, float p_scale) const {
	Vector2i ret;
	if (GDVIRTUAL_CALL(_get_render_size, p_target_size, p_scale, ret) && ret.x > 0 && ret.y > 0) {
		return ret;
	}
	return Size2i(MAX(Math::ceil(p_target_size.x * p_scale), 1.0), MAX(Math::ceil(p_target_size.y * p_scale), 1.0));
}

int64_t UpscalerPlugin::create_context(const Dictionary &p_info) {
	int64_t ret = 0;
	GDVIRTUAL_CALL(_create_context, p_info, ret);
	return ret;
}

void UpscalerPlugin::destroy_context(int64_t p_context) {
	GDVIRTUAL_CALL(_destroy_context, p_context);
}

bool UpscalerPlugin::needs_decoded_motion_vectors() const {
	bool ret = true;
	GDVIRTUAL_CALL(_needs_decoded_motion_vectors, ret);
	return ret;
}

void UpscalerPlugin::evaluate(int64_t p_context, const Dictionary &p_params) {
	GDVIRTUAL_CALL(_evaluate, p_context, p_params);
}

bool UpscalerPlugin::is_ready(int64_t p_context) const {
	bool ret = true;
	GDVIRTUAL_CALL(_is_ready, p_context, ret);
	return ret;
}

/* UpscalerRegistry */

UpscalerRegistry *UpscalerRegistry::singleton = nullptr;

void UpscalerRegistry::_bind_methods() {
	ClassDB::bind_method(D_METHOD("register_plugin", "plugin"), &UpscalerRegistry::register_plugin);
	ClassDB::bind_method(D_METHOD("unregister_plugin", "plugin"), &UpscalerRegistry::unregister_plugin);
	ClassDB::bind_method(D_METHOD("get_plugin_names"), &UpscalerRegistry::get_plugin_names);
	ClassDB::bind_method(D_METHOD("get_available_plugin_names"), &UpscalerRegistry::get_available_plugin_names);
	ClassDB::bind_method(D_METHOD("get_plugin", "name"), &UpscalerRegistry::get_plugin);
	ClassDB::bind_method(D_METHOD("is_plugin_available", "name"), &UpscalerRegistry::is_plugin_available);
	ClassDB::bind_method(D_METHOD("set_active_plugin", "name"), &UpscalerRegistry::set_active_plugin);
	ClassDB::bind_method(D_METHOD("get_active_plugin_name"), &UpscalerRegistry::get_active_plugin_name);
}

int UpscalerRegistry::_find(const String &p_name) const {
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (entries[i].plugin->get_name() == p_name) {
			return i;
		}
	}
	return -1;
}

Error UpscalerRegistry::register_plugin(const Ref<UpscalerPlugin> &p_plugin) {
	ERR_FAIL_COND_V(p_plugin.is_null(), ERR_INVALID_PARAMETER);
	const String plugin_name = p_plugin->get_name();
	ERR_FAIL_COND_V_MSG(plugin_name.is_empty(), ERR_INVALID_PARAMETER, "An upscaler plugin must return a name from _get_name().");

	MutexLock lock(mutex);
	ERR_FAIL_COND_V_MSG(_find(plugin_name) != -1, ERR_ALREADY_EXISTS, vformat("An upscaler plugin named '%s' is already registered.", plugin_name));

	Entry entry;
	entry.plugin = p_plugin;
	if (device_info_set) {
		// Registered after the rendering device was created. This works for plugins that need no
		// extra Vulkan extensions; others must register while the extension initializes at the SERVERS level.
		entry.initialized = true;
		entry.available = p_plugin->initialize(device_info);
		generation++;
	}
	entries.push_back(entry);
	return OK;
}

void UpscalerRegistry::unregister_plugin(const Ref<UpscalerPlugin> &p_plugin) {
	ERR_FAIL_COND(p_plugin.is_null());
	MutexLock lock(mutex);
	for (uint32_t i = 0; i < entries.size(); i++) {
		if (entries[i].plugin == p_plugin) {
			if (entries[i].available) {
				entries[i].plugin->shutdown();
			}
			entries.remove_at(i);
			generation++;
			return;
		}
	}
}

PackedStringArray UpscalerRegistry::get_plugin_names() const {
	MutexLock lock(mutex);
	PackedStringArray ret;
	for (const Entry &entry : entries) {
		ret.push_back(entry.plugin->get_name());
	}
	return ret;
}

PackedStringArray UpscalerRegistry::get_available_plugin_names() const {
	MutexLock lock(mutex);
	PackedStringArray ret;
	for (const Entry &entry : entries) {
		if (entry.available) {
			ret.push_back(entry.plugin->get_name());
		}
	}
	return ret;
}

Ref<UpscalerPlugin> UpscalerRegistry::get_plugin(const String &p_name) const {
	MutexLock lock(mutex);
	int index = _find(p_name);
	return index == -1 ? Ref<UpscalerPlugin>() : entries[index].plugin;
}

bool UpscalerRegistry::is_plugin_available(const String &p_name) const {
	MutexLock lock(mutex);
	int index = _find(p_name);
	return index != -1 && entries[index].available;
}

void UpscalerRegistry::set_active_plugin(const String &p_name) {
	MutexLock lock(mutex);
	if (active_name != p_name) {
		active_name = p_name;
		generation++;
	}
}

String UpscalerRegistry::_resolve_active_name_locked() const {
	if (!active_name.is_empty()) {
		return active_name;
	}
	if (ProjectSettings::get_singleton()) {
		String configured = GLOBAL_GET("rendering/scaling_3d/plugin");
		if (!configured.is_empty()) {
			return configured;
		}
	}
	// Nothing chosen: use the first plugin that runs on this GPU.
	for (const Entry &entry : entries) {
		if (entry.available) {
			return entry.plugin->get_name();
		}
	}
	return String();
}

String UpscalerRegistry::get_active_plugin_name() const {
	MutexLock lock(mutex);
	return _resolve_active_name_locked();
}

Ref<UpscalerPlugin> UpscalerRegistry::get_active_plugin() const {
	MutexLock lock(mutex);
	int index = _find(_resolve_active_name_locked());
	if (index == -1 || !entries[index].available) {
		return Ref<UpscalerPlugin>();
	}
	return entries[index].plugin;
}

bool UpscalerRegistry::has_any_plugin() const {
	MutexLock lock(mutex);
	return !entries.is_empty();
}

PackedStringArray UpscalerRegistry::collect_vulkan_instance_extensions() const {
	PackedStringArray ret;
	MutexLock lock(mutex);
	for (const Entry &entry : entries) {
		for (const String &extension : entry.plugin->get_vulkan_instance_extensions()) {
			if (!ret.has(extension)) {
				ret.push_back(extension);
			}
		}
	}
	return ret;
}

PackedStringArray UpscalerRegistry::collect_vulkan_device_extensions(uint64_t p_instance, uint64_t p_physical_device) const {
	PackedStringArray ret;
	MutexLock lock(mutex);
	for (const Entry &entry : entries) {
		for (const String &extension : entry.plugin->get_vulkan_device_extensions(p_instance, p_physical_device)) {
			if (!ret.has(extension)) {
				ret.push_back(extension);
			}
		}
	}
	return ret;
}

PackedStringArray UpscalerRegistry::collect_vulkan_device_features() const {
	PackedStringArray ret;
	MutexLock lock(mutex);
	for (const Entry &entry : entries) {
		for (const String &feature : entry.plugin->get_vulkan_device_features()) {
			if (!ret.has(feature)) {
				ret.push_back(feature);
			}
		}
	}
	return ret;
}

void UpscalerRegistry::set_enabled_vulkan_features(const PackedStringArray &p_features) {
	MutexLock lock(mutex);
	enabled_vulkan_features = p_features;
}

void UpscalerRegistry::set_enabled_vulkan_extensions(const PackedStringArray &p_instance_extensions, const PackedStringArray &p_device_extensions) {
	MutexLock lock(mutex);
	enabled_vulkan_instance_extensions = p_instance_extensions;
	enabled_vulkan_device_extensions = p_device_extensions;
}

void UpscalerRegistry::initialize_for_device(const Dictionary &p_device_info) {
	MutexLock lock(mutex);
	device_info = p_device_info;
	device_info["enabled_features"] = enabled_vulkan_features;
	device_info["enabled_instance_extensions"] = enabled_vulkan_instance_extensions;
	device_info["enabled_device_extensions"] = enabled_vulkan_device_extensions;
	device_info_set = true;
	for (Entry &entry : entries) {
		if (entry.initialized) {
			continue;
		}
		entry.initialized = true;
		entry.available = entry.plugin->initialize(device_info);
		print_verbose(vformat("Upscaler plugin '%s': %s.", entry.plugin->get_name(), entry.available ? "available" : "not usable on this GPU"));
	}
	generation++;
}

uint32_t UpscalerRegistry::get_generation() const {
	MutexLock lock(mutex);
	return generation;
}

void UpscalerRegistry::shutdown_plugins() {
	MutexLock lock(mutex);
	for (Entry &entry : entries) {
		if (entry.available) {
			entry.plugin->shutdown();
		}
		entry.available = false;
		entry.initialized = false;
	}
	device_info_set = false;
	generation++;
}

UpscalerRegistry::UpscalerRegistry() {
	singleton = this;
}

UpscalerRegistry::~UpscalerRegistry() {
	singleton = nullptr;
}
