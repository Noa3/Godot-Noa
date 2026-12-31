/**************************************************************************/
/*  bb_terrain_foliage.cpp                                                */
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

#include "bb_terrain_foliage.h"

#include "bb_terrain_state.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/hashfuncs.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/rendering/rendering_server.h"

Ref<Shader> BBTerrainFoliage::wind_shader;
Ref<Shader> BBTerrainFoliage::wind_shader_state;

static const char *FOLIAGE_WIND_SHADER_CODE = R"(
// Godot-Noa: wind for BBTerrainFoliage. The plant sways more the higher the vertex is above its root.
shader_type spatial;
render_mode cull_disabled;

uniform sampler2D albedo_texture : source_color, filter_linear_mipmap, repeat_enable, hint_default_white;
uniform vec4 albedo_color : source_color = vec4(1.0);
uniform float alpha_scissor = 0.5;
uniform float wind_strength = 0.25;
uniform float wind_speed = 1.5;
uniform float wind_scale = 0.15;
uniform float wind_height = 1.0;
//@state_declarations

void vertex() {
	vec3 world = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	float t = TIME * wind_speed;
	float gust = sin(t + world.x * wind_scale) * 0.6 + sin(t * 1.7 + world.z * wind_scale * 1.3) * 0.4;
	float flutter = sin(t * 3.1 + world.x * wind_scale * 4.0 + world.z * wind_scale * 3.0) * 0.25;
	float weight = clamp(VERTEX.y / max(wind_height, 0.01), 0.0, 1.0);
	weight *= weight;
	vec3 offset = vec3(gust + flutter, 0.0, (gust - flutter) * 0.5) * wind_strength * weight;
//@state_vertex
	VERTEX += inverse(mat3(MODEL_MATRIX)) * offset;
}

void fragment() {
	vec4 c = texture(albedo_texture, UV) * albedo_color;
	ALBEDO = c.rgb;
	ALPHA = c.a;
	ALPHA_SCISSOR_THRESHOLD = alpha_scissor;
	ROUGHNESS = 0.85;
}
)";

// Godot-Noa: plants that were walked or driven over (the plant stand of a SurfaceStateMap) lie down towards the
// direction of the movement and are crushed shorter. Only used while such a node is in the tree.
static const char *FOLIAGE_STATE_DECLARATIONS = R"(
uniform float trample_lie_angle = 1.45;
uniform float trample_crush : hint_range(0.0, 0.9) = 0.75;
)";

static const char *FOLIAGE_STATE_VERTEX = R"(
	vec3 state_root = MODEL_MATRIX[3].xyz;
	SurfaceState st = sample_surface_state(state_root);
	float lie = st.weight * (1.0 - st.stand);
	if (lie > 0.001) {
		float jitter = fract(sin(dot(state_root.xz, vec2(12.9898, 78.233))) * 43758.5453);
		float a = st.lean + (jitter - 0.5) * 0.7;
		float tip = clamp(VERTEX.y / max(wind_height, 0.01), 0.0, 1.0);
		float ang = trample_lie_angle * lie * tip;
		float h = VERTEX.y * (1.0 - trample_crush * lie);
		offset += vec3(cos(a), 0.0, sin(a)) * (h * sin(ang)) + vec3(0.0, h * cos(ang) - VERTEX.y, 0.0);
	}
)";

static String _foliage_state_shader_code() {
	String code = FOLIAGE_WIND_SHADER_CODE;
	code = code.replace("//@state_declarations", BBTerrainState::include_code() + String(FOLIAGE_STATE_DECLARATIONS));
	code = code.replace("//@state_vertex", FOLIAGE_STATE_VERTEX);
	return code;
}

static float _foliage_random(uint32_t p_seed, int p_cx, int p_cz, int p_index, int p_channel) {
	uint32_t h = hash_murmur3_one_32(p_seed);
	h = hash_murmur3_one_32((uint32_t)p_cx, h);
	h = hash_murmur3_one_32((uint32_t)p_cz, h);
	h = hash_murmur3_one_32((uint32_t)p_index, h);
	h = hash_murmur3_one_32((uint32_t)p_channel, h);
	h = hash_fmix32(h);
	return (float)(h & 0xFFFFFF) / 16777216.0f;
}

void BBTerrainFoliage::cleanup_static() {
	wind_shader.unref();
	wind_shader_state.unref();
}

Ref<Shader> BBTerrainFoliage::_get_wind_shader() {
	if (state_map_id.is_valid()) {
		if (wind_shader_state.is_null()) {
			wind_shader_state.instantiate();
			wind_shader_state->set_code(_foliage_state_shader_code());
		}
		return wind_shader_state;
	}
	if (wind_shader.is_null()) {
		wind_shader.instantiate();
		wind_shader->set_code(FOLIAGE_WIND_SHADER_CODE);
	}
	return wind_shader;
}

// With a SurfaceStateMap in the scene the wind material reads the plant stand; without one it is the original shader.
void BBTerrainFoliage::_update_state_map() {
	ObjectID found;
	if (use_surface_state) {
		found = BBTerrainState::find_map(this);
	}
	if (found == state_map_id) {
		return;
	}
	state_map_id = found;
	if (wind_material.is_valid()) {
		wind_material->set_shader(_get_wind_shader());
	}
}

void BBTerrainFoliage::_node_added(Node *p_node) {
	if (BBTerrainState::is_map(p_node)) {
		callable_mp(this, &BBTerrainFoliage::_update_state_map).call_deferred();
	}
}

void BBTerrainFoliage::_node_removed(Node *p_node) {
	if (state_map_id.is_valid() && p_node->get_instance_id() == state_map_id) {
		state_map_id = ObjectID();
		if (wind_material.is_valid()) {
			wind_material->set_shader(_get_wind_shader());
		}
	}
}

void BBTerrainFoliage::set_use_surface_state(bool p_use) {
	use_surface_state = p_use;
	_update_state_map();
}

BBTerrain *BBTerrainFoliage::_get_terrain() const {
	if (!is_inside_tree()) {
		return nullptr;
	}
	if (terrain_path.is_empty()) {
		return Object::cast_to<BBTerrain>(get_parent());
	}
	return Object::cast_to<BBTerrain>(get_node_or_null(terrain_path));
}

Ref<Material> BBTerrainFoliage::_get_material() const {
	if (material_override.is_valid()) {
		return material_override;
	}
	if (wind_enabled) {
		return wind_material;
	}
	return Ref<Material>();
}

void BBTerrainFoliage::_free_chunk(Chunk &r_chunk) {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (r_chunk.instance.is_valid()) {
		rs->free_rid(r_chunk.instance);
		r_chunk.instance = RID();
	}
	if (r_chunk.multimesh.is_valid()) {
		rs->free_rid(r_chunk.multimesh);
		r_chunk.multimesh = RID();
	}
	r_chunk.count = 0;
}

void BBTerrainFoliage::_free_chunks() {
	for (KeyValue<Vector2i, Chunk> &kv : chunks) {
		_free_chunk(kv.value);
	}
	chunks.clear();
}

void BBTerrainFoliage::_data_changed() {
	change_timer = 0.3f;
	for (KeyValue<Vector2i, Chunk> &kv : chunks) {
		kv.value.dirty = true;
	}
}

void BBTerrainFoliage::_mark_all_dirty() {
	_data_changed();
	change_timer = 0.0f;
	update_timer = 0.0f;
}

void BBTerrainFoliage::_build_chunk(BBTerrain *p_terrain, const Vector2i &p_cell, Chunk &r_chunk, int p_level) {
	RenderingServer *rs = RenderingServer::get_singleton();
	Ref<BBTerrainData> data = p_terrain->get_data();
	const Ref<Mesh> m = p_level == 0 ? mesh : far_mesh;
	r_chunk.level = p_level;
	r_chunk.dirty = false;

	Vector<float> buffer;
	int count = 0;
	AABB bounds;
	bool has_bounds = false;
	if (m.is_valid() && data.is_valid() && data->is_valid()) {
		const float cs = chunk_size;
		const Vector2 base(p_cell.x * cs, p_cell.y * cs);
		const Vector2 size = data->get_size();
		const float cell = data->get_cell_size();
		const float dens = density * (p_level == 1 ? far_density_factor : 1.0f);
		const int wanted = (int)MIN(Math::ceil(dens * cs * cs), 30000.0f);
		buffer.resize(wanted * 12);
		float *w = buffer.ptrw();
		const float slope_limit = Math::cos(Math::deg_to_rad(CLAMP(max_slope, 0.0f, 90.0f)));
		const uint32_t used = (uint32_t)seed;
		for (int i = 0; i < wanted; i++) {
			const float x = base.x + _foliage_random(used, p_cell.x, p_cell.y, i, 0) * cs;
			const float z = base.y + _foliage_random(used, p_cell.x, p_cell.y, i, 1) * cs;
			if (x > size.x || z > size.y) {
				continue;
			}
			const float h = data->get_height_at_position(Vector2(x, z));
			if (Math::is_nan(h) || h < min_height || h > max_height) {
				continue;
			}
			const Vector2 c = Vector2(x, z) / cell;
			const float dx = data->get_height_bilinear(c - Vector2(1, 0)) - data->get_height_bilinear(c + Vector2(1, 0));
			const float dz = data->get_height_bilinear(c - Vector2(0, 1)) - data->get_height_bilinear(c + Vector2(0, 1));
			const Vector3 n = Vector3(dx, 2.0f * cell, dz).normalized();
			if (n.y < slope_limit) {
				continue;
			}
			if (layer >= 0) {
				const Color s = data->get_splat(CLAMP((int)Math::round(c.x), 0, data->get_resolution() - 1), CLAMP((int)Math::round(c.y), 0, data->get_resolution() - 1));
				const float total = s.r + s.g + s.b + s.a;
				const float weight = total > 0.0f ? s[layer] / total : 0.0f;
				if (weight < min_layer_weight || _foliage_random(used, p_cell.x, p_cell.y, i, 2) > weight) {
					continue;
				}
			}
			const float scale = Math::lerp(scale_min, scale_max, _foliage_random(used, p_cell.x, p_cell.y, i, 3));
			const float yaw = random_yaw ? _foliage_random(used, p_cell.x, p_cell.y, i, 4) * Math::TAU : 0.0f;
			const Vector3 up = Vector3(0, 1, 0).lerp(n, align_to_normal).normalized();
			Vector3 fwd(Math::cos(yaw), 0.0f, Math::sin(yaw));
			Vector3 bx = (fwd - up * fwd.dot(up)).normalized();
			const Vector3 bz = bx.cross(up);
			bx *= scale;
			const Vector3 by = up * scale;
			const Vector3 bzs = bz * scale;
			float *o = w + count * 12;
			o[0] = bx.x;
			o[1] = by.x;
			o[2] = bzs.x;
			o[3] = x;
			o[4] = bx.y;
			o[5] = by.y;
			o[6] = bzs.y;
			o[7] = h;
			o[8] = bx.z;
			o[9] = by.z;
			o[10] = bzs.z;
			o[11] = z;
			const Vector3 pos(x, h, z);
			if (has_bounds) {
				bounds.expand_to(pos);
			} else {
				bounds = AABB(pos, Vector3());
				has_bounds = true;
			}
			count++;
		}
		buffer.resize(count * 12);
	}
	r_chunk.count = count;

	if (count == 0) {
		_free_chunk(r_chunk);
		return;
	}
	const RID scenario = get_world_3d()->get_scenario();
	if (!r_chunk.multimesh.is_valid()) {
		r_chunk.multimesh = rs->multimesh_create();
		r_chunk.instance = rs->instance_create2(r_chunk.multimesh, scenario);
		rs->instance_attach_object_instance_id(r_chunk.instance, get_instance_id());
		rs->instance_set_transform(r_chunk.instance, Transform3D(Basis(), terrain_origin));
	}
	rs->multimesh_allocate_data(r_chunk.multimesh, count, RSE::MULTIMESH_TRANSFORM_3D, false, false);
	rs->multimesh_set_mesh(r_chunk.multimesh, m->get_rid());
	rs->multimesh_set_buffer(r_chunk.multimesh, buffer);
	// Plants stand up to one mesh size above and around their root.
	const AABB mesh_box = m->get_aabb();
	const float grow = MAX(mesh_box.size.length(), 0.1f) * scale_max;
	rs->multimesh_set_custom_aabb(r_chunk.multimesh, bounds.grow(grow));
	rs->instance_geometry_set_material_override(r_chunk.instance, _get_material().is_valid() ? _get_material()->get_rid() : RID());
	rs->instance_geometry_set_cast_shadows_setting(r_chunk.instance, shadow_mode == SHADOWS_ON ? RSE::SHADOW_CASTING_SETTING_ON : RSE::SHADOW_CASTING_SETTING_OFF);
	rs->instance_geometry_set_visibility_range(r_chunk.instance, 0.0f, draw_distance + chunk_size, 0.0f, fade_margin, RSE::VISIBILITY_RANGE_FADE_SELF);
}

void BBTerrainFoliage::_update_chunks() {
	BBTerrain *terrain = _get_terrain();
	if (!terrain || !is_visible_in_tree() || terrain->get_data().is_null() || !terrain->get_data()->is_valid() || mesh.is_null()) {
		if (!chunks.is_empty()) {
			_free_chunks();
		}
		update_timer = 0.25f;
		return;
	}
	Ref<BBTerrainData> data = terrain->get_data();
	const Vector3 origin = terrain->get_global_position();
	const Vector3 focus = terrain->get_focus_position();
	const Vector2 f(focus.x - origin.x, focus.z - origin.z);
	const Vector2 size = data->get_size();
	const int max_cx = (int)Math::floor(size.x / chunk_size);
	const int max_cz = (int)Math::floor(size.y / chunk_size);
	const int cx0 = MAX(0, (int)Math::floor((f.x - draw_distance) / chunk_size));
	const int cx1 = MIN(max_cx, (int)Math::floor((f.x + draw_distance) / chunk_size));
	const int cz0 = MAX(0, (int)Math::floor((f.y - draw_distance) / chunk_size));
	const int cz1 = MIN(max_cz, (int)Math::floor((f.y + draw_distance) / chunk_size));

	for (KeyValue<Vector2i, Chunk> &kv : chunks) {
		kv.value.used = false;
	}
	struct Pending {
		Vector2i cell;
		float distance;
		int level;
	};
	Vector<Pending> pending;
	const bool use_far = far_mesh.is_valid();
	for (int cz = cz0; cz <= cz1; cz++) {
		for (int cx = cx0; cx <= cx1; cx++) {
			const Vector2 lo(cx * chunk_size, cz * chunk_size);
			const Vector2 hi = lo + Vector2(chunk_size, chunk_size);
			const Vector2 nearest(CLAMP(f.x, lo.x, hi.x), CLAMP(f.y, lo.y, hi.y));
			const float dist = nearest.distance_to(f);
			if (dist > draw_distance) {
				continue;
			}
			const Vector2i cell(cx, cz);
			int level = (use_far && dist >= near_distance) ? 1 : 0;
			Chunk *existing = chunks.getptr(cell);
			if (existing) {
				existing->used = true;
				// A little hysteresis, so a chunk on the border does not switch back and forth.
				if (use_far && existing->level == 0 && dist < near_distance + 8.0f) {
					level = 0;
				} else if (use_far && existing->level == 1 && dist > near_distance - 8.0f) {
					level = 1;
				}
				if (existing->level != level || (existing->dirty && change_timer <= 0.0f)) {
					pending.push_back({ cell, dist, level });
				}
			} else {
				pending.push_back({ cell, dist, level });
			}
		}
	}
	// Nearest first.
	struct PendingOrder {
		bool operator()(const Pending &a, const Pending &b) const { return a.distance < b.distance; }
	};
	pending.sort_custom<PendingOrder>();
	int built = 0;
	for (int i = 0; i < pending.size() && built < MAX(max_chunks_per_frame, 1); i++) {
		Chunk &chunk = chunks[pending[i].cell];
		chunk.used = true;
		_build_chunk(terrain, pending[i].cell, chunk, pending[i].level);
		built++;
	}
	Vector<Vector2i> remove;
	for (KeyValue<Vector2i, Chunk> &kv : chunks) {
		if (!kv.value.used) {
			remove.push_back(kv.key);
		}
	}
	for (const Vector2i &cell : remove) {
		_free_chunk(chunks[cell]);
		chunks.erase(cell);
	}
	// While chunks are waiting, continue next frame.
	update_timer = built < pending.size() ? 0.0f : 0.1f;
}

void BBTerrainFoliage::_push_wind_parameters() {
	if (wind_material.is_null()) {
		return;
	}
	wind_material->set_shader_parameter("albedo_texture", albedo_texture);
	wind_material->set_shader_parameter("albedo_color", albedo_color);
	wind_material->set_shader_parameter("alpha_scissor", alpha_scissor);
	wind_material->set_shader_parameter("wind_strength", wind_strength);
	wind_material->set_shader_parameter("wind_speed", wind_speed);
	wind_material->set_shader_parameter("wind_scale", wind_scale);
	wind_material->set_shader_parameter("wind_height", wind_height);
}

void BBTerrainFoliage::_apply_material() {
	if (wind_enabled && wind_material.is_null()) {
		wind_material.instantiate();
		wind_material->set_shader(_get_wind_shader());
	}
	_push_wind_parameters();
	_apply_geometry_settings();
}

void BBTerrainFoliage::_apply_geometry_settings() {
	RenderingServer *rs = RenderingServer::get_singleton();
	const Ref<Material> mat = _get_material();
	for (KeyValue<Vector2i, Chunk> &kv : chunks) {
		if (!kv.value.instance.is_valid()) {
			continue;
		}
		rs->instance_geometry_set_material_override(kv.value.instance, mat.is_valid() ? mat->get_rid() : RID());
		rs->instance_geometry_set_cast_shadows_setting(kv.value.instance, shadow_mode == SHADOWS_ON ? RSE::SHADOW_CASTING_SETTING_ON : RSE::SHADOW_CASTING_SETTING_OFF);
		rs->instance_geometry_set_visibility_range(kv.value.instance, 0.0f, draw_distance + chunk_size, 0.0f, fade_margin, RSE::VISIBILITY_RANGE_FADE_SELF);
	}
}

void BBTerrainFoliage::_settings_changed() {
	// Placement settings change what grows where: all chunks are built again, the old ones stay until the new ones are ready.
	_mark_all_dirty();
	update_configuration_warnings();
}

void BBTerrainFoliage::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			in_world = true;
			get_tree()->connect("node_added", callable_mp(this, &BBTerrainFoliage::_node_added));
			get_tree()->connect("node_removed", callable_mp(this, &BBTerrainFoliage::_node_removed));
			_update_state_map();
			_apply_material();
			set_process_internal(true);
			update_timer = 0.0f;
		} break;
		case NOTIFICATION_EXIT_TREE: {
			in_world = false;
			if (get_tree()->is_connected("node_added", callable_mp(this, &BBTerrainFoliage::_node_added))) {
				get_tree()->disconnect("node_added", callable_mp(this, &BBTerrainFoliage::_node_added));
				get_tree()->disconnect("node_removed", callable_mp(this, &BBTerrainFoliage::_node_removed));
			}
			state_map_id = ObjectID();
			set_process_internal(false);
			if (tracked_data.is_valid()) {
				tracked_data->disconnect_changed(callable_mp(this, &BBTerrainFoliage::_data_changed));
				tracked_data.unref();
			}
			_free_chunks();
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			BBTerrain *terrain = _get_terrain();
			Ref<BBTerrainData> data = terrain ? terrain->get_data() : Ref<BBTerrainData>();
			if (data != tracked_data) {
				if (tracked_data.is_valid()) {
					tracked_data->disconnect_changed(callable_mp(this, &BBTerrainFoliage::_data_changed));
				}
				tracked_data = data;
				if (tracked_data.is_valid()) {
					tracked_data->connect_changed(callable_mp(this, &BBTerrainFoliage::_data_changed));
				}
				_free_chunks();
				update_timer = 0.0f;
			}
			if (terrain && terrain->get_global_position() != terrain_origin) {
				terrain_origin = terrain->get_global_position();
				RenderingServer *rs = RenderingServer::get_singleton();
				for (KeyValue<Vector2i, Chunk> &kv : chunks) {
					if (kv.value.instance.is_valid()) {
						rs->instance_set_transform(kv.value.instance, Transform3D(Basis(), terrain_origin));
					}
				}
			}
			const float delta = get_process_delta_time();
			change_timer = MAX(change_timer - delta, 0.0f);
			update_timer -= delta;
			if (update_timer <= 0.0f) {
				_update_chunks();
			}
		} break;
	}
}

#define FOLIAGE_SETTER(m_name, m_type, m_var, m_expr) \
	void BBTerrainFoliage::m_name(m_type p_value) { \
		m_var = m_expr; \
		_settings_changed(); \
	}

void BBTerrainFoliage::set_terrain_path(const NodePath &p_path) {
	terrain_path = p_path;
	_settings_changed();
}

void BBTerrainFoliage::set_mesh(const Ref<Mesh> &p_mesh) {
	mesh = p_mesh;
	_settings_changed();
}

void BBTerrainFoliage::set_far_mesh(const Ref<Mesh> &p_mesh) {
	far_mesh = p_mesh;
	_settings_changed();
}

void BBTerrainFoliage::set_material_override(const Ref<Material> &p_material) {
	material_override = p_material;
	_apply_geometry_settings();
}

FOLIAGE_SETTER(set_density, float, density, CLAMP(p_value, 0.0f, 100.0f))
FOLIAGE_SETTER(set_far_density_factor, float, far_density_factor, CLAMP(p_value, 0.0f, 1.0f))
FOLIAGE_SETTER(set_layer, int, layer, CLAMP(p_value, -1, BBTerrain::LAYER_COUNT - 1))
FOLIAGE_SETTER(set_min_layer_weight, float, min_layer_weight, CLAMP(p_value, 0.0f, 1.0f))
FOLIAGE_SETTER(set_min_height, float, min_height, p_value)
FOLIAGE_SETTER(set_max_height, float, max_height, p_value)
FOLIAGE_SETTER(set_max_slope, float, max_slope, CLAMP(p_value, 0.0f, 90.0f))
FOLIAGE_SETTER(set_scale_min, float, scale_min, MAX(p_value, 0.01f))
FOLIAGE_SETTER(set_scale_max, float, scale_max, MAX(p_value, 0.01f))
FOLIAGE_SETTER(set_random_yaw, bool, random_yaw, p_value)
FOLIAGE_SETTER(set_align_to_normal, float, align_to_normal, CLAMP(p_value, 0.0f, 1.0f))
FOLIAGE_SETTER(set_seed, int, seed, p_value)

void BBTerrainFoliage::set_chunk_size(float p_size) {
	chunk_size = CLAMP(p_size, 4.0f, 256.0f);
	_free_chunks();
	update_timer = 0.0f;
}

void BBTerrainFoliage::set_near_distance(float p_distance) {
	near_distance = MAX(p_distance, 0.0f);
	_mark_all_dirty();
}

void BBTerrainFoliage::set_draw_distance(float p_distance) {
	draw_distance = MAX(p_distance, 1.0f);
	_apply_geometry_settings();
	update_timer = 0.0f;
}

void BBTerrainFoliage::set_fade_margin(float p_margin) {
	fade_margin = MAX(p_margin, 0.0f);
	_apply_geometry_settings();
}

void BBTerrainFoliage::set_shadow_mode(int p_mode) {
	shadow_mode = CLAMP(p_mode, 0, 1);
	_apply_geometry_settings();
}

void BBTerrainFoliage::set_max_chunks_per_frame(int p_count) {
	max_chunks_per_frame = CLAMP(p_count, 1, 64);
}

void BBTerrainFoliage::set_wind_enabled(bool p_enabled) {
	wind_enabled = p_enabled;
	_apply_material();
}

#define FOLIAGE_WIND_SETTER(m_name, m_type, m_var, m_expr) \
	void BBTerrainFoliage::m_name(m_type p_value) { \
		m_var = m_expr; \
		_push_wind_parameters(); \
	}

FOLIAGE_WIND_SETTER(set_wind_strength, float, wind_strength, MAX(p_value, 0.0f))
FOLIAGE_WIND_SETTER(set_wind_speed, float, wind_speed, MAX(p_value, 0.0f))
FOLIAGE_WIND_SETTER(set_wind_scale, float, wind_scale, MAX(p_value, 0.0f))
FOLIAGE_WIND_SETTER(set_wind_height, float, wind_height, MAX(p_value, 0.01f))
FOLIAGE_WIND_SETTER(set_alpha_scissor, float, alpha_scissor, CLAMP(p_value, 0.0f, 1.0f))

void BBTerrainFoliage::set_albedo_texture(const Ref<Texture2D> &p_texture) {
	albedo_texture = p_texture;
	_push_wind_parameters();
}

void BBTerrainFoliage::set_albedo_color(const Color &p_color) {
	albedo_color = p_color;
	_push_wind_parameters();
}

int BBTerrainFoliage::get_instance_count() const {
	int total = 0;
	for (const KeyValue<Vector2i, Chunk> &kv : chunks) {
		total += kv.value.count;
	}
	return total;
}

void BBTerrainFoliage::refresh() {
	_free_chunks();
	update_timer = 0.0f;
}

PackedStringArray BBTerrainFoliage::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	if (is_inside_tree() && !_get_terrain()) {
		warnings.push_back(RTR("A BBTerrainFoliage needs a BBTerrain as its parent or the path of one in Terrain Path."));
	}
	if (mesh.is_null()) {
		warnings.push_back(RTR("Assign a Mesh to grow."));
	}
	return warnings;
}

void BBTerrainFoliage::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_terrain_path", "path"), &BBTerrainFoliage::set_terrain_path);
	ClassDB::bind_method(D_METHOD("get_terrain_path"), &BBTerrainFoliage::get_terrain_path);
	ClassDB::bind_method(D_METHOD("set_mesh", "mesh"), &BBTerrainFoliage::set_mesh);
	ClassDB::bind_method(D_METHOD("get_mesh"), &BBTerrainFoliage::get_mesh);
	ClassDB::bind_method(D_METHOD("set_far_mesh", "mesh"), &BBTerrainFoliage::set_far_mesh);
	ClassDB::bind_method(D_METHOD("get_far_mesh"), &BBTerrainFoliage::get_far_mesh);
	ClassDB::bind_method(D_METHOD("set_material_override", "material"), &BBTerrainFoliage::set_material_override);
	ClassDB::bind_method(D_METHOD("get_material_override"), &BBTerrainFoliage::get_material_override);
	ClassDB::bind_method(D_METHOD("set_density", "density"), &BBTerrainFoliage::set_density);
	ClassDB::bind_method(D_METHOD("get_density"), &BBTerrainFoliage::get_density);
	ClassDB::bind_method(D_METHOD("set_far_density_factor", "factor"), &BBTerrainFoliage::set_far_density_factor);
	ClassDB::bind_method(D_METHOD("get_far_density_factor"), &BBTerrainFoliage::get_far_density_factor);
	ClassDB::bind_method(D_METHOD("set_layer", "layer"), &BBTerrainFoliage::set_layer);
	ClassDB::bind_method(D_METHOD("get_layer"), &BBTerrainFoliage::get_layer);
	ClassDB::bind_method(D_METHOD("set_min_layer_weight", "weight"), &BBTerrainFoliage::set_min_layer_weight);
	ClassDB::bind_method(D_METHOD("get_min_layer_weight"), &BBTerrainFoliage::get_min_layer_weight);
	ClassDB::bind_method(D_METHOD("set_min_height", "height"), &BBTerrainFoliage::set_min_height);
	ClassDB::bind_method(D_METHOD("get_min_height"), &BBTerrainFoliage::get_min_height);
	ClassDB::bind_method(D_METHOD("set_max_height", "height"), &BBTerrainFoliage::set_max_height);
	ClassDB::bind_method(D_METHOD("get_max_height"), &BBTerrainFoliage::get_max_height);
	ClassDB::bind_method(D_METHOD("set_max_slope", "degrees"), &BBTerrainFoliage::set_max_slope);
	ClassDB::bind_method(D_METHOD("get_max_slope"), &BBTerrainFoliage::get_max_slope);
	ClassDB::bind_method(D_METHOD("set_scale_min", "scale"), &BBTerrainFoliage::set_scale_min);
	ClassDB::bind_method(D_METHOD("get_scale_min"), &BBTerrainFoliage::get_scale_min);
	ClassDB::bind_method(D_METHOD("set_scale_max", "scale"), &BBTerrainFoliage::set_scale_max);
	ClassDB::bind_method(D_METHOD("get_scale_max"), &BBTerrainFoliage::get_scale_max);
	ClassDB::bind_method(D_METHOD("set_random_yaw", "enabled"), &BBTerrainFoliage::set_random_yaw);
	ClassDB::bind_method(D_METHOD("is_random_yaw"), &BBTerrainFoliage::is_random_yaw);
	ClassDB::bind_method(D_METHOD("set_align_to_normal", "amount"), &BBTerrainFoliage::set_align_to_normal);
	ClassDB::bind_method(D_METHOD("get_align_to_normal"), &BBTerrainFoliage::get_align_to_normal);
	ClassDB::bind_method(D_METHOD("set_chunk_size", "size"), &BBTerrainFoliage::set_chunk_size);
	ClassDB::bind_method(D_METHOD("get_chunk_size"), &BBTerrainFoliage::get_chunk_size);
	ClassDB::bind_method(D_METHOD("set_near_distance", "distance"), &BBTerrainFoliage::set_near_distance);
	ClassDB::bind_method(D_METHOD("get_near_distance"), &BBTerrainFoliage::get_near_distance);
	ClassDB::bind_method(D_METHOD("set_draw_distance", "distance"), &BBTerrainFoliage::set_draw_distance);
	ClassDB::bind_method(D_METHOD("get_draw_distance"), &BBTerrainFoliage::get_draw_distance);
	ClassDB::bind_method(D_METHOD("set_fade_margin", "margin"), &BBTerrainFoliage::set_fade_margin);
	ClassDB::bind_method(D_METHOD("get_fade_margin"), &BBTerrainFoliage::get_fade_margin);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &BBTerrainFoliage::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &BBTerrainFoliage::get_seed);
	ClassDB::bind_method(D_METHOD("set_shadow_mode", "mode"), &BBTerrainFoliage::set_shadow_mode);
	ClassDB::bind_method(D_METHOD("get_shadow_mode"), &BBTerrainFoliage::get_shadow_mode);
	ClassDB::bind_method(D_METHOD("set_max_chunks_per_frame", "count"), &BBTerrainFoliage::set_max_chunks_per_frame);
	ClassDB::bind_method(D_METHOD("get_max_chunks_per_frame"), &BBTerrainFoliage::get_max_chunks_per_frame);

	ClassDB::bind_method(D_METHOD("set_use_surface_state", "use"), &BBTerrainFoliage::set_use_surface_state);
	ClassDB::bind_method(D_METHOD("is_using_surface_state"), &BBTerrainFoliage::is_using_surface_state);
	ClassDB::bind_method(D_METHOD("set_wind_enabled", "enabled"), &BBTerrainFoliage::set_wind_enabled);
	ClassDB::bind_method(D_METHOD("is_wind_enabled"), &BBTerrainFoliage::is_wind_enabled);
	ClassDB::bind_method(D_METHOD("set_wind_strength", "strength"), &BBTerrainFoliage::set_wind_strength);
	ClassDB::bind_method(D_METHOD("get_wind_strength"), &BBTerrainFoliage::get_wind_strength);
	ClassDB::bind_method(D_METHOD("set_wind_speed", "speed"), &BBTerrainFoliage::set_wind_speed);
	ClassDB::bind_method(D_METHOD("get_wind_speed"), &BBTerrainFoliage::get_wind_speed);
	ClassDB::bind_method(D_METHOD("set_wind_scale", "scale"), &BBTerrainFoliage::set_wind_scale);
	ClassDB::bind_method(D_METHOD("get_wind_scale"), &BBTerrainFoliage::get_wind_scale);
	ClassDB::bind_method(D_METHOD("set_wind_height", "height"), &BBTerrainFoliage::set_wind_height);
	ClassDB::bind_method(D_METHOD("get_wind_height"), &BBTerrainFoliage::get_wind_height);
	ClassDB::bind_method(D_METHOD("set_albedo_texture", "texture"), &BBTerrainFoliage::set_albedo_texture);
	ClassDB::bind_method(D_METHOD("get_albedo_texture"), &BBTerrainFoliage::get_albedo_texture);
	ClassDB::bind_method(D_METHOD("set_albedo_color", "color"), &BBTerrainFoliage::set_albedo_color);
	ClassDB::bind_method(D_METHOD("get_albedo_color"), &BBTerrainFoliage::get_albedo_color);
	ClassDB::bind_method(D_METHOD("set_alpha_scissor", "threshold"), &BBTerrainFoliage::set_alpha_scissor);
	ClassDB::bind_method(D_METHOD("get_alpha_scissor"), &BBTerrainFoliage::get_alpha_scissor);

	ClassDB::bind_method(D_METHOD("get_instance_count"), &BBTerrainFoliage::get_instance_count);
	ClassDB::bind_method(D_METHOD("get_chunk_count"), &BBTerrainFoliage::get_chunk_count);
	ClassDB::bind_method(D_METHOD("refresh"), &BBTerrainFoliage::refresh);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "terrain_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "BBTerrain"), "set_terrain_path", "get_terrain_path");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), "set_mesh", "get_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "far_mesh", PROPERTY_HINT_RESOURCE_TYPE, "Mesh"), "set_far_mesh", "get_far_mesh");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "material_override", PROPERTY_HINT_RESOURCE_TYPE, "BaseMaterial3D,ShaderMaterial"), "set_material_override", "get_material_override");

	ADD_GROUP("Placement", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "density", PROPERTY_HINT_RANGE, "0,20,0.001,or_greater,suffix:/m²"), "set_density", "get_density");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "layer", PROPERTY_HINT_RANGE, "-1,3,1"), "set_layer", "get_layer");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_layer_weight", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_min_layer_weight", "get_min_layer_weight");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_height", PROPERTY_HINT_NONE, "suffix:m"), "set_min_height", "get_min_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_height", PROPERTY_HINT_NONE, "suffix:m"), "set_max_height", "get_max_height");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_slope", PROPERTY_HINT_RANGE, "0,90,0.1,suffix:°"), "set_max_slope", "get_max_slope");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_min", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_scale_min", "get_scale_min");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale_max", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_scale_max", "get_scale_max");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "random_yaw"), "set_random_yaw", "is_random_yaw");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "align_to_normal", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_align_to_normal", "get_align_to_normal");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");

	ADD_GROUP("Distance", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "chunk_size", PROPERTY_HINT_RANGE, "4,256,1,suffix:m"), "set_chunk_size", "get_chunk_size");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "near_distance", PROPERTY_HINT_RANGE, "0,2000,1,or_greater,suffix:m"), "set_near_distance", "get_near_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "draw_distance", PROPERTY_HINT_RANGE, "1,5000,1,or_greater,suffix:m"), "set_draw_distance", "get_draw_distance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fade_margin", PROPERTY_HINT_RANGE, "0,100,0.5,or_greater,suffix:m"), "set_fade_margin", "get_fade_margin");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "far_density_factor", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_far_density_factor", "get_far_density_factor");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_chunks_per_frame", PROPERTY_HINT_RANGE, "1,64,1"), "set_max_chunks_per_frame", "get_max_chunks_per_frame");

	ADD_GROUP("Rendering", "");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "shadow_mode", PROPERTY_HINT_ENUM, "Off,On"), "set_shadow_mode", "get_shadow_mode");

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_surface_state"), "set_use_surface_state", "is_using_surface_state");
	ADD_GROUP("Wind", "wind_");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "wind_enabled"), "set_wind_enabled", "is_wind_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_strength", PROPERTY_HINT_RANGE, "0,5,0.01,or_greater,suffix:m"), "set_wind_strength", "get_wind_strength");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_speed", PROPERTY_HINT_RANGE, "0,10,0.01,or_greater"), "set_wind_speed", "get_wind_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_scale", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_wind_scale", "get_wind_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wind_height", PROPERTY_HINT_RANGE, "0.01,20,0.01,or_greater,suffix:m"), "set_wind_height", "get_wind_height");

	ADD_GROUP("Wind Material", "");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "albedo_texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D"), "set_albedo_texture", "get_albedo_texture");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "albedo_color"), "set_albedo_color", "get_albedo_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "alpha_scissor", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_alpha_scissor", "get_alpha_scissor");

	BIND_ENUM_CONSTANT(SHADOWS_OFF);
	BIND_ENUM_CONSTANT(SHADOWS_ON);
}

BBTerrainFoliage::BBTerrainFoliage() {
}

BBTerrainFoliage::~BBTerrainFoliage() {
	_free_chunks();
}
