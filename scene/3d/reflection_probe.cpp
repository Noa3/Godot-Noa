/**************************************************************************/
/*  reflection_probe.cpp                                                  */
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

#include "reflection_probe.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/light_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "servers/rendering/rendering_server.h"

void ReflectionProbe::set_intensity(float p_intensity) {
	intensity = p_intensity;
	RS::get_singleton()->reflection_probe_set_intensity(get_base(), p_intensity);
}

float ReflectionProbe::get_intensity() const {
	return intensity;
}

void ReflectionProbe::set_blend_distance(float p_blend_distance) {
	blend_distance = p_blend_distance;
	RS::get_singleton()->reflection_probe_set_blend_distance(get_base(), p_blend_distance);
	update_gizmos();
}

float ReflectionProbe::get_blend_distance() const {
	return blend_distance;
}

void ReflectionProbe::set_ambient_mode(AmbientMode p_mode) {
	ambient_mode = p_mode;
	RS::get_singleton()->reflection_probe_set_ambient_mode(get_base(), RSE::ReflectionProbeAmbientMode(p_mode));
	notify_property_list_changed();
}

ReflectionProbe::AmbientMode ReflectionProbe::get_ambient_mode() const {
	return ambient_mode;
}

void ReflectionProbe::set_ambient_color(Color p_ambient) {
	ambient_color = p_ambient;
	RS::get_singleton()->reflection_probe_set_ambient_color(get_base(), p_ambient);
}

void ReflectionProbe::set_ambient_color_energy(float p_energy) {
	ambient_color_energy = p_energy;
	RS::get_singleton()->reflection_probe_set_ambient_energy(get_base(), p_energy);
}

float ReflectionProbe::get_ambient_color_energy() const {
	return ambient_color_energy;
}

Color ReflectionProbe::get_ambient_color() const {
	return ambient_color;
}

void ReflectionProbe::set_max_distance(float p_distance) {
	max_distance = CLAMP(p_distance, 0.0, 262'144.0);
	// Reflection rendering breaks if distance exceeds 262,144 units (due to floating-point precision with the near plane being 0.01).
	RS::get_singleton()->reflection_probe_set_max_distance(get_base(), max_distance);
}

float ReflectionProbe::get_max_distance() const {
	return max_distance;
}

void ReflectionProbe::set_mesh_lod_threshold(float p_pixels) {
	mesh_lod_threshold = p_pixels;
	RS::get_singleton()->reflection_probe_set_mesh_lod_threshold(get_base(), p_pixels);
}

float ReflectionProbe::get_mesh_lod_threshold() const {
	return mesh_lod_threshold;
}

void ReflectionProbe::set_size(const Vector3 &p_size) {
	size = p_size;

	for (int i = 0; i < 3; i++) {
		float half_size = size[i] / 2;
		if (half_size < 0.01) {
			half_size = 0.01;
		}

		if (half_size - 0.01 < Math::abs(origin_offset[i])) {
			origin_offset[i] = SIGN(origin_offset[i]) * (half_size - 0.01);
		}
	}

	RS::get_singleton()->reflection_probe_set_size(get_base(), size);
	RS::get_singleton()->reflection_probe_set_origin_offset(get_base(), origin_offset);

	update_gizmos();
}

Vector3 ReflectionProbe::get_size() const {
	return size;
}

void ReflectionProbe::set_origin_offset(const Vector3 &p_offset) {
	origin_offset = p_offset;

	for (int i = 0; i < 3; i++) {
		float half_size = size[i] / 2;
		if (half_size - 0.01 < Math::abs(origin_offset[i])) {
			origin_offset[i] = SIGN(origin_offset[i]) * (half_size - 0.01);
		}
	}
	RS::get_singleton()->reflection_probe_set_size(get_base(), size);
	RS::get_singleton()->reflection_probe_set_origin_offset(get_base(), origin_offset);

	update_gizmos();
}

Vector3 ReflectionProbe::get_origin_offset() const {
	return origin_offset;
}

void ReflectionProbe::set_enable_box_projection(bool p_enable) {
	box_projection = p_enable;
	RS::get_singleton()->reflection_probe_set_enable_box_projection(get_base(), p_enable);
}

bool ReflectionProbe::is_box_projection_enabled() const {
	return box_projection;
}

void ReflectionProbe::set_as_interior(bool p_enable) {
	interior = p_enable;
	RS::get_singleton()->reflection_probe_set_as_interior(get_base(), interior);
}

bool ReflectionProbe::is_set_as_interior() const {
	return interior;
}

void ReflectionProbe::set_enable_shadows(bool p_enable) {
	enable_shadows = p_enable;
	RS::get_singleton()->reflection_probe_set_enable_shadows(get_base(), p_enable);
}

bool ReflectionProbe::are_shadows_enabled() const {
	return enable_shadows;
}

void ReflectionProbe::set_cull_mask(uint32_t p_layers) {
	cull_mask = p_layers;
	RS::get_singleton()->reflection_probe_set_cull_mask(get_base(), p_layers);
}

uint32_t ReflectionProbe::get_cull_mask() const {
	return cull_mask;
}

void ReflectionProbe::set_reflection_mask(uint32_t p_layers) {
	reflection_mask = p_layers;
	RS::get_singleton()->reflection_probe_set_reflection_mask(get_base(), p_layers);
}

uint32_t ReflectionProbe::get_reflection_mask() const {
	return reflection_mask;
}

void ReflectionProbe::set_update_mode(UpdateMode p_mode) {
	update_mode = p_mode;
	RS::get_singleton()->reflection_probe_set_update_mode(get_base(), RSE::ReflectionProbeUpdateMode(p_mode));
	update_configuration_warnings();
}

ReflectionProbe::UpdateMode ReflectionProbe::get_update_mode() const {
	return update_mode;
}

void ReflectionProbe::set_baked_data(const Ref<ReflectionProbeData> &p_data) {
	if (baked_data.is_valid()) {
		baked_data->disconnect_changed(callable_mp(this, &ReflectionProbe::_baked_data_changed));
	}
	baked_data = p_data;
	if (baked_data.is_valid()) {
		baked_data->connect_changed(callable_mp(this, &ReflectionProbe::_baked_data_changed));
	}
	_baked_data_changed();
	update_configuration_warnings();
}

void ReflectionProbe::_baked_data_changed() {
	if (baked_data.is_valid() && !baked_data->is_empty()) {
		RS::get_singleton()->reflection_probe_set_baked_data(get_base(), baked_data->get_variants());
	} else {
		RS::get_singleton()->reflection_probe_set_baked_data(get_base(), Array());
	}
}

Ref<ReflectionProbeData> ReflectionProbe::get_baked_data() const {
	return baked_data;
}

Error ReflectionProbe::bake(ReflectionProbeData::Compression p_compression) {
	ERR_FAIL_COND_V_MSG(!is_inside_tree(), ERR_UNCONFIGURED, "A ReflectionProbe must be in the scene tree to be baked.");
	ERR_FAIL_COND_V_MSG(update_mode == UPDATE_ALWAYS, ERR_INVALID_PARAMETER, "A ReflectionProbe in Always mode cannot be baked. Use the Baked (or Once) update mode.");
	ERR_FAIL_COND_V_MSG(baking, ERR_BUSY, "The ReflectionProbe is already being baked.");
	baking = true;
	bake_frames = 0;
	bake_compression = p_compression;
	// Phones use another reflection atlas size than desktop ("reflection_size.mobile"), and baked data fits only the size it was made with,
	// so the probe is baked for both. A size of 0 is the atlas as it is now (the desktop size in the editor).
	bake_sizes.clear();
	bake_sizes.push_back(0);
	const String size_setting = "rendering/reflections/reflection_atlas/reflection_size";
	const int desktop_size = ProjectSettings::get_singleton()->get_setting(size_setting);
	const int mobile_size = ProjectSettings::get_singleton()->get_setting_with_override_and_custom_features(size_setting, Vector<String>({ "mobile" }));
	if (mobile_size != desktop_size && mobile_size > 0) {
		bake_sizes.push_back(mobile_size);
	}
	bake_index = 0;
	bake_data.instantiate();
	RS::get_singleton()->instance_reflection_probe_request_capture(get_instance(), bake_sizes[0]);
	set_process_internal(true);
	return OK;
}

bool ReflectionProbe::is_baking() const {
	return baking;
}

void ReflectionProbe::_collect_scene_hash(Node *p_node, const AABB &p_probe_box, uint32_t &r_hash) const {
	if (VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(p_node)) {
		if (vi != this && (vi->get_layer_mask() & cull_mask) != 0 && vi->is_visible_in_tree()) {
			Light3D *light = Object::cast_to<Light3D>(vi);
			const AABB world_box = vi->get_global_transform().xform(vi->get_aabb());
			if (light || Object::cast_to<GeometryInstance3D>(vi)) {
				// Lights count wherever they are (a directional light has no box); geometry only when it touches the probe box.
				if (light || world_box.intersects(p_probe_box)) {
					r_hash = hash_murmur3_one_real(vi->get_global_transform().origin.x, r_hash);
					r_hash = hash_murmur3_one_real(vi->get_global_transform().origin.y, r_hash);
					r_hash = hash_murmur3_one_real(vi->get_global_transform().origin.z, r_hash);
					r_hash = hash_murmur3_one_real(vi->get_global_transform().basis.get_scale().x, r_hash);
					r_hash = hash_murmur3_one_real(vi->get_global_transform().basis.get_scale().y, r_hash);
					r_hash = hash_murmur3_one_real(vi->get_global_transform().basis.get_scale().z, r_hash);
					r_hash = hash_murmur3_one_32(vi->get_layer_mask(), r_hash);
					if (light) {
						r_hash = hash_murmur3_one_real(light->get_param(Light3D::PARAM_ENERGY), r_hash);
						r_hash = hash_murmur3_one_real(light->get_color().r, r_hash);
						r_hash = hash_murmur3_one_real(light->get_color().g, r_hash);
						r_hash = hash_murmur3_one_real(light->get_color().b, r_hash);
						r_hash = hash_murmur3_one_32(light->has_shadow() ? 1 : 0, r_hash);
					} else {
						r_hash = hash_murmur3_one_real(world_box.size.x, r_hash);
						r_hash = hash_murmur3_one_real(world_box.size.y, r_hash);
						r_hash = hash_murmur3_one_real(world_box.size.z, r_hash);
						r_hash = hash_murmur3_one_32(String(p_node->get_name()).hash(), r_hash);
					}
				}
			}
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_scene_hash(p_node->get_child(i), p_probe_box, r_hash);
	}
}

int64_t ReflectionProbe::get_bake_settings_hash() const {
	uint32_t h = hash_murmur3_one_32(0x5eed);
	const Transform3D xform = is_inside_tree() ? get_global_transform() : get_transform();
	h = hash_murmur3_one_real(xform.origin.x, h);
	h = hash_murmur3_one_real(xform.origin.y, h);
	h = hash_murmur3_one_real(xform.origin.z, h);
	const Vector3 euler = xform.basis.get_euler();
	h = hash_murmur3_one_real(euler.x, h);
	h = hash_murmur3_one_real(euler.y, h);
	h = hash_murmur3_one_real(euler.z, h);
	h = hash_murmur3_one_real(size.x, h);
	h = hash_murmur3_one_real(size.y, h);
	h = hash_murmur3_one_real(size.z, h);
	h = hash_murmur3_one_real(origin_offset.x, h);
	h = hash_murmur3_one_real(origin_offset.y, h);
	h = hash_murmur3_one_real(origin_offset.z, h);
	h = hash_murmur3_one_real(max_distance, h);
	h = hash_murmur3_one_real(mesh_lod_threshold, h);
	h = hash_murmur3_one_32(cull_mask, h);
	h = hash_murmur3_one_32(interior ? 1 : 0, h);
	h = hash_murmur3_one_32(enable_shadows ? 1 : 0, h);
	return int64_t(h | 1u); // Never 0, which means that the data has no hash.
}

int64_t ReflectionProbe::get_bake_scene_hash() const {
	uint32_t h = hash_murmur3_one_32(0x5ce4e);
	if (is_inside_tree()) {
		Node *root = get_tree()->get_edited_scene_root();
		if (!root) {
			root = get_tree()->get_root();
		}
		const AABB box = get_global_transform().xform(get_aabb());
		_collect_scene_hash(root, box, h);
	}
	return int64_t(h | 1u); // Never 0, which means that the data has no hash.
}

bool ReflectionProbe::is_baked_data_outdated() const {
	if (baked_data.is_null() || baked_data->is_empty()) {
		return false;
	}
	if (baked_data->get_settings_hash() != 0 && baked_data->get_settings_hash() != get_bake_settings_hash()) {
		return true;
	}
	return baked_data->get_scene_hash() != 0 && is_inside_tree() && baked_data->get_scene_hash() != get_bake_scene_hash();
}

void ReflectionProbe::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!baking) {
				set_process_internal(false);
				return;
			}
			bake_frames++;
			Dictionary capture = RS::get_singleton()->instance_reflection_probe_get_capture(get_instance());
			if (capture.is_empty()) {
				if (bake_frames > 1200) {
					baking = false;
					set_process_internal(false);
					ERR_PRINT("Baking the ReflectionProbe timed out. It needs a renderer with a reflection atlas (Forward+ or Mobile) and a probe that is enabled.");
					emit_signal(SNAME("bake_finished"), Ref<ReflectionProbeData>());
				}
				return;
			}
			if (bake_data->add_capture(capture, bake_compression) != OK) {
				baking = false;
				set_process_internal(false);
				emit_signal(SNAME("bake_finished"), Ref<ReflectionProbeData>());
				return;
			}
			bake_index++;
			if (bake_index < bake_sizes.size()) {
				bake_frames = 0;
				RS::get_singleton()->instance_reflection_probe_request_capture(get_instance(), bake_sizes[bake_index]);
				return;
			}
			baking = false;
			set_process_internal(false);
			Ref<ReflectionProbeData> data = bake_data;
			bake_data.unref();
			data->set_settings_hash(get_bake_settings_hash());
			data->set_scene_hash(get_bake_scene_hash());
			set_baked_data(data);
			emit_signal(SNAME("bake_finished"), data);
		} break;
	}
}

PackedStringArray ReflectionProbe::get_configuration_warnings() const {
	PackedStringArray warnings = VisualInstance3D::get_configuration_warnings();
	if (update_mode == UPDATE_BAKED && (baked_data.is_null() || baked_data->is_empty())) {
		warnings.push_back(RTR("The update mode is Baked, but the probe has no baked data. It captures itself when the scene loads, like Once. Use Bake Reflection Probe in the 3D toolbar."));
	}
	if (is_baked_data_outdated()) {
		warnings.push_back(RTR("The baked data is out of date: the probe changed since it was baked. Bake it again."));
	}
	return warnings;
}

AABB ReflectionProbe::get_aabb() const {
	AABB aabb;
	aabb.position = -size / 2;
	aabb.size = size;
	return aabb;
}

void ReflectionProbe::_validate_property(PropertyInfo &p_property) const {
	if (!Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	if (p_property.name == "ambient_color" || p_property.name == "ambient_color_energy") {
		if (ambient_mode != AMBIENT_COLOR) {
			p_property.usage = PROPERTY_USAGE_NO_EDITOR;
		}
	}
}

void ReflectionProbe::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_intensity", "intensity"), &ReflectionProbe::set_intensity);
	ClassDB::bind_method(D_METHOD("get_intensity"), &ReflectionProbe::get_intensity);

	ClassDB::bind_method(D_METHOD("set_blend_distance", "blend_distance"), &ReflectionProbe::set_blend_distance);
	ClassDB::bind_method(D_METHOD("get_blend_distance"), &ReflectionProbe::get_blend_distance);

	ClassDB::bind_method(D_METHOD("set_ambient_mode", "ambient"), &ReflectionProbe::set_ambient_mode);
	ClassDB::bind_method(D_METHOD("get_ambient_mode"), &ReflectionProbe::get_ambient_mode);

	ClassDB::bind_method(D_METHOD("set_ambient_color", "ambient"), &ReflectionProbe::set_ambient_color);
	ClassDB::bind_method(D_METHOD("get_ambient_color"), &ReflectionProbe::get_ambient_color);

	ClassDB::bind_method(D_METHOD("set_ambient_color_energy", "ambient_energy"), &ReflectionProbe::set_ambient_color_energy);
	ClassDB::bind_method(D_METHOD("get_ambient_color_energy"), &ReflectionProbe::get_ambient_color_energy);

	ClassDB::bind_method(D_METHOD("set_max_distance", "max_distance"), &ReflectionProbe::set_max_distance);
	ClassDB::bind_method(D_METHOD("get_max_distance"), &ReflectionProbe::get_max_distance);

	ClassDB::bind_method(D_METHOD("set_mesh_lod_threshold", "ratio"), &ReflectionProbe::set_mesh_lod_threshold);
	ClassDB::bind_method(D_METHOD("get_mesh_lod_threshold"), &ReflectionProbe::get_mesh_lod_threshold);

	ClassDB::bind_method(D_METHOD("set_size", "size"), &ReflectionProbe::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &ReflectionProbe::get_size);

	ClassDB::bind_method(D_METHOD("set_origin_offset", "origin_offset"), &ReflectionProbe::set_origin_offset);
	ClassDB::bind_method(D_METHOD("get_origin_offset"), &ReflectionProbe::get_origin_offset);

	ClassDB::bind_method(D_METHOD("set_as_interior", "enable"), &ReflectionProbe::set_as_interior);
	ClassDB::bind_method(D_METHOD("is_set_as_interior"), &ReflectionProbe::is_set_as_interior);

	ClassDB::bind_method(D_METHOD("set_enable_box_projection", "enable"), &ReflectionProbe::set_enable_box_projection);
	ClassDB::bind_method(D_METHOD("is_box_projection_enabled"), &ReflectionProbe::is_box_projection_enabled);

	ClassDB::bind_method(D_METHOD("set_enable_shadows", "enable"), &ReflectionProbe::set_enable_shadows);
	ClassDB::bind_method(D_METHOD("are_shadows_enabled"), &ReflectionProbe::are_shadows_enabled);

	ClassDB::bind_method(D_METHOD("set_cull_mask", "layers"), &ReflectionProbe::set_cull_mask);
	ClassDB::bind_method(D_METHOD("get_cull_mask"), &ReflectionProbe::get_cull_mask);

	ClassDB::bind_method(D_METHOD("set_reflection_mask", "layers"), &ReflectionProbe::set_reflection_mask);
	ClassDB::bind_method(D_METHOD("get_reflection_mask"), &ReflectionProbe::get_reflection_mask);

	ClassDB::bind_method(D_METHOD("set_update_mode", "mode"), &ReflectionProbe::set_update_mode);
	ClassDB::bind_method(D_METHOD("get_update_mode"), &ReflectionProbe::get_update_mode);

	ClassDB::bind_method(D_METHOD("set_baked_data", "data"), &ReflectionProbe::set_baked_data);
	ClassDB::bind_method(D_METHOD("get_baked_data"), &ReflectionProbe::get_baked_data);
	ClassDB::bind_method(D_METHOD("bake", "compression"), &ReflectionProbe::bake, DEFVAL(ReflectionProbeData::COMPRESSION_BPTC));
	ClassDB::bind_method(D_METHOD("is_baking"), &ReflectionProbe::is_baking);
	ClassDB::bind_method(D_METHOD("get_bake_settings_hash"), &ReflectionProbe::get_bake_settings_hash);
	ClassDB::bind_method(D_METHOD("get_bake_scene_hash"), &ReflectionProbe::get_bake_scene_hash);
	ClassDB::bind_method(D_METHOD("is_baked_data_outdated"), &ReflectionProbe::is_baked_data_outdated);

	ADD_SIGNAL(MethodInfo("bake_finished", PropertyInfo(Variant::OBJECT, "data", PROPERTY_HINT_RESOURCE_TYPE, "ReflectionProbeData")));

	ADD_PROPERTY(PropertyInfo(Variant::INT, "update_mode", PROPERTY_HINT_ENUM, "Once (Fast),Always (Slow),Baked (File)"), "set_update_mode", "get_update_mode");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "baked_data", PROPERTY_HINT_RESOURCE_TYPE, "ReflectionProbeData"), "set_baked_data", "get_baked_data");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "intensity", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_intensity", "get_intensity");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "blend_distance", PROPERTY_HINT_RANGE, "0,8,0.01,or_greater,suffix:m"), "set_blend_distance", "get_blend_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_distance", PROPERTY_HINT_RANGE, "0,16384,0.1,or_greater,exp,suffix:m"), "set_max_distance", "get_max_distance");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "size", PROPERTY_HINT_NONE, "suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "origin_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_origin_offset", "get_origin_offset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "box_projection"), "set_enable_box_projection", "is_box_projection_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "interior"), "set_as_interior", "is_set_as_interior");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enable_shadows"), "set_enable_shadows", "are_shadows_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cull_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_cull_mask", "get_cull_mask");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "reflection_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_reflection_mask", "get_reflection_mask");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mesh_lod_threshold", PROPERTY_HINT_RANGE, "0,1024,0.1"), "set_mesh_lod_threshold", "get_mesh_lod_threshold");

	ADD_GROUP("Ambient", "ambient_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "ambient_mode", PROPERTY_HINT_ENUM, "Disabled,Environment,Constant Color"), "set_ambient_mode", "get_ambient_mode");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ambient_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_ambient_color", "get_ambient_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ambient_color_energy", PROPERTY_HINT_RANGE, "0,16,0.01"), "set_ambient_color_energy", "get_ambient_color_energy");

	BIND_ENUM_CONSTANT(UPDATE_ONCE);
	BIND_ENUM_CONSTANT(UPDATE_ALWAYS);
	BIND_ENUM_CONSTANT(UPDATE_BAKED);

	BIND_ENUM_CONSTANT(AMBIENT_DISABLED);
	BIND_ENUM_CONSTANT(AMBIENT_ENVIRONMENT);
	BIND_ENUM_CONSTANT(AMBIENT_COLOR);
}

#ifndef DISABLE_DEPRECATED
bool ReflectionProbe::_set(const StringName &p_name, const Variant &p_value) {
	if (p_name == "extents") { // Compatibility with Godot 3.x.
		set_size((Vector3)p_value * 2);
		return true;
	}
	return false;
}

bool ReflectionProbe::_get(const StringName &p_name, Variant &r_property) const {
	if (p_name == "extents") { // Compatibility with Godot 3.x.
		r_property = size / 2;
		return true;
	}
	return false;
}
#endif // DISABLE_DEPRECATED

ReflectionProbe::ReflectionProbe() {
	RID probe = RenderingServer::get_singleton()->reflection_probe_create();
	set_base(probe);
	set_disable_scale(true);
}

ReflectionProbe::~ReflectionProbe() {
	ERR_FAIL_NULL(RenderingServer::get_singleton());
	RS::get_singleton()->free_rid(get_base());
}
