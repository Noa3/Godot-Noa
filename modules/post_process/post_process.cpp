/**************************************************************************/
/*  post_process.cpp                                                      */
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

#include "post_process.h"

#include "post_process_shader_effect.h"
#include "post_process_shader_state.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "core/templates/sort_array.h"
#include "scene/main/viewport.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

PostProcess *PostProcess::singleton = nullptr;

void PostProcess::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &PostProcess::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &PostProcess::is_enabled);
	ClassDB::bind_method(D_METHOD("get_blended_profile", "position"), &PostProcess::get_blended_profile);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
}

void PostProcess::register_volume(PostProcessVolume3D *p_volume) {
	if (singleton && !singleton->volumes.has(p_volume)) {
		singleton->volumes.push_back(p_volume);
	}
}

void PostProcess::unregister_volume(PostProcessVolume3D *p_volume) {
	if (singleton) {
		singleton->volumes.erase(p_volume);
	}
}

void PostProcess::set_enabled(bool p_enabled) {
	enabled = p_enabled;
}

bool PostProcess::is_enabled() const {
	return enabled;
}

struct _VolumeWeightComparator {
	bool operator()(const PostProcessVolumeWeight &p_a, const PostProcessVolumeWeight &p_b) const {
		if (p_a.volume->get_priority() != p_b.volume->get_priority()) {
			return p_a.volume->get_priority() < p_b.volume->get_priority();
		}
		return p_a.order < p_b.order;
	}
};

// The volumes that reach p_position, from the lowest to the highest priority.
static void _weigh_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, LocalVector<PostProcessVolumeWeight> &r_weighted) {
	for (PostProcessVolume3D *volume : p_volumes) {
		if (!volume->is_inside_tree() || volume->get_profile().is_null()) {
			continue;
		}
		const float w = volume->get_influence_at(p_position);
		if (w > 0.0f) {
			r_weighted.push_back({ volume, w, int(r_weighted.size()) });
		}
	}

	// Volumes with a higher priority are applied last, so they win where volumes overlap.
	SortArray<PostProcessVolumeWeight, _VolumeWeightComparator> sorter;
	sorter.sort(r_weighted.ptr(), r_weighted.size());
}

void PostProcess::blend_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, const Ref<PostProcessProfile> &p_result) {
	ERR_FAIL_COND(p_result.is_null());
	p_result->reset_to_neutral();

	LocalVector<PostProcessVolumeWeight> weighted;
	_weigh_volumes(p_volumes, p_position, weighted);
	for (const PostProcessVolumeWeight &entry : weighted) {
		p_result->blend_towards(entry.volume->get_profile(), entry.weight);
	}
}

Ref<PostProcessProfile> PostProcess::get_blended_profile(const Vector3 &p_position) const {
	Ref<PostProcessProfile> result;
	result.instantiate();
	blend_volumes(volumes, p_position, result);
	return result;
}

bool PostProcess::_renderer_supported() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs || !rs->get_rendering_device()) {
		// Compatibility renderer or headless: compositor effects are not available.
		if (!warned_renderer && !volumes.is_empty() && rs && DisplayServer::get_singleton() && DisplayServer::get_singleton()->get_name() != "headless") {
			warned_renderer = true;
			WARN_PRINT("The built-in post-processing effects need the Forward+ or Mobile renderer. With the Compatibility renderer only shader effects work.");
		}
		return false;
	}
	return true;
}

void PostProcess::idle_callback() {
	if (singleton) {
		singleton->_update();
	}
}

void PostProcess::_free_shader_entry(ShaderEntry &p_entry) {
	if (p_entry.instance.is_valid()) {
		RS::get_singleton()->free_rid(p_entry.instance);
		p_entry.instance = RID();
	}
}

void PostProcess::_release_shader_effects(Camera3D *p_camera, CameraState &p_state) {
	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		_free_shader_entry(E.value);
	}
	p_state.shader_entries.clear();

	if (p_state.layer_bit != 0) {
		if (p_camera) {
			RS::get_singleton()->camera_set_cull_mask(p_camera->get_camera(), p_camera->get_cull_mask());
		}
		used_layer_bits &= ~p_state.layer_bit;
		p_state.layer_bit = 0;
	}
}

void PostProcess::_release_camera(CameraState &p_state) {
	Camera3D *camera = ObjectDB::get_instance<Camera3D>(p_state.camera_id);
	_release_shader_effects(camera, p_state);
	if (camera && p_state.attached) {
		// Give the camera back what it had before.
		Ref<Compositor> current = camera->get_compositor();
		RS::get_singleton()->camera_set_compositor(camera->get_camera(), current.is_valid() ? current->get_rid() : RID());
	}
	if (p_state.effect.is_valid()) {
		p_state.effect->set_enabled(false);
	}
	p_state.attached = false;
}

void PostProcess::_release_all() {
	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		_release_camera(E.value);
	}
	cameras.clear();
}

void PostProcess::add_preview_camera(Camera3D *p_camera) {
	ERR_FAIL_NULL(p_camera);
	if (!preview_cameras.has(p_camera->get_instance_id())) {
		preview_cameras.push_back(p_camera->get_instance_id());
	}
}

void PostProcess::remove_preview_camera(Camera3D *p_camera) {
	ERR_FAIL_NULL(p_camera);
	preview_cameras.erase(p_camera->get_instance_id());
}

void PostProcess::set_editor_preview(bool p_enabled) {
	editor_preview = p_enabled;
}

bool PostProcess::is_editor_preview() const {
	return editor_preview;
}

void PostProcess::_update() {
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	const bool active = enabled && bool(GLOBAL_GET("rendering/post_process/enabled")) && !volumes.is_empty() && (!in_editor || editor_preview);
	rd_supported = _renderer_supported();
	if (!active) {
		if (!cameras.is_empty()) {
			_release_all();
		}
		return;
	}

	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		E.value.seen = false;
	}

	if (in_editor) {
		// The 3D editor viewports are not part of the edited scene, so volumes are matched by world.
		for (const ObjectID &id : preview_cameras) {
			Camera3D *camera = ObjectDB::get_instance<Camera3D>(id);
			if (!camera || !camera->is_inside_tree()) {
				continue;
			}
			Ref<World3D> world = camera->get_world_3d();
			LocalVector<PostProcessVolume3D *> in_world;
			for (PostProcessVolume3D *volume : volumes) {
				if (volume->is_inside_tree() && volume->get_world_3d() == world) {
					in_world.push_back(volume);
				}
			}
			_update_camera(camera, in_world);
		}
	} else {
		// Group the volumes by the viewport they are in and handle the camera that viewport renders with.
		HashMap<Viewport *, LocalVector<PostProcessVolume3D *>> by_viewport;
		for (PostProcessVolume3D *volume : volumes) {
			if (!volume->is_inside_tree()) {
				continue;
			}
			Viewport *viewport = volume->get_viewport();
			if (viewport) {
				by_viewport[viewport].push_back(volume);
			}
		}
		for (KeyValue<Viewport *, LocalVector<PostProcessVolume3D *>> &E : by_viewport) {
			Camera3D *camera = E.key->get_camera_3d();
			if (camera) {
				_update_camera(camera, E.value);
			}
		}
	}

	// Cameras that no longer have volumes (or are gone) are cleaned up.
	LocalVector<ObjectID> stale;
	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		if (!E.value.seen) {
			_release_camera(E.value);
			stale.push_back(E.key);
		}
	}
	for (const ObjectID &id : stale) {
		cameras.erase(id);
	}
}

void PostProcess::_update_camera(Camera3D *p_camera, const LocalVector<PostProcessVolume3D *> &p_volumes) {
	CameraState &state = cameras[p_camera->get_instance_id()];
	state.camera_id = p_camera->get_instance_id();
	state.seen = true;

	if (state.blended.is_null()) {
		state.blended.instantiate();
	}
	if (rd_supported && state.effect.is_null()) {
		state.effect.instantiate();
		state.compositor.instantiate();
	}

	LocalVector<PostProcessVolumeWeight> weighted;
	_weigh_volumes(p_volumes, p_camera->get_global_position(), weighted);
	state.blended->reset_to_neutral();
	for (const PostProcessVolumeWeight &entry : weighted) {
		state.blended->blend_towards(entry.volume->get_profile(), entry.weight);
	}
	_update_shader_effects(p_camera, state, weighted);
	if (!rd_supported) {
		return;
	}

	const bool visible = state.effect->set_profile(state.blended);
	if (visible != state.enabled) {
		state.enabled = visible;
		state.effect->set_enabled(visible);
	}

	// The compositor of the camera (or, without one, of the world) keeps working: its effects stay in front.
	Ref<Compositor> base = p_camera->get_compositor();
	if (base.is_null()) {
		Ref<World3D> world = p_camera->get_world_3d();
		if (world.is_valid()) {
			base = world->get_compositor();
		}
	}
	TypedArray<CompositorEffect> desired;
	if (base.is_valid()) {
		desired = base->get_compositor_effects();
	}
	desired.push_back(state.effect);
	if (state.compositor->get_compositor_effects() != desired) {
		state.compositor->set_compositor_effects(desired);
	}

	// Set directly on the rendering server, so nothing changes on the camera node and nothing gets saved.
	Ref<Compositor> camera_own = p_camera->get_compositor();
	if (!state.attached || camera_own != state.user_compositor) {
		state.user_compositor = camera_own;
		RS::get_singleton()->camera_set_compositor(p_camera->get_camera(), state.compositor->get_rid());
		state.attached = true;
	}
}

void PostProcess::_update_shader_effects(Camera3D *p_camera, CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted) {
	RenderingServer *rs = RenderingServer::get_singleton();

	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		E.value.seen = false;
		E.value.intensity = 0.0f;
		E.value.params.clear();
	}

	// Blend the parameters of every shader effect, per shader, in priority order.
	for (const PostProcessVolumeWeight &weighted : p_weighted) {
		Ref<PostProcessProfile> profile = weighted.volume->get_profile();
		TypedArray<PostProcessOverride> overrides = profile->get_overrides();
		for (int i = 0; i < overrides.size(); i++) {
			Ref<PostProcessShaderEffect> effect = overrides[i];
			if (effect.is_null() || !effect->is_active() || effect->get_material().is_null()) {
				continue;
			}
			Ref<ShaderMaterial> source = effect->get_material();
			Ref<Shader> shader = source->get_shader();
			if (shader.is_null()) {
				continue;
			}

			ShaderEntry &entry = p_state.shader_entries[shader.ptr()];
			entry.shader = shader;
			entry.seen = true;
			entry.intensity = Math::lerp(entry.intensity, effect->get_intensity(), weighted.weight);

			List<PropertyInfo> uniforms;
			shader->get_shader_uniform_list(&uniforms);
			entry.has_intensity_uniform = false;
			for (const PropertyInfo &pi : uniforms) {
				if (pi.name == "intensity") {
					entry.has_intensity_uniform = true;
					continue; // Set from the blended intensity.
				}
				Variant value = source->get_shader_parameter(pi.name);
				if (value.get_type() == Variant::NIL) {
					value = rs->shader_get_parameter_default(shader->get_rid(), pi.name);
				}
				HashMap<StringName, Variant>::Iterator existing = entry.params.find(pi.name);
				if (existing) {
					existing->value = PostProcessProfile::blend_values(existing->value, value, weighted.weight);
				} else {
					entry.params[pi.name] = value;
				}
			}
		}
	}

	// Drop what is no longer used.
	LocalVector<Shader *> unused;
	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		if (!E.value.seen) {
			_free_shader_entry(E.value);
			unused.push_back(E.key);
		}
	}
	for (Shader *shader : unused) {
		p_state.shader_entries.erase(shader);
	}

	if (p_state.shader_entries.is_empty()) {
		_release_shader_effects(p_camera, p_state);
		return;
	}

	// Each camera with shader effects gets a layer of its own, so other cameras of the world do not draw them.
	if (p_state.layer_bit == 0) {
		for (uint32_t bit = SHADER_LAYER_FIRST; bit < SHADER_LAYER_FIRST + SHADER_LAYER_COUNT; bit++) {
			if (!(used_layer_bits & (1u << bit))) {
				p_state.layer_bit = 1u << bit;
				used_layer_bits |= p_state.layer_bit;
				break;
			}
		}
		if (p_state.layer_bit == 0) {
			WARN_PRINT_ONCE("Post-processing shader effects are limited to four cameras at the same time.");
			for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
				_free_shader_entry(E.value);
			}
			return;
		}
		p_state.applied_cull_mask = ~p_camera->get_cull_mask();
	}
	if (p_state.applied_cull_mask != p_camera->get_cull_mask()) {
		p_state.applied_cull_mask = p_camera->get_cull_mask();
		rs->camera_set_cull_mask(p_camera->get_camera(), p_state.applied_cull_mask | p_state.layer_bit);
	}

	if (quad_mesh.is_null()) {
		quad_mesh.instantiate();
		quad_mesh->set_size(Size2(2, 2));
		quad_mesh->set_center_offset(Vector3(0, 0, 1)); // Depth 1 is the near plane, where the full-screen quad sits.
		quad_mesh->set_custom_aabb(AABB(Vector3(-1e6, -1e6, -1e6), Vector3(2e6, 2e6, 2e6))); // Never culled.
	}
	Ref<World3D> world = p_camera->get_world_3d();
	ERR_FAIL_COND(world.is_null());

	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		ShaderEntry &entry = E.value;
		if (entry.material.is_null()) {
			entry.material.instantiate();
			entry.material->set_shader(entry.shader);
			entry.material->set_render_priority(Material::RENDER_PRIORITY_MAX);
		}
		if (entry.instance.is_valid() && entry.scenario != world->get_scenario()) {
			_free_shader_entry(entry);
		}
		if (!entry.instance.is_valid()) {
			entry.scenario = world->get_scenario();
			entry.instance = rs->instance_create2(quad_mesh->get_rid(), entry.scenario);
			rs->instance_set_layer_mask(entry.instance, p_state.layer_bit);
			rs->instance_geometry_set_material_override(entry.instance, entry.material->get_rid());
			rs->instance_geometry_set_cast_shadows_setting(entry.instance, RSE::SHADOW_CASTING_SETTING_OFF);
		}

		if (entry.has_intensity_uniform) {
			entry.params["intensity"] = CLAMP(entry.intensity, 0.0f, 1.0f);
		}
		for (const KeyValue<StringName, Variant> &P : entry.params) {
			HashMap<StringName, Variant>::Iterator old = entry.applied.find(P.key);
			if (!old || !(old->value == P.value)) {
				entry.material->set_shader_parameter(P.key, P.value);
				entry.applied[P.key] = P.value;
			}
		}
		rs->instance_set_visible(entry.instance, entry.intensity > 0.001f);
	}
}

PostProcess::PostProcess() {
	singleton = this;
}

PostProcess::~PostProcess() {
	_release_all();
	PostProcessShaderState::release();
	singleton = nullptr;
}
