/**************************************************************************/
/*  cloud_shadows.cpp                                                     */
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

#include "cloud_shadows.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"

// The sun has to be this high (sine of the elevation) for the shadow to be at full strength. Below, the shadow
// fades out, because a low sun stretches it into long streaks that a decal of this size cannot show.
static const float FADE_START = 0.03f;
static const float FADE_END = 0.17f;

static Basis _sun_basis(const Vector3 &p_to_sun) {
	// The local Y axis points to the sun, X and Z span the plane the shadow texture lives in.
	const Vector3 y = p_to_sun.normalized();
	Vector3 x = Vector3(0, 0, 1).cross(y);
	if (x.length_squared() < 1e-6f) {
		x = Vector3(1, 0, 0);
	}
	x.normalize();
	const Vector3 z = x.cross(y).normalized();
	return Basis(x, y, z);
}

static float _fade_for(const Vector3 &p_to_sun) {
	const float t = CLAMP((p_to_sun.normalized().y - FADE_START) / (FADE_END - FADE_START), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

DirectionalLight3D *CloudShadows3D::_find_light() const {
	if (!light_path.is_empty()) {
		return Object::cast_to<DirectionalLight3D>(get_node_or_null(light_path));
	}
	return Object::cast_to<DirectionalLight3D>(get_parent());
}

Vector3 CloudShadows3D::_center() const {
	Vector3 center = is_inside_tree() ? get_global_position() : get_position();
	if (follow_camera && is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		Camera3D *camera = get_viewport() ? get_viewport()->get_camera_3d() : nullptr;
		if (camera) {
			const Vector3 p = camera->get_global_position();
			// Snapped to the texels, so that the shadow does not swim while the camera moves.
			const float texel = size / float(resolution);
			center.x = Math::round(p.x / texel) * texel;
			center.z = Math::round(p.z / texel) * texel;
		}
	}
	return center;
}

void CloudShadows3D::_mark_dirty() {
	dirty = true;
}

void CloudShadows3D::update_now() {
	_update(true);
}

void CloudShadows3D::_apply_decal() {
	if (!decal) {
		return;
	}
	decal->set_size(Vector3(size, depth, size));
	decal->set_cull_mask(cull_mask);
	// The strength is already in the texture, so the decal should not fade out towards its top and bottom.
	decal->set_upper_fade(0.02f);
	decal->set_lower_fade(0.02f);
	decal->set_visible(enabled && clouds.is_valid() && texture.is_valid());
}

void CloudShadows3D::_update(bool p_force) {
	if (!decal || !is_inside_tree()) {
		return;
	}
	DirectionalLight3D *light = _find_light();
	if (!enabled || clouds.is_null() || !light) {
		decal->set_visible(false);
		return;
	}
	const Vector3 sun = light->get_global_transform().basis.get_column(2).normalized(); // Points to the sun.
	const float fade = _fade_for(sun);
	const Vector3 center = _center();
	const bool moved = center.distance_to(last_center) > size * 0.02f;
	const bool sun_moved = sun.angle_to(last_sun) > Math::deg_to_rad(0.3f);
	const bool clouds_moved = clouds->get_revision() != last_revision;
	if (!p_force && !dirty && !moved && !sun_moved && !clouds_moved && Math::is_equal_approx(fade, last_fade)) {
		return;
	}
	last_center = center;
	last_sun = sun;
	last_revision = clouds->get_revision();
	last_fade = fade;
	dirty = false;

	if (fade <= 0.0f) {
		decal->set_visible(false);
		return;
	}

	const Basis basis = _sun_basis(sun);
	const int n = resolution;
	Vector<uint8_t> pixels;
	pixels.resize(n * n * 4);
	uint8_t *w = pixels.ptrw();
	for (int j = 0; j < n; j++) {
		for (int i = 0; i < n; i++) {
			// Texel (i, j) lies at (x, z) in the plane of the decal, in meters.
			const float x = ((float(i) + 0.5f) / n - 0.5f) * size;
			const float z = ((float(j) + 0.5f) / n - 0.5f) * size;
			const Vector3 origin = center + basis.get_column(0) * x + basis.get_column(2) * z;
			const float light_through = clouds->get_light_transmittance(origin, sun, 8);
			const float shadow = (1.0f - light_through) * strength * fade;
			const int k = (j * n + i) * 4;
			w[k] = 0;
			w[k + 1] = 0;
			w[k + 2] = 0;
			w[k + 3] = uint8_t(CLAMP(shadow, 0.0f, 1.0f) * 255.0f + 0.5f);
		}
	}
	Ref<Image> image = Image::create_from_data(n, n, false, Image::FORMAT_RGBA8, pixels);
	if (texture.is_null() || texture->get_width() != n) {
		texture = ImageTexture::create_from_image(image);
		decal->set_texture(Decal::TEXTURE_ALBEDO, texture);
	} else {
		texture->update(image);
	}
	decal->set_albedo_mix(1.0f);
	decal->set_modulate(Color(1, 1, 1, 1));
	// Alpha decides how much of the black is blended over the surface.
	decal->set_global_transform(Transform3D(basis, center));
	_apply_decal();
}

float CloudShadows3D::get_shadow_at(const Vector3 &p_position) const {
	DirectionalLight3D *light = _find_light();
	if (!enabled || clouds.is_null() || !light) {
		return 0.0f;
	}
	const Vector3 sun = light->get_global_transform().basis.get_column(2).normalized();
	return (1.0f - clouds->get_light_transmittance(p_position, sun, 8)) * strength * _fade_for(sun);
}

void CloudShadows3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			decal = memnew(Decal);
			add_child(decal, false, INTERNAL_MODE_FRONT);
			decal->set_as_top_level(true);
			decal->set_visible(false);
			set_process_internal(true);
			dirty = true;
			_apply_decal();
			_update(true);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (decal) {
				decal->queue_free();
				decal = nullptr;
			}
			texture.unref();
			set_process_internal(false);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			since_update += get_process_delta_time();
			if (since_update >= update_interval) {
				since_update = 0.0f;
				_update(false);
			}
		} break;
		case NOTIFICATION_TRANSFORM_CHANGED: {
			_mark_dirty();
		} break;
	}
}

void CloudShadows3D::set_clouds(const Ref<CloudLayer> &p_clouds) {
	clouds = p_clouds;
	_mark_dirty();
	_apply_decal();
	_update(true);
}

void CloudShadows3D::set_light(const NodePath &p_path) {
	light_path = p_path;
	_mark_dirty();
	_update(true);
}

void CloudShadows3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	_mark_dirty();
	_apply_decal();
	_update(true);
}

#define SHADOW_SETTER(m_name, m_type, m_member, m_expr) \
	void CloudShadows3D::set_##m_name(m_type p_value) { \
		m_member = m_expr; \
		_mark_dirty(); \
		_apply_decal(); \
		_update(true); \
	}

SHADOW_SETTER(strength, float, strength, CLAMP(p_value, 0.0f, 1.0f))
SHADOW_SETTER(size, float, size, MAX(p_value, 1.0f))
SHADOW_SETTER(depth, float, depth, MAX(p_value, 1.0f))
SHADOW_SETTER(resolution, int, resolution, CLAMP(p_value, 8, 512))
SHADOW_SETTER(follow_camera, bool, follow_camera, p_value)
SHADOW_SETTER(cull_mask, uint32_t, cull_mask, p_value)

void CloudShadows3D::set_update_interval(float p_seconds) {
	update_interval = MAX(p_seconds, 0.0f);
}

void CloudShadows3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_clouds", "clouds"), &CloudShadows3D::set_clouds);
	ClassDB::bind_method(D_METHOD("get_clouds"), &CloudShadows3D::get_clouds);
	ClassDB::bind_method(D_METHOD("set_light", "light"), &CloudShadows3D::set_light);
	ClassDB::bind_method(D_METHOD("get_light"), &CloudShadows3D::get_light);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &CloudShadows3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &CloudShadows3D::is_enabled);
	ClassDB::bind_method(D_METHOD("set_strength", "strength"), &CloudShadows3D::set_strength);
	ClassDB::bind_method(D_METHOD("get_strength"), &CloudShadows3D::get_strength);
	ClassDB::bind_method(D_METHOD("set_size", "size"), &CloudShadows3D::set_size);
	ClassDB::bind_method(D_METHOD("get_size"), &CloudShadows3D::get_size);
	ClassDB::bind_method(D_METHOD("set_depth", "depth"), &CloudShadows3D::set_depth);
	ClassDB::bind_method(D_METHOD("get_depth"), &CloudShadows3D::get_depth);
	ClassDB::bind_method(D_METHOD("set_resolution", "resolution"), &CloudShadows3D::set_resolution);
	ClassDB::bind_method(D_METHOD("get_resolution"), &CloudShadows3D::get_resolution);
	ClassDB::bind_method(D_METHOD("set_update_interval", "seconds"), &CloudShadows3D::set_update_interval);
	ClassDB::bind_method(D_METHOD("get_update_interval"), &CloudShadows3D::get_update_interval);
	ClassDB::bind_method(D_METHOD("set_follow_camera", "follow"), &CloudShadows3D::set_follow_camera);
	ClassDB::bind_method(D_METHOD("get_follow_camera"), &CloudShadows3D::get_follow_camera);
	ClassDB::bind_method(D_METHOD("set_cull_mask", "mask"), &CloudShadows3D::set_cull_mask);
	ClassDB::bind_method(D_METHOD("get_cull_mask"), &CloudShadows3D::get_cull_mask);
	ClassDB::bind_method(D_METHOD("get_shadow_at", "position"), &CloudShadows3D::get_shadow_at);
	ClassDB::bind_method(D_METHOD("update_now"), &CloudShadows3D::update_now);
	ClassDB::bind_method(D_METHOD("get_shadow_texture"), &CloudShadows3D::get_shadow_texture);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "clouds", PROPERTY_HINT_RESOURCE_TYPE, "CloudLayer"), "set_clouds", "get_clouds");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "light", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "DirectionalLight3D"), "set_light", "get_light");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "strength", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_strength", "get_strength");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "follow_camera"), "set_follow_camera", "get_follow_camera");
	ADD_GROUP("Area", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size", PROPERTY_HINT_RANGE, "10,5000,1,or_greater,suffix:m"), "set_size", "get_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "depth", PROPERTY_HINT_RANGE, "10,2000,1,or_greater,suffix:m"), "set_depth", "get_depth");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "resolution", PROPERTY_HINT_RANGE, "8,512,1"), "set_resolution", "get_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "update_interval", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:s"), "set_update_interval", "get_update_interval");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cull_mask", PROPERTY_HINT_LAYERS_3D_RENDER), "set_cull_mask", "get_cull_mask");
}

CloudShadows3D::CloudShadows3D() {
	set_notify_transform(true);
}
