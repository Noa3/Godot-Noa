/**************************************************************************/
/*  model_2d.cpp                                                          */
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

#include "model_2d.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/node_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/3d/world_environment.h"
#include "scene/main/viewport.h"
#include "scene/resources/environment.h"
#include "scene/resources/packed_scene.h"

static void _collect_aabb(Node *p_node, const Transform3D &p_parent, AABB &r_aabb, bool &r_has) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node3D *child = Object::cast_to<Node3D>(p_node->get_child(i));
		if (!child) {
			continue;
		}
		const Transform3D xf = p_parent * child->get_transform();
		if (GeometryInstance3D *gi = Object::cast_to<GeometryInstance3D>(child)) {
			const AABB box = xf.xform(gi->get_aabb());
			if (r_has) {
				r_aabb.merge_with(box);
			} else {
				r_aabb = box;
				r_has = true;
			}
		}
		_collect_aabb(child, xf, r_aabb, r_has);
	}
}

Dictionary Model2D::compute_layout(const AABB &p_aabb, const Vector3 &p_rotation_degrees, float p_pixels_per_unit, int p_padding) {
	const Basis basis = Basis::from_euler(Vector3(Math::deg_to_rad(p_rotation_degrees.x), Math::deg_to_rad(p_rotation_degrees.y), Math::deg_to_rad(p_rotation_degrees.z)));
	const Vector3 right = basis.get_column(0);
	const Vector3 up = basis.get_column(1);
	const Vector3 back = basis.get_column(2); // The camera looks along -back.
	const float ppu = MAX(p_pixels_per_unit, 0.001f);

	real_t min_r = 1e30, max_r = -1e30, min_u = 1e30, max_u = -1e30, max_z = -1e30, min_z = 1e30;
	for (int i = 0; i < 8; i++) {
		const Vector3 corner = p_aabb.get_endpoint(i);
		min_r = MIN(min_r, corner.dot(right));
		max_r = MAX(max_r, corner.dot(right));
		min_u = MIN(min_u, corner.dot(up));
		max_u = MAX(max_u, corner.dot(up));
		max_z = MAX(max_z, corner.dot(back));
		min_z = MIN(min_z, corner.dot(back));
	}
	const int pad = MAX(p_padding, 0);
	const int w = CLAMP(int(Math::ceil((max_r - min_r) * ppu)) + 2 * pad, 1, 4096);
	const int h = CLAMP(int(Math::ceil((max_u - min_u) * ppu)) + 2 * pad, 1, 4096);
	// The image shows exactly w x h pixels, centered on the middle of the projected box.
	const real_t cx = (min_r + max_r) * 0.5;
	const real_t cy = (min_u + max_u) * 0.5;
	const real_t margin = 1.0;

	Dictionary d;
	d["size"] = Vector2i(w, h);
	d["camera_position"] = basis.xform(Vector3(cx, cy, max_z + margin));
	d["camera_size"] = h / ppu;
	d["camera_far"] = (max_z - min_z) + 2.0 * margin;
	// The model's origin appears at (-cx, +cy) * ppu from the image center; moving the sprite by the opposite
	// puts the origin at the node's position.
	d["sprite_offset"] = Vector2(cx * ppu, -cy * ppu);
	return d;
}

void Model2D::_queue_refresh() {
	if (!refresh_queued) {
		refresh_queued = true;
		callable_mp(this, &Model2D::_refresh).call_deferred();
	}
}

void Model2D::_apply_update_mode() {
	switch (update_mode) {
		case UPDATE_ALWAYS:
			viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
			break;
		case UPDATE_WHEN_VISIBLE:
			viewport->set_update_mode(SubViewport::UPDATE_WHEN_PARENT_VISIBLE);
			break;
		case UPDATE_ON_CHANGE:
			viewport->set_update_mode(SubViewport::UPDATE_ONCE);
			break;
	}
}

void Model2D::_refresh() {
	refresh_queued = false;
	if (model_instance) {
		model_root->remove_child(model_instance);
		memdelete(model_instance);
		model_instance = nullptr;
	}
	if (model.is_valid()) {
		model_instance = model->instantiate();
		if (model_instance) {
			if (!Object::cast_to<Node3D>(model_instance)) {
				WARN_PRINT(vformat("Model2D \"%s\": the scene root must be a Node3D.", get_name()));
			}
			model_root->add_child(model_instance);
		}
	}
	AABB box;
	bool has = false;
	_collect_aabb(model_root, Transform3D(), box, has);
	if (!has) {
		// Nothing to draw: no render target, no updates.
		sprite->hide();
		viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
		current_size = Vector2i();
		return;
	}
	Dictionary layout = compute_layout(box, camera_rotation, pixels_per_unit, padding);
	current_size = layout["size"];
	viewport->set_size(current_size);
	const Basis basis = Basis::from_euler(Vector3(Math::deg_to_rad(camera_rotation.x), Math::deg_to_rad(camera_rotation.y), Math::deg_to_rad(camera_rotation.z)));
	camera->set_transform(Transform3D(basis, layout["camera_position"]));
	camera->set_orthogonal(real_t(layout["camera_size"]), 0.05, real_t(layout["camera_far"]));
	sprite->set_offset(layout["sprite_offset"]);
	sprite->set_texture(viewport->get_texture());
	sprite->show();
	viewport->set_msaa_3d(antialiasing);
	light->set_visible(use_default_light);
	_apply_update_mode();
}

void Model2D::request_update() {
	if (update_mode == UPDATE_ON_CHANGE && current_size != Vector2i()) {
		viewport->set_update_mode(SubViewport::UPDATE_ONCE);
	}
}

int64_t Model2D::get_estimated_memory_bytes() const {
	const int samples = antialiasing == Viewport::MSAA_DISABLED ? 1 : (antialiasing == Viewport::MSAA_2X ? 2 : (antialiasing == Viewport::MSAA_4X ? 4 : 8));
	return int64_t(current_size.x) * current_size.y * (4 + 4) * samples;
}

void Model2D::set_model(const Ref<PackedScene> &p_model) {
	model = p_model;
	_queue_refresh();
}

void Model2D::set_camera_rotation(const Vector3 &p_degrees) {
	camera_rotation = p_degrees;
	_queue_refresh();
}

void Model2D::set_pixels_per_unit(float p_ppu) {
	pixels_per_unit = MAX(p_ppu, 1.0f);
	_queue_refresh();
}

void Model2D::set_padding(int p_padding) {
	padding = MAX(p_padding, 0);
	_queue_refresh();
}

void Model2D::set_update_mode(UpdateMode p_mode) {
	update_mode = p_mode;
	if (current_size != Vector2i()) {
		_apply_update_mode();
	}
}

void Model2D::set_antialiasing(Viewport::MSAA p_msaa) {
	antialiasing = p_msaa;
	viewport->set_msaa_3d(antialiasing);
	request_update();
}

void Model2D::set_use_default_light(bool p_use) {
	use_default_light = p_use;
	light->set_visible(p_use);
	request_update();
}

void Model2D::set_ambient_color(const Color &p_color) {
	ambient_color = p_color;
	Ref<Environment> env = environment->get_environment();
	if (env.is_valid()) {
		env->set_ambient_light_color(p_color);
	}
	request_update();
}

void Model2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_model", "model"), &Model2D::set_model);
	ClassDB::bind_method(D_METHOD("get_model"), &Model2D::get_model);
	ClassDB::bind_method(D_METHOD("set_camera_rotation", "degrees"), &Model2D::set_camera_rotation);
	ClassDB::bind_method(D_METHOD("get_camera_rotation"), &Model2D::get_camera_rotation);
	ClassDB::bind_method(D_METHOD("set_pixels_per_unit", "pixels_per_unit"), &Model2D::set_pixels_per_unit);
	ClassDB::bind_method(D_METHOD("get_pixels_per_unit"), &Model2D::get_pixels_per_unit);
	ClassDB::bind_method(D_METHOD("set_padding", "padding"), &Model2D::set_padding);
	ClassDB::bind_method(D_METHOD("get_padding"), &Model2D::get_padding);
	ClassDB::bind_method(D_METHOD("set_update_mode", "mode"), &Model2D::set_update_mode);
	ClassDB::bind_method(D_METHOD("get_update_mode"), &Model2D::get_update_mode);
	ClassDB::bind_method(D_METHOD("set_antialiasing", "antialiasing"), &Model2D::set_antialiasing);
	ClassDB::bind_method(D_METHOD("get_antialiasing"), &Model2D::get_antialiasing);
	ClassDB::bind_method(D_METHOD("set_use_default_light", "use"), &Model2D::set_use_default_light);
	ClassDB::bind_method(D_METHOD("get_use_default_light"), &Model2D::get_use_default_light);
	ClassDB::bind_method(D_METHOD("set_ambient_color", "color"), &Model2D::set_ambient_color);
	ClassDB::bind_method(D_METHOD("get_ambient_color"), &Model2D::get_ambient_color);
	ClassDB::bind_method(D_METHOD("get_model_instance"), &Model2D::get_model_instance);
	ClassDB::bind_method(D_METHOD("get_image_size"), &Model2D::get_image_size);
	ClassDB::bind_method(D_METHOD("request_update"), &Model2D::request_update);
	ClassDB::bind_method(D_METHOD("get_estimated_memory_bytes"), &Model2D::get_estimated_memory_bytes);
	ClassDB::bind_static_method("Model2D", D_METHOD("compute_layout", "aabb", "rotation_degrees", "pixels_per_unit", "padding"), &Model2D::compute_layout);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "model", PROPERTY_HINT_RESOURCE_TYPE, "PackedScene"), "set_model", "get_model");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "camera_rotation", PROPERTY_HINT_RANGE, "-180,180,0.1,degrees"), "set_camera_rotation", "get_camera_rotation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "pixels_per_unit", PROPERTY_HINT_RANGE, "1,1024,0.1,or_greater"), "set_pixels_per_unit", "get_pixels_per_unit");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "padding", PROPERTY_HINT_RANGE, "0,64,1,or_greater,suffix:px"), "set_padding", "get_padding");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "update_mode", PROPERTY_HINT_ENUM, "Always,When Visible,On Change"), "set_update_mode", "get_update_mode");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "antialiasing", PROPERTY_HINT_ENUM, "Disabled (Fastest),2x,4x,8x (Slowest)"), "set_antialiasing", "get_antialiasing");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_default_light"), "set_use_default_light", "get_use_default_light");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "ambient_color"), "set_ambient_color", "get_ambient_color");

	BIND_ENUM_CONSTANT(UPDATE_ALWAYS);
	BIND_ENUM_CONSTANT(UPDATE_WHEN_VISIBLE);
	BIND_ENUM_CONSTANT(UPDATE_ON_CHANGE);
}

Model2D::Model2D() {
	// A hidden viewport with its own 3D world: it never shows the main 3D scene and the main scene never
	// shows the model. All parts are internal children (not saved, not shown in the scene tree).
	viewport = memnew(SubViewport);
	viewport->set_use_own_world_3d(true);
	viewport->set_transparent_background(true);
	viewport->set_disable_input(true);
	viewport->set_size(Size2i(1, 1));
	viewport->set_msaa_3d(antialiasing);
	viewport->set_update_mode(SubViewport::UPDATE_DISABLED);
	add_child(viewport, false, INTERNAL_MODE_FRONT);

	model_root = memnew(Node3D);
	viewport->add_child(model_root);

	camera = memnew(Camera3D);
	camera->set_current(true);
	viewport->add_child(camera);

	light = memnew(DirectionalLight3D);
	light->set_rotation_degrees(Vector3(-50, -30, 0));
	viewport->add_child(light);

	Ref<Environment> env;
	env.instantiate();
	env->set_background(Environment::BG_CLEAR_COLOR);
	env->set_ambient_source(Environment::AMBIENT_SOURCE_COLOR);
	env->set_ambient_light_color(ambient_color);
	environment = memnew(WorldEnvironment);
	environment->set_environment(env);
	viewport->add_child(environment);

	sprite = memnew(Sprite2D);
	sprite->hide();
	add_child(sprite, false, INTERNAL_MODE_FRONT);
}
