/**************************************************************************/
/*  bb_terrain.cpp                                                        */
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

#include "bb_terrain.h"

#include "bb_terrain_state.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/rendering/rendering_server.h"

#ifndef PHYSICS_3D_DISABLED
#include "scene/resources/3d/height_map_shape_3d.h"
#include "servers/physics_3d/physics_server_3d.h"
#endif

#ifdef TOOLS_ENABLED
#include "editor/editor_interface.h"
#endif

Ref<Shader> BBTerrain::shader;
Ref<Shader> BBTerrain::shader_state;

// The terrain shader. The vertex stage reads the height map, so the same ring mesh serves every level.
// Level L is drawn with cells 2^L times larger than the height map cells. The outer part of a ring morphs onto the
// grid of the next coarser level, so the rings meet without cracks. The fragment stage cuts away the part of a ring
// that the finer ring inside it already covers.
static const char *TERRAIN_SHADER_CODE = R"(
shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx, depth_draw_opaque;

uniform sampler2D height_map : filter_nearest, repeat_disable;
uniform sampler2D normal_map : filter_linear, repeat_disable;
uniform sampler2D splat_map : filter_linear, repeat_disable;
uniform sampler2D albedo_0 : source_color, filter_linear_mipmap_anisotropic, repeat_enable, hint_default_white;
uniform sampler2D albedo_1 : source_color, filter_linear_mipmap_anisotropic, repeat_enable, hint_default_white;
uniform sampler2D albedo_2 : source_color, filter_linear_mipmap_anisotropic, repeat_enable, hint_default_white;
uniform sampler2D albedo_3 : source_color, filter_linear_mipmap_anisotropic, repeat_enable, hint_default_white;
uniform sampler2D normal_0 : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_1 : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_2 : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_3 : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;

uniform int res = 129;
uniform float cell_size = 1.0;
uniform float ring_half = 32.0;
uniform vec2 cam_cell = vec2(0.0);
uniform vec4 tile_size = vec4(4.0);
uniform vec4 layer_roughness = vec4(0.9);
uniform float macro_strength = 0.3;
uniform int slope_layer = -1;
uniform vec2 slope_range = vec2(35.0, 50.0);
uniform float normal_strength = 1.0;
uniform bool use_normals = false;
//@state_declarations

varying vec2 v_cell;
varying flat float v_lod;

float fetch_h(ivec2 c) {
	return texelFetch(height_map, clamp(c, ivec2(0), ivec2(res - 1)), 0).r;
}

float height_at(vec2 cell) {
	vec2 f = floor(cell);
	vec2 t = cell - f;
	ivec2 i = ivec2(f);
	float a = mix(fetch_h(i), fetch_h(i + ivec2(1, 0)), t.x);
	float b = mix(fetch_h(i + ivec2(0, 1)), fetch_h(i + ivec2(1, 1)), t.x);
	return mix(a, b, t.y);
}

float hash21(vec2 p) {
	p = fract(p * vec2(123.34, 456.21));
	p += dot(p, p + 45.32);
	return fract(p.x * p.y);
}

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x);
	float b = mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x);
	return mix(a, b, f.y);
}

void vertex() {
	float lvl = round(log2(length(MODEL_MATRIX[0].xyz) / cell_size));
	float s = exp2(lvl);
	vec2 center = floor(cam_cell / (2.0 * s) + 0.5) * 2.0 * s;
	vec2 lp = VERTEX.xz;
	float edge = max(abs(lp.x), abs(lp.y)) / ring_half;
	float k = smoothstep(0.7, 1.0, edge);
	vec2 coarse = floor(lp * 0.5) * 2.0;
	vec2 cell = clamp(center + mix(lp, coarse, k) * s, vec2(0.0), vec2(float(res - 1)));
	v_cell = cell;
	v_lod = lvl;
	vec2 l = (cell - center) / s;
	VERTEX = vec3(l.x, height_at(cell), l.y);
	NORMAL = vec3(0.0, 1.0, 0.0);
}

void fragment() {
	if (v_lod > 0.5) {
		float s1 = exp2(v_lod - 1.0);
		vec2 c1 = floor(cam_cell / (2.0 * s1) + 0.5) * 2.0 * s1;
		vec2 d = abs(v_cell - c1);
		if (max(d.x, d.y) < (ring_half - 0.05) * s1) {
			discard;
		}
	}
	vec2 uv = (v_cell + 0.5) / float(res);
	vec2 nxz = texture(normal_map, uv).rg * 2.0 - 1.0;
	vec3 wn = vec3(nxz.x, sqrt(max(1.0 - dot(nxz, nxz), 0.0)), nxz.y);

	vec4 w = texture(splat_map, uv);
	float wsum = w.r + w.g + w.b + w.a;
	w = wsum > 0.001 ? w / wsum : vec4(1.0, 0.0, 0.0, 0.0);
	if (slope_layer >= 0) {
		float angle = degrees(acos(clamp(wn.y, 0.0, 1.0)));
		float steep = smoothstep(slope_range.x, slope_range.y, angle);
		vec4 hot = vec4(float(slope_layer == 0), float(slope_layer == 1), float(slope_layer == 2), float(slope_layer == 3));
		w = mix(w, hot, steep);
	}

	vec2 pos = v_cell * cell_size;
	vec2 u0 = pos / tile_size.x;
	vec2 u1 = pos / tile_size.y;
	vec2 u2 = pos / tile_size.z;
	vec2 u3 = pos / tile_size.w;
	vec3 albedo = texture(albedo_0, u0).rgb * w.r + texture(albedo_1, u1).rgb * w.g + texture(albedo_2, u2).rgb * w.b + texture(albedo_3, u3).rgb * w.a;

	if (use_normals) {
		vec2 dn = (texture(normal_0, u0).rg * 2.0 - 1.0) * w.r + (texture(normal_1, u1).rg * 2.0 - 1.0) * w.g + (texture(normal_2, u2).rg * 2.0 - 1.0) * w.b + (texture(normal_3, u3).rg * 2.0 - 1.0) * w.a;
		wn = normalize(vec3(wn.x + dn.x * normal_strength, wn.y, wn.z - dn.y * normal_strength));
	}

	float macro = 1.0;
	if (macro_strength > 0.0) {
		float n = value_noise(pos / 23.0) * 0.6 + value_noise(pos / 5.7) * 0.4;
		macro = 1.0 + (n - 0.5) * macro_strength;
	}

	vec3 final_albedo = albedo * macro;
	float final_rough = dot(w, layer_roughness);
//@state_apply
	ALBEDO = final_albedo;
	ROUGHNESS = final_rough;
	NORMAL = normalize((VIEW_MATRIX * vec4(wn, 0.0)).xyz);
//@state_normal
}
)";

// Godot-Noa: what a SurfaceStateMap knows about the ground (prints, wetness, mud, standing water, snow) on the
// terrain. Only used while such a node is in the tree; the code above is used otherwise.
static const char *TERRAIN_STATE_DECLARATIONS = R"(
uniform vec3 state_snow_color : source_color = vec3(0.93, 0.95, 1.0);
)";

static const char *TERRAIN_STATE_APPLY = R"(
	vec3 state_wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	SurfaceState st = sample_surface_state(state_wp);
	apply_surface_state(st, final_albedo, final_rough);
	// Snow that is left after the prints pressed it down, on ground that faces up; trodden snow is a little thinner.
	float snow_left = max(st.snow + min(st.displacement, 0.0), 0.0);
	float snow_cover = st.weight * smoothstep(0.003, 0.03, snow_left) * smoothstep(0.5, 0.8, wn.y) * (1.0 - 0.25 * st.compaction);
	final_albedo = mix(final_albedo, state_snow_color, snow_cover);
	final_rough = mix(final_rough, 0.75, snow_cover);
	// Damp ground is a little glossier, standing water is a mirror.
	SPECULAR = mix(mix(0.5, 0.62, surface_state_wetness(st)), 0.9, surface_state_water(st));
)";

static const char *TERRAIN_STATE_NORMAL = R"(
	NORMAL = surface_state_normal(NORMAL, state_wp, st, VIEW_MATRIX);
)";

static String _terrain_state_shader_code() {
	String code = TERRAIN_SHADER_CODE;
	code = code.replace("//@state_declarations", BBTerrainState::include_code() + String(TERRAIN_STATE_DECLARATIONS));
	code = code.replace("//@state_apply", TERRAIN_STATE_APPLY);
	code = code.replace("//@state_normal", TERRAIN_STATE_NORMAL);
	return code;
}

void BBTerrain::cleanup_static() {
	shader.unref();
	shader_state.unref();
}

Ref<Shader> BBTerrain::_get_shader() {
	if (state_map_id.is_valid()) {
		if (shader_state.is_null()) {
			shader_state.instantiate();
			shader_state->set_code(_terrain_state_shader_code());
		}
		return shader_state;
	}
	if (shader.is_null()) {
		shader.instantiate();
		shader->set_code(TERRAIN_SHADER_CODE);
	}
	return shader;
}

void BBTerrain::_ensure_material() {
	if (material.is_null()) {
		material.instantiate();
		material->set_shader(_get_shader());
	}
}

// With a SurfaceStateMap in the scene the terrain uses the shader that reads it; without one, the original shader.
void BBTerrain::_update_state_map() {
	ObjectID found;
	if (use_surface_state) {
		found = BBTerrainState::find_map(this);
	}
	if (found == state_map_id) {
		return;
	}
	state_map_id = found;
	if (material.is_valid()) {
		material->set_shader(_get_shader());
	}
}

void BBTerrain::_node_added(Node *p_node) {
	if (BBTerrainState::is_map(p_node)) {
		callable_mp(this, &BBTerrain::_update_state_map).call_deferred();
	}
}

void BBTerrain::_node_removed(Node *p_node) {
	if (state_map_id.is_valid() && p_node->get_instance_id() == state_map_id) {
		state_map_id = ObjectID();
		if (material.is_valid()) {
			material->set_shader(_get_shader());
		}
	}
}

void BBTerrain::set_use_surface_state(bool p_use) {
	use_surface_state = p_use;
	_update_state_map();
}

Ref<ArrayMesh> BBTerrain::_build_mesh(bool p_with_hole) {
	const int m = lod_grid;
	const int half = m / 2;
	const int hole = p_with_hole ? m / 4 - 1 : -1;

	Vector<Vector3> verts;
	Vector<Vector3> normals;
	Vector<int> indices;
	Vector<int> remap;
	remap.resize((m + 1) * (m + 1));
	remap.fill(-1);

	const auto vid = [&](int i, int j) {
		const int key = (j + half) * (m + 1) + (i + half);
		if (remap[key] < 0) {
			remap.write[key] = verts.size();
			verts.push_back(Vector3(i, 0, j));
			normals.push_back(Vector3(0, 1, 0));
		}
		return remap[key];
	};

	for (int j = -half; j < half; j++) {
		for (int i = -half; i < half; i++) {
			if (p_with_hole && i >= -hole && i + 1 <= hole && j >= -hole && j + 1 <= hole) {
				continue;
			}
			const int a = vid(i, j);
			const int b = vid(i + 1, j);
			const int c = vid(i, j + 1);
			const int d = vid(i + 1, j + 1);
			// Clockwise seen from above (front faces in Godot).
			if (((i + j) & 1) == 0) {
				indices.push_back(a);
				indices.push_back(b);
				indices.push_back(c);
				indices.push_back(b);
				indices.push_back(d);
				indices.push_back(c);
			} else {
				indices.push_back(a);
				indices.push_back(b);
				indices.push_back(d);
				indices.push_back(a);
				indices.push_back(d);
				indices.push_back(c);
			}
		}
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = verts;
	arrays[Mesh::ARRAY_NORMAL] = normals;
	arrays[Mesh::ARRAY_INDEX] = indices;
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	return mesh;
}

void BBTerrain::_build_meshes() {
	ring_mesh = _build_mesh(true);
	center_mesh = _build_mesh(false);
	_update_mesh_bounds();
}

void BBTerrain::_update_mesh_bounds() {
	if (ring_mesh.is_null() || center_mesh.is_null()) {
		return;
	}
	float lo = 0.0f;
	float hi = 0.0f;
	if (data.is_valid() && data->is_valid()) {
		lo = data->get_min_height();
		hi = data->get_max_height();
	}
	const float half = lod_grid * 0.5f;
	const AABB bounds(Vector3(-half, lo - 1.0f, -half), Vector3(lod_grid, hi - lo + 2.0f, lod_grid));
	ring_mesh->set_custom_aabb(bounds);
	center_mesh->set_custom_aabb(bounds);
}

void BBTerrain::_create_instances() {
	ERR_FAIL_COND(!is_inside_tree());
	_ensure_material();
	if (ring_mesh.is_null()) {
		_build_meshes();
	}
	const RID scenario = get_world_3d()->get_scenario();
	RenderingServer *rs = RenderingServer::get_singleton();
	for (int i = 0; i < lod_levels; i++) {
		const RID inst = rs->instance_create2((i == 0 ? center_mesh : ring_mesh)->get_rid(), scenario);
		rs->instance_attach_object_instance_id(inst, get_instance_id());
		rs->instance_geometry_set_material_override(inst, material->get_rid());
		instances.push_back(inst);
	}
	_apply_instance_settings();
	_push_layer_parameters();
	data_dirty = true;
	snap_valid = false;
}

void BBTerrain::_free_instances() {
	RenderingServer *rs = RenderingServer::get_singleton();
	for (const RID &inst : instances) {
		rs->free_rid(inst);
	}
	instances.clear();
}

void BBTerrain::_apply_instance_settings() {
	RenderingServer *rs = RenderingServer::get_singleton();
	const RSE::ShadowCastingSetting modes[4] = { RSE::SHADOW_CASTING_SETTING_OFF, RSE::SHADOW_CASTING_SETTING_ON, RSE::SHADOW_CASTING_SETTING_DOUBLE_SIDED, RSE::SHADOW_CASTING_SETTING_SHADOWS_ONLY };
	for (const RID &inst : instances) {
		rs->instance_geometry_set_cast_shadows_setting(inst, modes[CLAMP(shadow_mode, 0, 3)]);
	}
	_update_visibility();
}

void BBTerrain::_update_visibility() {
	const bool show = is_visible_in_tree() && data.is_valid() && data->is_valid() && height_tex.is_valid();
	RenderingServer *rs = RenderingServer::get_singleton();
	for (const RID &inst : instances) {
		rs->instance_set_visible(inst, show);
	}
}

void BBTerrain::_push_layer_parameters() {
	if (material.is_null()) {
		return;
	}
	Vector4 tiles;
	Vector4 rough;
	bool use_normals = false;
	for (int i = 0; i < LAYER_COUNT; i++) {
		material->set_shader_parameter(vformat("albedo_%d", i), layers[i].albedo);
		material->set_shader_parameter(vformat("normal_%d", i), layers[i].normal);
		tiles[i] = MAX(layers[i].tile_size, 0.01f);
		rough[i] = layers[i].roughness;
		use_normals = use_normals || layers[i].normal.is_valid();
	}
	material->set_shader_parameter("tile_size", tiles);
	material->set_shader_parameter("layer_roughness", rough);
	material->set_shader_parameter("use_normals", use_normals);
	material->set_shader_parameter("macro_strength", macro_variation);
	material->set_shader_parameter("slope_layer", slope_layer);
	material->set_shader_parameter("slope_range", Vector2(slope_start, MAX(slope_end, slope_start + 0.01f)));
	material->set_shader_parameter("normal_strength", normal_strength);
	material->set_shader_parameter("ring_half", lod_grid * 0.5f);
}

void BBTerrain::_update_textures() {
	data_dirty = false;
	if (material.is_null()) {
		return;
	}
	if (data.is_null() || !data->is_valid()) {
		height_tex.unref();
		normal_tex.unref();
		splat_tex.unref();
		tex_resolution = 0;
		_update_visibility();
		return;
	}
	const int res = data->get_resolution();
	Ref<Image> hi = data->get_height_image();
	Ref<Image> ni = data->get_normal_image();
	Ref<Image> si = data->get_splat_image();
	if (tex_resolution != res || height_tex.is_null()) {
		height_tex = ImageTexture::create_from_image(hi);
		normal_tex = ImageTexture::create_from_image(ni);
		splat_tex = ImageTexture::create_from_image(si);
		tex_resolution = res;
		material->set_shader_parameter("height_map", height_tex);
		material->set_shader_parameter("normal_map", normal_tex);
		material->set_shader_parameter("splat_map", splat_tex);
	} else {
		height_tex->update(hi);
		normal_tex->update(ni);
		splat_tex->update(si);
	}
	material->set_shader_parameter("res", res);
	material->set_shader_parameter("cell_size", data->get_cell_size());
	_update_mesh_bounds();
	_update_visibility();
	snap_valid = false;
}

Vector3 BBTerrain::_get_focus_position() const {
	if (!target.is_empty()) {
		const Node3D *t = Object::cast_to<Node3D>(get_node_or_null(target));
		if (t && t->is_inside_tree()) {
			return t->get_global_position();
		}
	}
	Camera3D *cam = nullptr;
#ifdef TOOLS_ENABLED
	if (Engine::get_singleton()->is_editor_hint() && EditorInterface::get_singleton()) {
		SubViewport *vp = EditorInterface::get_singleton()->get_editor_viewport_3d(0);
		if (vp) {
			cam = vp->get_camera_3d();
		}
	}
#endif
	if (!cam) {
		const Viewport *vp = get_viewport();
		if (vp) {
			cam = vp->get_camera_3d();
		}
	}
	if (cam) {
		return cam->get_global_position();
	}
	// No camera: center the detail in the middle of the terrain.
	const Vector2 size = data.is_valid() ? data->get_size() : Vector2();
	return get_global_position() + Vector3(size.x * 0.5f, 0.0f, size.y * 0.5f);
}

void BBTerrain::_update_clipmap(bool p_force) {
	if (instances.is_empty() || data.is_null() || !data->is_valid() || !is_inside_tree()) {
		return;
	}
	const float cs = data->get_cell_size();
	const Vector3 origin = get_global_position();
	const Vector3 focus = _get_focus_position();
	const Vector2 rel = Vector2(focus.x - origin.x, focus.z - origin.z) / cs;
	const Vector2 snapped(Math::floor(rel.x * 0.5f + 0.5f) * 2.0f, Math::floor(rel.y * 0.5f + 0.5f) * 2.0f);
	if (!p_force && snap_valid && snapped == last_snap) {
		return;
	}
	snap_valid = true;
	last_snap = snapped;
	material->set_shader_parameter("cam_cell", snapped);

	RenderingServer *rs = RenderingServer::get_singleton();
	for (int i = 0; i < instances.size(); i++) {
		const float s = (float)(1 << i);
		const float step = 2.0f * s;
		const Vector2 center(Math::floor(snapped.x / step + 0.5f) * step, Math::floor(snapped.y / step + 0.5f) * step);
		const Transform3D xf(Basis::from_scale(Vector3(cs * s, 1.0f, cs * s)), origin + Vector3(center.x * cs, 0.0f, center.y * cs));
		rs->instance_set_transform(instances[i], xf);
	}
}

void BBTerrain::_data_changed() {
	data_dirty = true;
	collision_dirty = true;
	if (!is_processing_internal() && is_inside_tree()) {
		set_process_internal(true);
	}
	update_configuration_warnings();
}

void BBTerrain::_free_collision() {
#ifndef PHYSICS_3D_DISABLED
	if (body.is_valid()) {
		PhysicsServer3D::get_singleton()->free_rid(body);
		body = RID();
	}
	shape.unref();
#endif
}

void BBTerrain::_update_collision(bool p_rebuild_body) {
#ifndef PHYSICS_3D_DISABLED
	collision_dirty = false;
	collision_timer = 0.0f;
	if (Engine::get_singleton()->is_editor_hint() || !collision_enabled || !in_world || data.is_null() || !data->is_valid()) {
		_free_collision();
		return;
	}
	PhysicsServer3D *ps = PhysicsServer3D::get_singleton();
	const int res = data->get_resolution();
	const float cs = data->get_cell_size();
	bool new_body = false;
	if (!body.is_valid()) {
		body = ps->body_create();
		ps->body_set_mode(body, PS3DE::BODY_MODE_STATIC);
		ps->body_attach_object_instance_id(body, get_instance_id());
		ps->body_set_space(body, get_world_3d()->get_space());
		new_body = true;
	}
	if (shape.is_null()) {
		shape.instantiate();
		new_body = true;
	}
	if (new_body || p_rebuild_body || shape->get_map_width() != res) {
		shape->set_map_width(res);
		shape->set_map_depth(res);
	}
	Vector<real_t> map;
	map.resize(res * res);
	const Vector<float> &h = data->get_heights();
	for (int i = 0; i < res * res; i++) {
		map.write[i] = h[i];
	}
	shape->set_map_data(map);
	if (new_body || p_rebuild_body) {
		ps->body_clear_shapes(body);
		const float mid = (res - 1) * 0.5f * cs;
		ps->body_add_shape(body, shape->get_rid(), Transform3D(Basis::from_scale(Vector3(cs, 1.0f, cs)), Vector3(mid, 0.0f, mid)));
		ps->body_set_collision_layer(body, collision_layer);
		ps->body_set_collision_mask(body, collision_mask);
		ps->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), get_global_position()));
	}
#endif
}

void BBTerrain::_rebuild() {
	if (!in_world) {
		return;
	}
	_free_instances();
	ring_mesh.unref();
	center_mesh.unref();
	_create_instances();
	_update_collision(true);
	if (!is_processing_internal()) {
		set_process_internal(true);
	}
}

void BBTerrain::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			get_tree()->connect("node_added", callable_mp(this, &BBTerrain::_node_added));
			get_tree()->connect("node_removed", callable_mp(this, &BBTerrain::_node_removed));
			_update_state_map();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			if (get_tree()->is_connected("node_added", callable_mp(this, &BBTerrain::_node_added))) {
				get_tree()->disconnect("node_added", callable_mp(this, &BBTerrain::_node_added));
				get_tree()->disconnect("node_removed", callable_mp(this, &BBTerrain::_node_removed));
			}
			state_map_id = ObjectID();
		} break;

		case NOTIFICATION_ENTER_WORLD: {
			in_world = true;
			set_notify_transform(true);
			_create_instances();
			_update_collision(true);
			set_process_internal(true);
		} break;

		case NOTIFICATION_EXIT_WORLD: {
			in_world = false;
			set_process_internal(false);
			_free_instances();
			_free_collision();
			ring_mesh.unref();
			center_mesh.unref();
			height_tex.unref();
			normal_tex.unref();
			splat_tex.unref();
			tex_resolution = 0;
		} break;

		case NOTIFICATION_VISIBILITY_CHANGED: {
			_update_visibility();
		} break;

		case NOTIFICATION_TRANSFORM_CHANGED: {
			snap_valid = false;
#ifndef PHYSICS_3D_DISABLED
			if (body.is_valid()) {
				PhysicsServer3D::get_singleton()->body_set_state(body, PS3DE::BODY_STATE_TRANSFORM, Transform3D(Basis(), get_global_position()));
			}
#endif
		} break;

		case NOTIFICATION_INTERNAL_PROCESS: {
			if (data_dirty) {
				_update_textures();
			}
			_update_clipmap(false);
			if (collision_dirty) {
				collision_timer += get_process_delta_time();
				if (collision_timer >= 0.1f) {
					_update_collision(false);
				}
			}
		} break;
	}
}

void BBTerrain::set_data(const Ref<BBTerrainData> &p_data) {
	if (data == p_data) {
		return;
	}
	if (data.is_valid()) {
		data->disconnect_changed(callable_mp(this, &BBTerrain::_data_changed));
	}
	data = p_data;
	if (data.is_valid()) {
		data->connect_changed(callable_mp(this, &BBTerrain::_data_changed));
	}
	_data_changed();
	if (in_world) {
		_update_collision(true);
	}
	update_configuration_warnings();
}

void BBTerrain::set_target(const NodePath &p_target) {
	target = p_target;
	snap_valid = false;
}

void BBTerrain::set_lod_grid(int p_grid) {
	p_grid = CLAMP((p_grid / 4) * 4, 16, 256);
	if (p_grid == lod_grid) {
		return;
	}
	lod_grid = p_grid;
	_rebuild();
}

void BBTerrain::set_lod_levels(int p_levels) {
	p_levels = CLAMP(p_levels, 1, 12);
	if (p_levels == lod_levels) {
		return;
	}
	lod_levels = p_levels;
	_rebuild();
}

void BBTerrain::set_layer_albedo(int p_layer, const Ref<Texture2D> &p_texture) {
	ERR_FAIL_INDEX(p_layer, LAYER_COUNT);
	layers[p_layer].albedo = p_texture;
	_push_layer_parameters();
}

Ref<Texture2D> BBTerrain::get_layer_albedo(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, LAYER_COUNT, Ref<Texture2D>());
	return layers[p_layer].albedo;
}

void BBTerrain::set_layer_normal(int p_layer, const Ref<Texture2D> &p_texture) {
	ERR_FAIL_INDEX(p_layer, LAYER_COUNT);
	layers[p_layer].normal = p_texture;
	_push_layer_parameters();
}

Ref<Texture2D> BBTerrain::get_layer_normal(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, LAYER_COUNT, Ref<Texture2D>());
	return layers[p_layer].normal;
}

void BBTerrain::set_layer_tile_size(int p_layer, float p_size) {
	ERR_FAIL_INDEX(p_layer, LAYER_COUNT);
	layers[p_layer].tile_size = p_size;
	_push_layer_parameters();
}

float BBTerrain::get_layer_tile_size(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, LAYER_COUNT, 1.0f);
	return layers[p_layer].tile_size;
}

void BBTerrain::set_layer_roughness(int p_layer, float p_roughness) {
	ERR_FAIL_INDEX(p_layer, LAYER_COUNT);
	layers[p_layer].roughness = p_roughness;
	_push_layer_parameters();
}

float BBTerrain::get_layer_roughness(int p_layer) const {
	ERR_FAIL_INDEX_V(p_layer, LAYER_COUNT, 1.0f);
	return layers[p_layer].roughness;
}

void BBTerrain::set_slope_layer(int p_layer) {
	slope_layer = CLAMP(p_layer, -1, LAYER_COUNT - 1);
	_push_layer_parameters();
}

void BBTerrain::set_slope_start(float p_degrees) {
	slope_start = p_degrees;
	_push_layer_parameters();
}

void BBTerrain::set_slope_end(float p_degrees) {
	slope_end = p_degrees;
	_push_layer_parameters();
}

void BBTerrain::set_macro_variation(float p_amount) {
	macro_variation = CLAMP(p_amount, 0.0f, 1.0f);
	_push_layer_parameters();
}

void BBTerrain::set_normal_strength(float p_strength) {
	normal_strength = p_strength;
	_push_layer_parameters();
}

void BBTerrain::set_shadow_mode(int p_mode) {
	shadow_mode = CLAMP(p_mode, 0, 3);
	_apply_instance_settings();
}

void BBTerrain::set_collision_enabled(bool p_enabled) {
	collision_enabled = p_enabled;
	if (in_world) {
		_update_collision(true);
	}
}

void BBTerrain::set_collision_layer(uint32_t p_layer) {
	collision_layer = p_layer;
#ifndef PHYSICS_3D_DISABLED
	if (body.is_valid()) {
		PhysicsServer3D::get_singleton()->body_set_collision_layer(body, collision_layer);
	}
#endif
}

void BBTerrain::set_collision_mask(uint32_t p_mask) {
	collision_mask = p_mask;
#ifndef PHYSICS_3D_DISABLED
	if (body.is_valid()) {
		PhysicsServer3D::get_singleton()->body_set_collision_mask(body, collision_mask);
	}
#endif
}

float BBTerrain::get_height_at(const Vector3 &p_world_position) const {
	if (data.is_null() || !data->is_valid()) {
		return NAN;
	}
	const Vector3 local = p_world_position - get_global_position();
	const float h = data->get_height_at_position(Vector2(local.x, local.z));
	return h + get_global_position().y;
}

Vector3 BBTerrain::get_normal_at(const Vector3 &p_world_position) const {
	if (data.is_null() || !data->is_valid()) {
		return Vector3(0, 1, 0);
	}
	const Vector3 local = p_world_position - get_global_position();
	const float cs = data->get_cell_size();
	const Vector2 c = Vector2(local.x, local.z) / cs;
	const float dx = data->get_height_bilinear(c - Vector2(1, 0)) - data->get_height_bilinear(c + Vector2(1, 0));
	const float dz = data->get_height_bilinear(c - Vector2(0, 1)) - data->get_height_bilinear(c + Vector2(0, 1));
	return Vector3(dx, 2.0f * cs, dz).normalized();
}

Vector3 BBTerrain::intersect_ray(const Vector3 &p_origin, const Vector3 &p_direction, float p_max_distance) const {
	if (data.is_null() || !data->is_valid()) {
		return Vector3(NAN, NAN, NAN);
	}
	const Vector3 origin = get_global_position();
	const Vector3 hit = data->intersect_ray(p_origin - origin, p_direction, p_max_distance);
	return hit + origin;
}

void BBTerrain::refresh() {
	data_dirty = true;
	collision_dirty = true;
	snap_valid = false;
}

PackedStringArray BBTerrain::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	if (data.is_null()) {
		warnings.push_back(RTR("A BBTerrainData resource is needed. Assign one and set its resolution to create a flat terrain."));
	} else if (!data->is_valid()) {
		warnings.push_back(RTR("The BBTerrainData is empty. Set its resolution (for example 513 or 1025) to create the height map."));
	}
	return warnings;
}

void BBTerrain::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_data", "data"), &BBTerrain::set_data);
	ClassDB::bind_method(D_METHOD("get_data"), &BBTerrain::get_data);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &BBTerrain::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &BBTerrain::get_target);
	ClassDB::bind_method(D_METHOD("set_lod_grid", "grid"), &BBTerrain::set_lod_grid);
	ClassDB::bind_method(D_METHOD("get_lod_grid"), &BBTerrain::get_lod_grid);
	ClassDB::bind_method(D_METHOD("set_lod_levels", "levels"), &BBTerrain::set_lod_levels);
	ClassDB::bind_method(D_METHOD("get_lod_levels"), &BBTerrain::get_lod_levels);

	ClassDB::bind_method(D_METHOD("set_layer_albedo", "layer", "texture"), &BBTerrain::set_layer_albedo);
	ClassDB::bind_method(D_METHOD("get_layer_albedo", "layer"), &BBTerrain::get_layer_albedo);
	ClassDB::bind_method(D_METHOD("set_layer_normal", "layer", "texture"), &BBTerrain::set_layer_normal);
	ClassDB::bind_method(D_METHOD("get_layer_normal", "layer"), &BBTerrain::get_layer_normal);
	ClassDB::bind_method(D_METHOD("set_layer_tile_size", "layer", "size"), &BBTerrain::set_layer_tile_size);
	ClassDB::bind_method(D_METHOD("get_layer_tile_size", "layer"), &BBTerrain::get_layer_tile_size);
	ClassDB::bind_method(D_METHOD("set_layer_roughness", "layer", "roughness"), &BBTerrain::set_layer_roughness);
	ClassDB::bind_method(D_METHOD("get_layer_roughness", "layer"), &BBTerrain::get_layer_roughness);

	ClassDB::bind_method(D_METHOD("set_slope_layer", "layer"), &BBTerrain::set_slope_layer);
	ClassDB::bind_method(D_METHOD("get_slope_layer"), &BBTerrain::get_slope_layer);
	ClassDB::bind_method(D_METHOD("set_slope_start", "degrees"), &BBTerrain::set_slope_start);
	ClassDB::bind_method(D_METHOD("get_slope_start"), &BBTerrain::get_slope_start);
	ClassDB::bind_method(D_METHOD("set_slope_end", "degrees"), &BBTerrain::set_slope_end);
	ClassDB::bind_method(D_METHOD("get_slope_end"), &BBTerrain::get_slope_end);
	ClassDB::bind_method(D_METHOD("set_macro_variation", "amount"), &BBTerrain::set_macro_variation);
	ClassDB::bind_method(D_METHOD("get_macro_variation"), &BBTerrain::get_macro_variation);
	ClassDB::bind_method(D_METHOD("set_use_surface_state", "use"), &BBTerrain::set_use_surface_state);
	ClassDB::bind_method(D_METHOD("is_using_surface_state"), &BBTerrain::is_using_surface_state);
	ClassDB::bind_method(D_METHOD("set_normal_strength", "strength"), &BBTerrain::set_normal_strength);
	ClassDB::bind_method(D_METHOD("get_normal_strength"), &BBTerrain::get_normal_strength);
	ClassDB::bind_method(D_METHOD("set_shadow_mode", "mode"), &BBTerrain::set_shadow_mode);
	ClassDB::bind_method(D_METHOD("get_shadow_mode"), &BBTerrain::get_shadow_mode);

	ClassDB::bind_method(D_METHOD("set_collision_enabled", "enabled"), &BBTerrain::set_collision_enabled);
	ClassDB::bind_method(D_METHOD("is_collision_enabled"), &BBTerrain::is_collision_enabled);
	ClassDB::bind_method(D_METHOD("set_collision_layer", "layer"), &BBTerrain::set_collision_layer);
	ClassDB::bind_method(D_METHOD("get_collision_layer"), &BBTerrain::get_collision_layer);
	ClassDB::bind_method(D_METHOD("set_collision_mask", "mask"), &BBTerrain::set_collision_mask);
	ClassDB::bind_method(D_METHOD("get_collision_mask"), &BBTerrain::get_collision_mask);

	ClassDB::bind_method(D_METHOD("get_height_at", "world_position"), &BBTerrain::get_height_at);
	ClassDB::bind_method(D_METHOD("get_normal_at", "world_position"), &BBTerrain::get_normal_at);
	ClassDB::bind_method(D_METHOD("intersect_ray", "origin", "direction", "max_distance"), &BBTerrain::intersect_ray, DEFVAL(100000.0f));
	ClassDB::bind_method(D_METHOD("refresh"), &BBTerrain::refresh);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "data", PROPERTY_HINT_RESOURCE_TYPE, "BBTerrainData"), "set_data", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_target", "get_target");

	ADD_GROUP("Level of Detail", "lod_");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lod_grid", PROPERTY_HINT_RANGE, "16,256,4"), "set_lod_grid", "get_lod_grid");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "lod_levels", PROPERTY_HINT_RANGE, "1,12,1"), "set_lod_levels", "get_lod_levels");

	for (int i = 0; i < LAYER_COUNT; i++) {
		const String prefix = vformat("layer_%d/", i);
		ADD_GROUP(vformat("Layer %d", i), prefix);
		ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, prefix + "albedo", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_layer_albedo", "get_layer_albedo", i);
		ADD_PROPERTYI(PropertyInfo(Variant::OBJECT, prefix + "normal", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_layer_normal", "get_layer_normal", i);
		ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, prefix + "tile_size", PROPERTY_HINT_RANGE, "0.1,200,0.1,or_greater,suffix:m"), "set_layer_tile_size", "get_layer_tile_size", i);
		ADD_PROPERTYI(PropertyInfo(Variant::FLOAT, prefix + "roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_layer_roughness", "get_layer_roughness", i);
	}

	ADD_GROUP("Shading", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "slope_layer", PROPERTY_HINT_RANGE, "-1,3,1"), "set_slope_layer", "get_slope_layer");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "slope_start", PROPERTY_HINT_RANGE, "0,90,0.5,suffix:\u00B0"), "set_slope_start", "get_slope_start");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "slope_end", PROPERTY_HINT_RANGE, "0,90,0.5,suffix:\u00B0"), "set_slope_end", "get_slope_end");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "macro_variation", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_macro_variation", "get_macro_variation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "normal_strength", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_normal_strength", "get_normal_strength");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_surface_state"), "set_use_surface_state", "is_using_surface_state");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_mode", PROPERTY_HINT_ENUM, "Off,On,Double-Sided,Shadows Only"), "set_shadow_mode", "get_shadow_mode");

	ADD_GROUP("Collision", "collision_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "collision_enabled"), "set_collision_enabled", "is_collision_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_layer", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_layer", "get_collision_layer");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "collision_mask", PROPERTY_HINT_LAYERS_3D_PHYSICS), "set_collision_mask", "get_collision_mask");
}

BBTerrain::BBTerrain() {
}

BBTerrain::~BBTerrain() {
	if (data.is_valid()) {
		data->disconnect_changed(callable_mp(this, &BBTerrain::_data_changed));
	}
}
