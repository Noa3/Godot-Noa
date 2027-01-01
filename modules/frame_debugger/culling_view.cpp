/**************************************************************************/
/*  culling_view.cpp                                                      */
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

#include "culling_view.h"

#include "core/config/engine.h"
#include "core/debugger/engine_debugger.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/material.h"
#include "servers/rendering/rendering_server.h"

static_assert((int)CullingView::REASON_MAX <= 16, "The reason mask of the culling view has 16 bits for the editor.");

void CullingView::initialize() {
	ERR_FAIL_COND(singleton != nullptr);
	memnew(CullingView);
	Engine::get_singleton()->add_singleton(Engine::Singleton("CullingView", singleton));
}

void CullingView::deinitialize() {
	if (singleton == nullptr) {
		return;
	}
	singleton->set_enabled(false);
	Engine::get_singleton()->remove_singleton("CullingView");
	memdelete(singleton);
}

CullingView::CullingView() {
	singleton = this;
	box_reason_mask = get_default_box_mask();
}

CullingView::~CullingView() {
	_free_overlay();
	singleton = nullptr;
}

Color CullingView::get_reason_color(int p_reason) {
	switch (p_reason) {
		case REASON_LAYER: {
			return Color(0.62, 0.62, 0.66);
		}
		case REASON_ROOM: {
			return Color(0.95, 0.3, 0.95);
		}
		case REASON_FRUSTUM: {
			return Color(1.0, 0.6, 0.1);
		}
		case REASON_FAR_PLANE: {
			return Color(1.0, 0.22, 0.22);
		}
		case REASON_VISIBILITY_RANGE: {
			return Color(1.0, 0.92, 0.2);
		}
		case REASON_SMALL: {
			return Color(0.2, 0.9, 1.0);
		}
		case REASON_OCCLUSION: {
			return Color(0.35, 0.5, 1.0);
		}
		default: {
			return Color(1, 1, 1);
		}
	}
}

uint32_t CullingView::get_default_box_mask() {
	// Everything but the two reasons that hide most of a scene all the time (objects behind the camera, other layers).
	return ((1u << REASON_MAX) - 1) & ~((1u << REASON_LAYER) | (1u << REASON_FRUSTUM));
}

Viewport *CullingView::_get_viewport() const {
	if (viewport_id.is_valid()) {
		return ObjectDB::get_instance<Viewport>(viewport_id);
	}
	SceneTree *tree = SceneTree::get_singleton();
	return tree ? tree->get_root() : nullptr;
}

void CullingView::_apply() {
	CullingDebug *debug = CullingDebug::get_singleton();
	ERR_FAIL_NULL_MSG(debug, "The culling view needs a renderer that culls a 3D scene. It does not work with the dummy renderer (--headless).");
	Viewport *viewport = _get_viewport();
	CullingDebug::Config config;
	config.enabled = enabled && viewport != nullptr;
	if (viewport != nullptr) {
		config.viewport = viewport->get_viewport_rid();
	}
	config.box_reason_mask = draw_boxes ? box_reason_mask : 0;
	config.freeze = frozen;
	config.depth_mip = depth_mip;
	debug->set_config(config);

	if (!enabled) {
		_free_overlay();
		snapshot = CullingDebug::Snapshot();
		known_serial = 0;
	} else if (!process_connected) {
		SceneTree *tree = SceneTree::get_singleton();
		ERR_FAIL_NULL(tree);
		tree->connect(SNAME("process_frame"), callable_mp(this, &CullingView::_process));
		process_connected = true;
	}
}

void CullingView::set_enabled(bool p_enabled) {
	if (enabled == p_enabled) {
		return;
	}
	if (p_enabled) {
		ERR_FAIL_COND_MSG(CullingDebug::get_singleton() == nullptr, "The culling view needs a renderer that culls a 3D scene. It does not work with the dummy renderer (--headless).");
	}
	enabled = p_enabled;
	_apply();
}

void CullingView::set_draw_boxes(bool p_draw) {
	draw_boxes = p_draw;
	if (enabled) {
		_apply();
	}
}

void CullingView::set_box_reasons(uint32_t p_mask) {
	box_reason_mask = p_mask & ((1u << REASON_MAX) - 1);
	if (enabled) {
		_apply();
	}
}

void CullingView::set_frozen(bool p_frozen) {
	frozen = p_frozen;
	if (enabled) {
		_apply();
	}
}

void CullingView::set_depth_mip(int p_mip) {
	depth_mip = MAX(-1, p_mip);
	if (enabled) {
		_apply();
	}
}

void CullingView::set_viewport(Viewport *p_viewport) {
	viewport_id = p_viewport ? p_viewport->get_instance_id() : ObjectID();
	if (enabled) {
		_free_overlay();
		known_serial = 0;
		_apply();
	}
}

void CullingView::_create_overlay(const RID &p_scenario) {
	RenderingServer *rs = RenderingServer::get_singleton();
	scenario = p_scenario;

	// A wire cube from (0, 0, 0) to (1, 1, 1); every box is this cube with its own scale and position.
	Vector<Vector3> lines;
	const int corners[12][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	for (int i = 0; i < 12; i++) {
		for (int j = 0; j < 2; j++) {
			const int c = corners[i][j];
			lines.push_back(Vector3(c & 1 ? 1 : 0, c & 2 ? 1 : 0, c & 4 ? 1 : 0));
		}
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = lines;

	material.instantiate();
	material->set_shading_mode(BaseMaterial3D::SHADING_MODE_UNSHADED);
	material->set_flag(BaseMaterial3D::FLAG_ALBEDO_FROM_VERTEX_COLOR, true);
	// The boxes belong to things that are hidden behind walls, so they are drawn over everything.
	material->set_flag(BaseMaterial3D::FLAG_DISABLE_DEPTH_TEST, true);
	material->set_transparency(BaseMaterial3D::TRANSPARENCY_ALPHA);
	material->set_cull_mode(BaseMaterial3D::CULL_DISABLED);
	material->set_render_priority(Material::RENDER_PRIORITY_MAX);

	box_mesh.instantiate();
	box_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, arrays);
	box_mesh->surface_set_material(0, material);

	boxes_multimesh = rs->multimesh_create();
	rs->multimesh_allocate_data(boxes_multimesh, CullingDebug::MAX_BOXES, RSE::MULTIMESH_TRANSFORM_3D, true);
	rs->multimesh_set_mesh(boxes_multimesh, box_mesh->get_rid());
	rs->multimesh_set_custom_aabb(boxes_multimesh, AABB(Vector3(-1e7, -1e7, -1e7), Vector3(2e7, 2e7, 2e7)));
	rs->multimesh_set_visible_instances(boxes_multimesh, 0);
	box_buffer.resize(CullingDebug::MAX_BOXES * 16);
	float *w = box_buffer.ptrw();
	for (int i = 0; i < box_buffer.size(); i++) {
		w[i] = 0.0f;
	}

	boxes_instance = rs->instance_create2(boxes_multimesh, scenario);
	rs->instance_set_ignore_culling(boxes_instance, true);
	rs->instance_geometry_set_cast_shadows_setting(boxes_instance, RSE::SHADOW_CASTING_SETTING_OFF);
	CullingDebug::get_singleton()->set_overlay_instance(0, boxes_instance);
}

void CullingView::_free_overlay() {
	CullingDebug *debug = CullingDebug::get_singleton();
	if (debug != nullptr) {
		debug->set_overlay_instance(0, RID());
		debug->set_overlay_instance(1, RID());
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs != nullptr) {
		if (frustum_instance.is_valid()) {
			rs->free_rid(frustum_instance);
		}
		if (boxes_instance.is_valid()) {
			rs->free_rid(boxes_instance);
		}
		if (boxes_multimesh.is_valid()) {
			rs->free_rid(boxes_multimesh);
		}
	}
	frustum_instance = RID();
	boxes_instance = RID();
	boxes_multimesh = RID();
	frustum_mesh.unref();
	box_mesh.unref();
	material.unref();
	box_buffer.clear();
	scenario = RID();
	frustum_drawn = false;
}

void CullingView::_update_boxes() {
	RenderingServer *rs = RenderingServer::get_singleton();
	const uint32_t count = draw_boxes ? MIN((uint32_t)snapshot.boxes.size(), CullingDebug::MAX_BOXES) : 0;
	float *w = box_buffer.ptrw();
	for (uint32_t i = 0; i < count; i++) {
		const CullingDebug::Box &box = snapshot.boxes[i];
		const Color color = get_reason_color(box.reason);
		float *p = w + i * 16;
		// Transform3D in the row order of the multimesh buffer: the wire cube scaled to the box and moved to its corner.
		p[0] = box.bounds[3] - box.bounds[0];
		p[1] = 0;
		p[2] = 0;
		p[3] = box.bounds[0];
		p[4] = 0;
		p[5] = box.bounds[4] - box.bounds[1];
		p[6] = 0;
		p[7] = box.bounds[1];
		p[8] = 0;
		p[9] = 0;
		p[10] = box.bounds[5] - box.bounds[2];
		p[11] = box.bounds[2];
		p[12] = color.r;
		p[13] = color.g;
		p[14] = color.b;
		p[15] = 1.0f;
	}
	rs->multimesh_set_buffer(boxes_multimesh, box_buffer);
	rs->multimesh_set_visible_instances(boxes_multimesh, count);
}

void CullingView::_update_frustum() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!snapshot.frozen) {
		if (frustum_instance.is_valid()) {
			CullingDebug::get_singleton()->set_overlay_instance(1, RID());
			rs->free_rid(frustum_instance);
			frustum_instance = RID();
			frustum_mesh.unref();
		}
		frustum_drawn = false;
		return;
	}
	if (frustum_drawn) {
		return; // The frozen camera does not change.
	}
	Vector3 corners[8];
	if (!snapshot.cull_projection.get_endpoints(snapshot.cull_transform, corners)) {
		return;
	}
	// Corners 0-3 are on the far plane (left-top, left-bottom, right-top, right-bottom), 4-7 on the near plane in the same order.
	const int edges[12][2] = { { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 }, { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } };
	Vector<Vector3> lines;
	Vector<Color> colors;
	for (int i = 0; i < 12; i++) {
		for (int j = 0; j < 2; j++) {
			lines.push_back(corners[edges[i][j]]);
			colors.push_back(Color(1.0, 1.0, 1.0));
		}
	}
	// A line from the frozen camera to the middle of the far plane, so the viewing direction is clear.
	lines.push_back(snapshot.cull_transform.origin);
	lines.push_back((corners[0] + corners[1] + corners[2] + corners[3]) * 0.25);
	colors.push_back(Color(1.0, 1.0, 1.0));
	colors.push_back(Color(1.0, 1.0, 1.0));

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = lines;
	arrays[Mesh::ARRAY_COLOR] = colors;
	if (frustum_instance.is_valid()) {
		CullingDebug::get_singleton()->set_overlay_instance(1, RID());
		rs->free_rid(frustum_instance);
	}
	frustum_mesh.instantiate();
	frustum_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_LINES, arrays);
	frustum_mesh->surface_set_material(0, material);
	frustum_instance = rs->instance_create2(frustum_mesh->get_rid(), scenario);
	rs->instance_set_ignore_culling(frustum_instance, true);
	rs->instance_geometry_set_cast_shadows_setting(frustum_instance, RSE::SHADOW_CASTING_SETTING_OFF);
	CullingDebug::get_singleton()->set_overlay_instance(1, frustum_instance);
	frustum_drawn = true;
}

void CullingView::_process() {
	if (!enabled) {
		return;
	}
	CullingDebug *debug = CullingDebug::get_singleton();
	Viewport *viewport = _get_viewport();
	if (debug == nullptr || viewport == nullptr) {
		return;
	}
	Ref<World3D> world = viewport->get_world_3d();
	const RID current_scenario = world.is_valid() ? world->get_scenario() : RID();
	if (current_scenario != scenario) {
		_free_overlay();
		if (current_scenario.is_valid()) {
			_create_overlay(current_scenario);
		}
	}
	if (scenario.is_null()) {
		return;
	}
	if (debug->fetch(snapshot, known_serial)) {
		known_serial = snapshot.serial;
		_update_boxes();
		_update_frustum();
	}
	_report_to_editor();
}

Dictionary CullingView::_stats_dictionary() const {
	Dictionary result;
	result["frame"] = (int64_t)snapshot.frame;
	result["geometry"] = (int64_t)snapshot.counters.geometry;
	result["drawn"] = (int64_t)snapshot.counters.drawn;
	PackedInt32Array hidden;
	hidden.resize(REASON_MAX);
	for (int i = 0; i < REASON_MAX; i++) {
		hidden.write[i] = snapshot.counters.hidden[i];
	}
	result["hidden"] = hidden;
	result["boxes_shown"] = (int64_t)MIN((uint32_t)snapshot.boxes.size(), CullingDebug::MAX_BOXES);
	result["boxes_dropped"] = (int64_t)snapshot.boxes_dropped;
	result["frozen"] = snapshot.frozen;
	Array external;
	for (const CullingDebug::External &E : snapshot.external) {
		Array entry;
		entry.push_back(String(E.group));
		entry.push_back(String(E.reason));
		entry.push_back((int64_t)E.count);
		external.push_back(entry);
	}
	result["external"] = external;
	result["depth_mip"] = snapshot.depth_mip;
	result["depth_mip_count"] = snapshot.depth_mip_count;
	// Why there may be no occluded objects: the load guard switches occlusion culling off while it costs more than it saves.
	Viewport *viewport = _get_viewport();
	if (viewport != nullptr) {
		result["occlusion"] = RenderingServer::get_singleton()->viewport_get_occlusion_culling_info(viewport->get_viewport_rid());
	}
	return result;
}

Dictionary CullingView::get_stats() const {
	return _stats_dictionary();
}

void CullingView::_report_to_editor() {
	if (!report_to_editor || !EngineDebugger::is_active() || snapshot.serial == 0) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_msec();
	if (now - last_report_msec < 250) {
		return;
	}
	last_report_msec = now;
	Dictionary stats = _stats_dictionary();
	if (snapshot.depth_image.is_valid()) {
		stats["depth_png"] = snapshot.depth_image->save_png_to_buffer();
	}
	Array message;
	message.push_back(stats);
	EngineDebugger::get_singleton()->send_message("frame_debugger:culling", message);
}

void CullingView::apply_editor_config(const Dictionary &p_config) {
	const bool want_enabled = p_config.get("enabled", false);
	draw_boxes = p_config.get("boxes", true);
	box_reason_mask = (uint32_t)(int64_t)p_config.get("box_mask", (int64_t)get_default_box_mask()) & ((1u << REASON_MAX) - 1);
	frozen = p_config.get("freeze", false);
	depth_mip = MAX(-1, (int)p_config.get("depth_mip", -1));
	report_to_editor = want_enabled;
	if (want_enabled && CullingDebug::get_singleton() == nullptr) {
		report_to_editor = false;
		Dictionary stats;
		stats["unavailable"] = true;
		Array message;
		message.push_back(stats);
		if (EngineDebugger::is_active()) {
			EngineDebugger::get_singleton()->send_message("frame_debugger:culling", message);
		}
		return;
	}
	enabled = want_enabled;
	last_report_msec = 0;
	_apply();
}

void CullingView::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &CullingView::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &CullingView::is_enabled);
	ClassDB::bind_method(D_METHOD("set_draw_boxes", "draw"), &CullingView::set_draw_boxes);
	ClassDB::bind_method(D_METHOD("is_drawing_boxes"), &CullingView::is_drawing_boxes);
	ClassDB::bind_method(D_METHOD("set_box_reasons", "mask"), &CullingView::set_box_reasons);
	ClassDB::bind_method(D_METHOD("get_box_reasons"), &CullingView::get_box_reasons);
	ClassDB::bind_method(D_METHOD("set_frozen", "frozen"), &CullingView::set_frozen);
	ClassDB::bind_method(D_METHOD("is_frozen"), &CullingView::is_frozen);
	ClassDB::bind_method(D_METHOD("set_depth_mip", "mip"), &CullingView::set_depth_mip);
	ClassDB::bind_method(D_METHOD("get_depth_mip"), &CullingView::get_depth_mip);
	ClassDB::bind_method(D_METHOD("set_viewport", "viewport"), &CullingView::set_viewport);
	ClassDB::bind_method(D_METHOD("get_stats"), &CullingView::get_stats);
	ClassDB::bind_method(D_METHOD("get_depth_image"), &CullingView::get_depth_image);
	ClassDB::bind_static_method("CullingView", D_METHOD("get_reason_color", "reason"), &CullingView::get_reason_color);

	BIND_ENUM_CONSTANT(REASON_LAYER);
	BIND_ENUM_CONSTANT(REASON_ROOM);
	BIND_ENUM_CONSTANT(REASON_FRUSTUM);
	BIND_ENUM_CONSTANT(REASON_FAR_PLANE);
	BIND_ENUM_CONSTANT(REASON_VISIBILITY_RANGE);
	BIND_ENUM_CONSTANT(REASON_SMALL);
	BIND_ENUM_CONSTANT(REASON_OCCLUSION);
	BIND_ENUM_CONSTANT(REASON_MAX);
}
