/**************************************************************************/
/*  surface_weather.cpp                                                   */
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

#include "surface_weather.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/multimesh_instance_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/scene_tree.h"

#include "modules/modules_enabled.gen.h" // For MODULE_SURFACE_STATE_ENABLED.

#ifdef MODULE_SURFACE_STATE_ENABLED
#include "modules/surface_state/surface_state_map.h"
#endif

Ref<Shader> SurfaceWeather::shader;
Ref<Shader> SurfaceWeather::shader_state;

static const char *WEATHER_SHADER_CODE = R"(
// Godot-Noa: overlay shader of SurfaceWeather (wet surfaces, puddles with ripples, snow cover).
shader_type spatial;
render_mode blend_mix, depth_draw_never, cull_back, diffuse_burley, specular_schlick_ggx;

uniform float wetness = 0.0;
uniform float snow = 0.0;
uniform float puddles = 0.5;
uniform float ripples = 1.0;
uniform float wet_darkening = 0.7;
uniform vec3 snow_color : source_color = vec3(0.93, 0.95, 1.0);
uniform float snow_roughness = 0.75;
uniform float noise_scale = 0.35;
//@state_declarations

float hash13(vec3 p) {
	p = fract(p * 0.1031);
	p += dot(p, p.zyx + 31.32);
	return fract((p.x + p.y) * p.z);
}

float value_noise(vec3 p) {
	vec3 i = floor(p);
	vec3 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = hash13(i);
	float b = hash13(i + vec3(1.0, 0.0, 0.0));
	float c = hash13(i + vec3(0.0, 1.0, 0.0));
	float d = hash13(i + vec3(1.0, 1.0, 0.0));
	float e = hash13(i + vec3(0.0, 0.0, 1.0));
	float g = hash13(i + vec3(1.0, 0.0, 1.0));
	float h = hash13(i + vec3(0.0, 1.0, 1.0));
	float k = hash13(i + vec3(1.0, 1.0, 1.0));
	return mix(mix(mix(a, b, f.x), mix(c, d, f.x), f.y), mix(mix(e, g, f.x), mix(h, k, f.x), f.y), f.z);
}

float fbm(vec3 p) {
	float sum = 0.0;
	float amp = 0.5;
	for (int i = 0; i < 4; i++) {
		sum += amp * value_noise(p);
		p = p * 2.03 + vec3(11.7);
		amp *= 0.5;
	}
	return sum / 0.9375;
}

// Height of the water surface from rain drops: expanding rings in a grid of cells.
float ripple_height(vec2 p) {
	vec2 q = p * 1.6;
	vec2 cell = floor(q);
	vec2 f = fract(q);
	float h = 0.0;
	for (int j = -1; j <= 1; j++) {
		for (int i = -1; i <= 1; i++) {
			vec2 offset = vec2(float(i), float(j));
			vec2 c = cell + offset;
			float r1 = hash13(vec3(c, 1.0));
			float r2 = hash13(vec3(c, 2.0));
			float r3 = hash13(vec3(c, 3.0));
			float active_drop = step(hash13(vec3(c, 4.0)), 0.4);
			float phase = fract(TIME * 0.7 + r3);
			float d = length(f - (offset + vec2(0.2 + 0.6 * r1, 0.2 + 0.6 * r2)));
			float x = d - phase * 0.55;
			h += active_drop * exp(-x * x * 260.0) * sin(x * 44.0) * (1.0 - phase) * (1.0 - phase) * 0.012;
		}
	}
	return h;
}

void vertex() {
	// A tiny push along the normal keeps the overlay in front of the surface it covers.
	VERTEX += NORMAL * 0.0015;
}

void fragment() {
	vec3 wp = (INV_VIEW_MATRIX * vec4(VERTEX, 1.0)).xyz;
	vec3 wn = normalize((INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz);
	float up = wn.y;
	float n_large = fbm(wp * noise_scale);
	float n_fine = fbm(wp * 3.0);
//@state_sample

	float snow_mask = 0.0;
	if (snow > 0.001) {
		float t = (up - (1.0 - snow * 1.15)) * 6.0 + (n_large - 0.5) * 2.0 * snow + (n_fine - 0.5) * 0.4;
		float patches = smoothstep(0.0, 1.0, snow * 1.6 + (n_large - 0.5) * 1.4 - 0.15);
		snow_mask = clamp(t, 0.0, 1.0) * patches;
	}

//@state_snow
	float wet = wetness * (0.65 + 0.35 * smoothstep(-0.3, 0.8, up)) * (0.85 + 0.15 * n_fine);
//@state_wet
	float puddle = 0.0;
	if (wetness > 0.35 && puddles > 0.0) {
		float pn = fbm(vec3(wp.x, 0.0, wp.z) * 0.22 + vec3(5.0));
		float threshold = 0.62 - (wetness - 0.35) * puddles * 0.5;
		puddle = smoothstep(threshold, threshold + 0.06, pn) * smoothstep(0.9, 0.98, up);
	}
	puddle *= 1.0 - snow_mask;
//@state_puddle

	if (puddle > 0.01 && ripples > 0.0) {
		vec2 p = wp.xz;
		float e = 0.01;
		vec2 grad = vec2(ripple_height(p + vec2(e, 0.0)) - ripple_height(p - vec2(e, 0.0)), ripple_height(p + vec2(0.0, e)) - ripple_height(p - vec2(0.0, e))) / (2.0 * e);
		vec3 offset_world = vec3(-grad.x, 0.0, -grad.y) * ripples * puddle * 3.0;
		NORMAL = normalize(NORMAL + (VIEW_MATRIX * vec4(offset_world, 0.0)).xyz);
	}

	float wet_alpha = clamp(wet * wet_darkening + puddle * 0.85, 0.0, 0.95) * (1.0 - snow_mask);
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	// Compatibility blends in sRGB: a dark layer of alpha a would keep (1 - a)^2.2 of the ground instead of (1 - a). Bring the alpha into linear terms.
	wet_alpha = 1.0 - pow(1.0 - wet_alpha, 1.0 / 2.2);
#endif
	ALBEDO = mix(vec3(0.02), snow_color * (0.96 + 0.04 * n_fine), snow_mask);
	ALPHA = max(wet_alpha, snow_mask * 0.98);
	ROUGHNESS = mix(mix(0.45, 0.03, puddle), snow_roughness, snow_mask);
	SPECULAR = mix(mix(0.3, 0.6, puddle), 0.4, snow_mask);
	METALLIC = 0.0;
//@state_final
}
)";

// Godot-Noa: the same shader, plus what a SurfaceStateMap knows about the ground (rain wetness, standing water, mud,
// prints). It is only used while such a node is in the tree; the code above is used otherwise.
static const char *STATE_SAMPLE_CODE = R"(
	SurfaceState st = sample_surface_state(wp);
	float sw = st.weight;
)";

static const char *STATE_SNOW_CODE = R"(
	// A print pushes the snow down: the ground shows where the print is deeper than the snow was.
	float snow_left = max(st.snow + min(st.displacement, 0.0), 0.0);
	snow_mask = max(snow_mask, sw * smoothstep(0.003, 0.03, snow_left));
	snow_mask *= 1.0 - 0.25 * sw * st.compaction;
)";

static const char *STATE_WET_CODE = R"(
	wet = max(wet, surface_state_wetness(st));
)";

static const char *STATE_PUDDLE_CODE = R"(
	puddle = max(puddle, sw * smoothstep(0.0005, 0.004, st.water) * smoothstep(0.9, 0.98, up) * (1.0 - snow_mask));
)";

static const char *STATE_FINAL_CODE = R"(
	float mud = sw * st.mud * (1.0 - snow_mask);
	float trodden = sw * st.compaction;
	float dent = sw * smoothstep(0.0005, 0.01, -st.displacement);
	ALBEDO = mix(ALBEDO, vec3(0.09, 0.065, 0.04), mud);
	ROUGHNESS = mix(ROUGHNESS, 0.35, mud * 0.6);
	ALPHA = max(ALPHA, clamp(mud * 0.85 + trodden * 0.2 + dent * 0.35, 0.0, 0.95) * (1.0 - snow_mask));
	NORMAL = surface_state_normal(NORMAL, wp, st, VIEW_MATRIX);
)";

String SurfaceWeather::_build_state_shader_code() {
	String code = WEATHER_SHADER_CODE;
#ifdef MODULE_SURFACE_STATE_ENABLED
	code = code.replace("//@state_declarations", SurfaceStateMap::get_shader_include_code());
	code = code.replace("//@state_sample", STATE_SAMPLE_CODE);
	code = code.replace("//@state_snow", STATE_SNOW_CODE);
	code = code.replace("//@state_wet", STATE_WET_CODE);
	code = code.replace("//@state_puddle", STATE_PUDDLE_CODE);
	code = code.replace("//@state_final", STATE_FINAL_CODE);
#endif
	return code;
}

void SurfaceWeather::cleanup_shader() {
	shader.unref();
	shader_state.unref();
}

Ref<Shader> SurfaceWeather::_get_shader() {
	if (state_map_id.is_valid()) {
		if (shader_state.is_null()) {
			shader_state.instantiate();
			shader_state->set_code(_build_state_shader_code());
		}
		return shader_state;
	}
	if (shader.is_null()) {
		shader.instantiate();
		shader->set_code(WEATHER_SHADER_CODE);
	}
	return shader;
}

void SurfaceWeather::_update_state_map() {
#ifdef MODULE_SURFACE_STATE_ENABLED
	ObjectID found;
	if (use_surface_state && is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		const Vector<Node *> maps = get_tree()->get_nodes_in_group("surface_state_map");
		for (int i = 0; i < maps.size(); i++) {
			SurfaceStateMap *m = Object::cast_to<SurfaceStateMap>(maps[i]);
			if (m && m->is_enabled() && m->is_inside_tree()) {
				found = m->get_instance_id();
				break;
			}
		}
	}
	if (found == state_map_id) {
		return;
	}
	state_map_id = found;
	if (material.is_valid()) {
		material->set_shader(_get_shader());
		_push_parameters();
	}
	_sync_rain();
	_update_active();
#endif
}

void SurfaceWeather::_sync_rain() {
#ifdef MODULE_SURFACE_STATE_ENABLED
	// A rain of 0 never overrides a rain the developer set on the map directly.
	SurfaceStateMap *m = state_map_id.is_valid() ? Object::cast_to<SurfaceStateMap>(ObjectDB::get_instance(state_map_id)) : nullptr;
	if (m && (rain > 0.0f || rain_sent)) {
		m->set_rain(rain);
		rain_sent = rain > 0.0f;
	}
	if (m && (snowfall > 0.0f || snowfall_sent)) {
		m->set_snowfall(snowfall);
		snowfall_sent = snowfall > 0.0f;
	}
	if (m && temperature_sent) {
		m->set_temperature(temperature);
	}
#endif
}

void SurfaceWeather::_ensure_material() {
	if (material.is_valid()) {
		return;
	}
	material.instantiate();
	material->set_shader(_get_shader());
	// Drawn after the overlays of the developer (for example a SurfaceLayerMaterial), so the weather lies on top of them.
	material->set_render_priority(1);
	_push_parameters();
}

void SurfaceWeather::set_clouds(const Ref<Resource> &p_clouds) {
	if (p_clouds.is_valid() && !ClassDB::is_parent_class(p_clouds->get_class_name(), "CloudLayer")) {
		WARN_PRINT("SurfaceWeather.clouds expects a CloudLayer resource.");
		return;
	}
	clouds = p_clouds;
	_push_parameters();
}

Ref<Resource> SurfaceWeather::get_clouds() const {
	return clouds;
}

void SurfaceWeather::_push_parameters() {
	if (clouds.is_valid()) {
		// Rain and snow come with clouds: the layer gets denser and covers more of the sky as the weather turns.
		clouds->set("weather_boost", CLAMP(MAX(wetness, snow), 0.0f, 1.0f));
	}
	_push_material_parameters();
}

void SurfaceWeather::_push_material_parameters() {
	if (material.is_null()) {
		return;
	}
	material->set_shader_parameter("wetness", wetness);
	material->set_shader_parameter("snow", snow);
	material->set_shader_parameter("puddles", puddles);
	material->set_shader_parameter("ripples", ripples);
	material->set_shader_parameter("wet_darkening", wet_darkening);
	material->set_shader_parameter("snow_color", snow_color);
	material->set_shader_parameter("snow_roughness", snow_roughness);
	material->set_shader_parameter("noise_scale", noise_scale);
}

bool SurfaceWeather::_is_target_node(Node *p_node) const {
	if (!Object::cast_to<MeshInstance3D>(p_node) && !Object::cast_to<MultiMeshInstance3D>(p_node)) {
		return false;
	}
	Node *root = const_cast<SurfaceWeather *>(this)->get_node_or_null(target);
	if (!root || (p_node != root && !root->is_ancestor_of(p_node))) {
		return false;
	}
	return !p_node->is_in_group(exempt_group);
}

// Copies of every material of an overlay chain, linked in the same order, with the weather as the last pass.
Ref<Material> SurfaceWeather::_build_chain_copy(const Ref<Material> &p_original) {
	Ref<Material> head;
	Ref<Material> previous;
	Ref<Material> current = p_original;
	for (int guard = 0; current.is_valid() && current != material && guard < 16; guard++) {
		Ref<Material> dup = current->duplicate();
		ERR_BREAK(dup.is_null());
		dup->set_next_pass(Ref<Material>());
		if (previous.is_valid()) {
			previous->set_next_pass(dup);
		} else {
			head = dup;
		}
		previous = dup;
		current = current->get_next_pass();
	}
	if (previous.is_valid()) {
		previous->set_next_pass(material);
	}
	return head;
}

// The developer changed a material of the original chain: copy the values into the private copies.
void SurfaceWeather::_original_changed(ObjectID p_original_id) {
	ChainCopy *entry = chain_copies.getptr(p_original_id);
	if (!entry) {
		return;
	}
	Ref<Material> from = entry->original;
	Ref<Material> to = entry->copy;
	for (int guard = 0; from.is_valid() && from != material && to.is_valid() && to != material && guard < 16; guard++) {
		if (from->get_class() != to->get_class()) {
			// The structure of the chain changed: build the copy again and hand it to the meshes.
			Ref<Material> old_copy = entry->copy;
			entry->copy = _build_chain_copy(entry->original);
			for (const KeyValue<ObjectID, ObjectID> &kv : chained) {
				GeometryInstance3D *gi = Object::cast_to<GeometryInstance3D>(ObjectDB::get_instance(kv.key));
				if (kv.value == p_original_id && gi && gi->get_material_overlay() == old_copy) {
					gi->set_material_overlay(entry->copy);
				}
			}
			return;
		}
		List<PropertyInfo> props;
		from->get_property_list(&props);
		for (const PropertyInfo &pi : props) {
			if (!(pi.usage & PROPERTY_USAGE_STORAGE) || pi.name == "next_pass" || pi.name == "resource_path" || pi.name == "resource_name" || pi.name == "resource_local_to_scene" || pi.name == "script") {
				continue;
			}
			const Variant value = from->get(pi.name);
			if (to->get(pi.name) != value) {
				to->set(pi.name, value);
			}
		}
		from = from->get_next_pass();
		to = to->get_next_pass();
	}
}

void SurfaceWeather::_set_overlay(Node *p_node, bool p_on) {
	GeometryInstance3D *gi = Object::cast_to<GeometryInstance3D>(p_node);
	if (!gi) {
		return;
	}
	const ObjectID node_id = gi->get_instance_id();
	if (p_on) {
		if (chained.has(node_id)) {
			return;
		}
		Ref<Material> overlay = gi->get_material_overlay();
		if (overlay.is_null()) {
			gi->set_material_overlay(material);
			return;
		}
		if (overlay == material) {
			return;
		}
		// The developer set an overlay of their own (for example a SurfaceLayerMaterial). It may be shared with meshes
		// outside of the target, so it is not touched: this mesh gets a private copy of the chain with the weather as its last pass.
		const ObjectID original_id = overlay->get_instance_id();
		ChainCopy &entry = chain_copies[original_id];
		if (entry.copy.is_null()) {
			entry.original = overlay;
			entry.copy = _build_chain_copy(overlay);
			// Follow changes the developer makes to the original while the weather runs.
			Ref<Material> m = overlay;
			for (int guard = 0; m.is_valid() && m != material && guard < 16; guard++) {
				m->connect_changed(callable_mp(this, &SurfaceWeather::_original_changed).bind(original_id));
				m = m->get_next_pass();
			}
		}
		entry.refs++;
		set_process_internal(true);
		chained[node_id] = original_id;
		gi->set_material_overlay(entry.copy);
	} else if (chained.has(node_id)) {
		const ObjectID original_id = chained[node_id];
		chained.erase(node_id);
		ChainCopy *entry = chain_copies.getptr(original_id);
		if (entry) {
			// Give the mesh its own overlay back, unless the developer replaced it in the meantime.
			if (gi->get_material_overlay() == entry->copy) {
				gi->set_material_overlay(entry->original);
			}
			entry->refs--;
			if (entry->refs <= 0) {
				Ref<Material> m = entry->original;
				const Callable cb = callable_mp(this, &SurfaceWeather::_original_changed).bind(original_id);
				for (int guard = 0; m.is_valid() && m != material && guard < 16; guard++) {
					if (m->is_connected(CoreStringName(changed), cb)) {
						m->disconnect_changed(cb);
					}
					m = m->get_next_pass();
				}
				chain_copies.erase(original_id);
			}
		}
	} else if (gi->get_material_overlay() == material) {
		gi->set_material_overlay(Ref<Material>());
	}
}

void SurfaceWeather::_track(Node *p_node) {
	if (!_is_target_node(p_node) || tracked.has(p_node->get_instance_id())) {
		return;
	}
	tracked.insert(p_node->get_instance_id());
	if (overlay_active) {
		_set_overlay(p_node, true);
	}
}

void SurfaceWeather::_track_subtree(Node *p_node) {
	_track(p_node);
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_track_subtree(p_node->get_child(i));
	}
}

void SurfaceWeather::_untrack_all() {
	for (const ObjectID &id : tracked) {
		_set_overlay(Object::cast_to<Node>(ObjectDB::get_instance(id)), false);
	}
	tracked.clear();
	overlay_active = false;
}

void SurfaceWeather::_update_active() {
	// A dry sky costs nothing: without wetness and snow the overlay is taken off the meshes. With a SurfaceStateMap it stays
	// on, because prints and mud show in dry weather too.
	const bool should_be_active = enabled && is_inside_tree() && (wetness > 0.001f || snow > 0.001f || state_map_id.is_valid());
	if (should_be_active == overlay_active) {
		return;
	}
	overlay_active = should_be_active;
	if (overlay_active) {
		_ensure_material();
	}
	for (const ObjectID &id : tracked) {
		Node *n = Object::cast_to<Node>(ObjectDB::get_instance(id));
		if (n) {
			_set_overlay(n, overlay_active);
		}
	}
}

void SurfaceWeather::_node_added(Node *p_node) {
	_track(p_node);
	if (p_node->is_in_group("surface_state_map") || p_node->is_class("SurfaceStateMap")) {
		_update_state_map();
	}
}

void SurfaceWeather::_node_removed(Node *p_node) {
	if (state_map_id.is_valid() && p_node->get_instance_id() == state_map_id) {
		state_map_id = ObjectID();
		rain_sent = false;
		if (material.is_valid()) {
			material->set_shader(_get_shader());
			_push_parameters();
		}
		_update_active();
	}
	if (tracked.has(p_node->get_instance_id())) {
		_set_overlay(p_node, false);
	}
	tracked.erase(p_node->get_instance_id());
}

void SurfaceWeather::refresh() {
	if (!is_inside_tree() || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	Node *root = get_node_or_null(target);
	if (root && enabled) {
		_track_subtree(root);
	}
	_update_state_map();
	_update_active();
}

void SurfaceWeather::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			// Not in the editor: the overlay would be saved into the scene.
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			get_tree()->connect("node_added", callable_mp(this, &SurfaceWeather::_node_added));
			get_tree()->connect("node_removed", callable_mp(this, &SurfaceWeather::_node_removed));
			if (is_ready()) {
				// Added to the tree again after remove_child(): the first entry is covered by NOTIFICATION_READY, this one is not.
				refresh();
			}
		} break;
		case NOTIFICATION_READY: {
			refresh();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				return;
			}
			_untrack_all();
			if (get_tree()->is_connected("node_added", callable_mp(this, &SurfaceWeather::_node_added))) {
				get_tree()->disconnect("node_added", callable_mp(this, &SurfaceWeather::_node_added));
				get_tree()->disconnect("node_removed", callable_mp(this, &SurfaceWeather::_node_removed));
			}
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (transitioning) {
				transition_time += get_process_delta_time();
				const float t = transition_duration > 0.0f ? CLAMP(transition_time / transition_duration, 0.0f, 1.0f) : 1.0f;
				wetness = Math::lerp(from_wetness, to_wetness, t);
				snow = Math::lerp(from_snow, to_snow, t);
				_push_parameters();
				_update_active();
				if (t >= 1.0f) {
					transitioning = false;
				}
			}
			// Parameters of a material (albedo, uniforms) do not emit "changed", so the private copies are compared here.
			if (!chain_copies.is_empty()) {
				LocalVector<ObjectID> keys;
				for (const KeyValue<ObjectID, ChainCopy> &kv : chain_copies) {
					keys.push_back(kv.key);
				}
				for (const ObjectID &id : keys) {
					_original_changed(id);
				}
			}
			if (!transitioning && chain_copies.is_empty()) {
				set_process_internal(false);
			}
		} break;
	}
}

void SurfaceWeather::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		if (enabled) {
			refresh();
		} else {
			_update_active();
		}
	}
}

bool SurfaceWeather::is_enabled() const {
	return enabled;
}

void SurfaceWeather::set_target(const NodePath &p_target) {
	target = p_target;
	if (is_inside_tree() && !Engine::get_singleton()->is_editor_hint()) {
		_untrack_all();
		refresh();
	}
}

NodePath SurfaceWeather::get_target() const {
	return target;
}

void SurfaceWeather::set_exempt_group(const StringName &p_group) {
	exempt_group = p_group;
}

StringName SurfaceWeather::get_exempt_group() const {
	return exempt_group;
}

#define WEATHER_SETTER(m_name, m_type, m_expr, m_update) \
	void SurfaceWeather::set_##m_name(m_type p_value) { \
		m_name = m_expr; \
		_push_parameters(); \
		m_update; \
	} \
	m_type SurfaceWeather::get_##m_name() const { \
		return m_name; \
	}

void SurfaceWeather::set_use_surface_state(bool p_use) {
	use_surface_state = p_use;
	_update_state_map();
}

bool SurfaceWeather::is_using_surface_state() const {
	return use_surface_state;
}

void SurfaceWeather::set_rain(float p_rain) {
	rain = CLAMP(p_rain, 0.0f, 1.0f);
	_sync_rain();
}

float SurfaceWeather::get_rain() const {
	return rain;
}

void SurfaceWeather::set_snowfall(float p_snowfall) {
	snowfall = CLAMP(p_snowfall, 0.0f, 1.0f);
	_sync_rain();
}

float SurfaceWeather::get_snowfall() const {
	return snowfall;
}

void SurfaceWeather::set_temperature(float p_temperature) {
	temperature = CLAMP(p_temperature, -60.0f, 60.0f);
	temperature_sent = true; // From the first call on the map follows this node.
	_sync_rain();
}

float SurfaceWeather::get_temperature() const {
	return temperature;
}

WEATHER_SETTER(wetness, float, CLAMP(p_value, 0.0f, 1.0f), _update_active())
WEATHER_SETTER(snow, float, CLAMP(p_value, 0.0f, 1.0f), _update_active())
WEATHER_SETTER(puddles, float, CLAMP(p_value, 0.0f, 1.0f), (void)0)
WEATHER_SETTER(ripples, float, MAX(p_value, 0.0f), (void)0)
WEATHER_SETTER(wet_darkening, float, CLAMP(p_value, 0.0f, 1.0f), (void)0)
WEATHER_SETTER(snow_roughness, float, CLAMP(p_value, 0.0f, 1.0f), (void)0)
WEATHER_SETTER(noise_scale, float, MAX(p_value, 0.001f), (void)0)

void SurfaceWeather::set_snow_color(const Color &p_color) {
	snow_color = p_color;
	_push_parameters();
}

Color SurfaceWeather::get_snow_color() const {
	return snow_color;
}

void SurfaceWeather::transition_to(float p_wetness, float p_snow, float p_duration) {
	from_wetness = wetness;
	from_snow = snow;
	to_wetness = CLAMP(p_wetness, 0.0f, 1.0f);
	to_snow = CLAMP(p_snow, 0.0f, 1.0f);
	transition_duration = MAX(p_duration, 0.0f);
	transition_time = 0.0f;
	if (transition_duration <= 0.0f) {
		wetness = to_wetness;
		snow = to_snow;
		_push_parameters();
		_update_active();
		return;
	}
	transitioning = true;
	set_process_internal(true);
}

void SurfaceWeather::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &SurfaceWeather::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &SurfaceWeather::is_enabled);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &SurfaceWeather::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &SurfaceWeather::get_target);
	ClassDB::bind_method(D_METHOD("set_exempt_group", "group"), &SurfaceWeather::set_exempt_group);
	ClassDB::bind_method(D_METHOD("get_exempt_group"), &SurfaceWeather::get_exempt_group);
	ClassDB::bind_method(D_METHOD("set_clouds", "clouds"), &SurfaceWeather::set_clouds);
	ClassDB::bind_method(D_METHOD("get_clouds"), &SurfaceWeather::get_clouds);
	ClassDB::bind_method(D_METHOD("set_wetness", "wetness"), &SurfaceWeather::set_wetness);
	ClassDB::bind_method(D_METHOD("get_wetness"), &SurfaceWeather::get_wetness);
	ClassDB::bind_method(D_METHOD("set_snow", "snow"), &SurfaceWeather::set_snow);
	ClassDB::bind_method(D_METHOD("get_snow"), &SurfaceWeather::get_snow);
	ClassDB::bind_method(D_METHOD("set_puddles", "puddles"), &SurfaceWeather::set_puddles);
	ClassDB::bind_method(D_METHOD("get_puddles"), &SurfaceWeather::get_puddles);
	ClassDB::bind_method(D_METHOD("set_ripples", "ripples"), &SurfaceWeather::set_ripples);
	ClassDB::bind_method(D_METHOD("get_ripples"), &SurfaceWeather::get_ripples);
	ClassDB::bind_method(D_METHOD("set_wet_darkening", "darkening"), &SurfaceWeather::set_wet_darkening);
	ClassDB::bind_method(D_METHOD("get_wet_darkening"), &SurfaceWeather::get_wet_darkening);
	ClassDB::bind_method(D_METHOD("set_snow_color", "color"), &SurfaceWeather::set_snow_color);
	ClassDB::bind_method(D_METHOD("get_snow_color"), &SurfaceWeather::get_snow_color);
	ClassDB::bind_method(D_METHOD("set_snow_roughness", "roughness"), &SurfaceWeather::set_snow_roughness);
	ClassDB::bind_method(D_METHOD("get_snow_roughness"), &SurfaceWeather::get_snow_roughness);
	ClassDB::bind_method(D_METHOD("set_use_surface_state", "use"), &SurfaceWeather::set_use_surface_state);
	ClassDB::bind_method(D_METHOD("is_using_surface_state"), &SurfaceWeather::is_using_surface_state);
	ClassDB::bind_method(D_METHOD("set_rain", "rain"), &SurfaceWeather::set_rain);
	ClassDB::bind_method(D_METHOD("get_rain"), &SurfaceWeather::get_rain);
	ClassDB::bind_method(D_METHOD("set_snowfall", "snowfall"), &SurfaceWeather::set_snowfall);
	ClassDB::bind_method(D_METHOD("get_snowfall"), &SurfaceWeather::get_snowfall);
	ClassDB::bind_method(D_METHOD("set_temperature", "temperature"), &SurfaceWeather::set_temperature);
	ClassDB::bind_method(D_METHOD("get_temperature"), &SurfaceWeather::get_temperature);
	ClassDB::bind_method(D_METHOD("set_noise_scale", "scale"), &SurfaceWeather::set_noise_scale);
	ClassDB::bind_method(D_METHOD("get_noise_scale"), &SurfaceWeather::get_noise_scale);
	ClassDB::bind_method(D_METHOD("transition_to", "wetness", "snow", "duration"), &SurfaceWeather::transition_to);
	ClassDB::bind_method(D_METHOD("refresh"), &SurfaceWeather::refresh);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "exempt_group"), "set_exempt_group", "get_exempt_group");

	ADD_GROUP("Weather", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wetness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wetness", "get_wetness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow", "get_snow");

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "rain", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_rain", "get_rain");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snowfall", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snowfall", "get_snowfall");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "temperature", PROPERTY_HINT_RANGE, "-40,40,0.1,suffix:°C"), "set_temperature", "get_temperature");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_surface_state"), "set_use_surface_state", "is_using_surface_state");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "clouds", PROPERTY_HINT_RESOURCE_TYPE, "CloudLayer", PROPERTY_USAGE_DEFAULT), "set_clouds", "get_clouds");

	ADD_GROUP("Wet Surfaces", "");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "puddles", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_puddles", "get_puddles");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "ripples", PROPERTY_HINT_RANGE, "0,4,0.01,or_greater"), "set_ripples", "get_ripples");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "wet_darkening", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_wet_darkening", "get_wet_darkening");

	ADD_GROUP("Snow", "");
	ADD_PROPERTY(PropertyInfo(Variant::COLOR, "snow_color", PROPERTY_HINT_COLOR_NO_ALPHA), "set_snow_color", "get_snow_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "snow_roughness", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_snow_roughness", "get_snow_roughness");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "noise_scale", PROPERTY_HINT_RANGE, "0.01,4,0.01,or_greater"), "set_noise_scale", "get_noise_scale");
}

SurfaceWeather::SurfaceWeather() {
}
