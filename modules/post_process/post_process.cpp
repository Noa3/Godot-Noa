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

#include "post_process_overrides.h"
#include "post_process_shader_effect.h"
#include "post_process_shader_state.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/class_db.h"
#include "core/templates/sort_array.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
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
			WARN_PRINT("The built-in post-processing effects need the Forward+ or Mobile renderer. The same goes for shader effects.");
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

void PostProcess::_release_shader_effects(CameraState &p_state) {
	p_state.shader_entries.clear();
	p_state.shader_order.clear();
}

void PostProcess::_release_camera(CameraState &p_state) {
	Camera3D *camera = ObjectDB::get_instance<Camera3D>(p_state.camera_id);
	_release_shader_effects(p_state);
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

// The directional light that shines the most in the world of the camera.
DirectionalLight3D *PostProcess::_find_sun(Camera3D *p_camera, CameraState &p_state) {
	Ref<World3D> world = p_camera->get_world_3d();
	auto usable = [&](DirectionalLight3D *p_light) {
		return p_light && p_light->is_inside_tree() && p_light->is_visible_in_tree() && !p_light->is_negative() && p_light->get_world_3d() == world;
	};

	DirectionalLight3D *cached = ObjectDB::get_instance<DirectionalLight3D>(p_state.sun_id);
	if (usable(cached)) {
		return cached;
	}
	p_state.sun_id = ObjectID();

	// Looking through the whole tree costs, so a search that found nothing is not repeated every frame.
	const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
	if (frame - p_state.sun_scan_frame < 60 && p_state.sun_scan_frame != 0) {
		return nullptr;
	}
	p_state.sun_scan_frame = frame;

	SceneTree *tree = p_camera->get_tree();
	if (!tree || !tree->get_root()) {
		return nullptr;
	}
	DirectionalLight3D *best = nullptr;
	float best_energy = -1.0f;
	TypedArray<Node> found = tree->get_root()->find_children("*", "DirectionalLight3D", true, false);
	for (int i = 0; i < found.size(); i++) {
		DirectionalLight3D *light = Object::cast_to<DirectionalLight3D>(found[i]);
		if (usable(light) && light->get_param(Light3D::PARAM_ENERGY) > best_energy) {
			best = light;
			best_energy = light->get_param(Light3D::PARAM_ENERGY);
		}
	}
	if (best) {
		p_state.sun_id = best->get_instance_id();
	}
	return best;
}

// Tells the effect where the sun is: the strongest directional light, or the direction set in the override.
void PostProcess::_update_sun(Camera3D *p_camera, CameraState &p_state) {
	Ref<PostProcessGodRays> rays = p_state.blended->get_override(SNAME("PostProcessGodRays"));
	if (rays.is_null() || rays->get_intensity() <= 0.0001f || rays->get_strength() <= 0.0001f) {
		p_state.effect->set_sun(false, Vector3(), Color());
		return;
	}

	if (rays->get_use_directional_light()) {
		DirectionalLight3D *sun = _find_sun(p_camera, p_state);
		if (sun) {
			// A light shines along its -Z axis; the sun is in the opposite direction.
			const Vector3 direction = sun->get_global_transform().basis.get_column(2).normalized();
			// A dimmed light (evening, night) dims the shafts with it.
			const float energy = CLAMP(sun->get_param(Light3D::PARAM_ENERGY), 0.0f, 1.0f);
			const Color color = sun->get_color();
			p_state.effect->set_sun(true, direction, Color(color.r * energy, color.g * energy, color.b * energy));
		} else {
			p_state.effect->set_sun(false, Vector3(), Color());
		}
	} else {
		const Vector3 direction = rays->get_sun_direction();
		p_state.effect->set_sun(direction.length_squared() > 0.0001f, direction.normalized(), Color(1, 1, 1));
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
	const bool custom_visible = _update_shader_effects(state, weighted);
	if (!rd_supported) {
		return;
	}

	Vector<PostProcessCompositorEffect::CustomPass> custom_passes;
	if (custom_visible) {
		for (Shader *shader : state.shader_order) {
			ShaderEntry &entry = state.shader_entries[shader];
			if (entry.material.is_valid() && entry.intensity > 0.001f) {
				PostProcessCompositorEffect::CustomPass pass;
				pass.material = entry.material->get_rid();
				pass.intensity = CLAMP(entry.intensity, 0.0f, 1.0f);
				custom_passes.push_back(pass);
			}
		}
	}
	_update_sun(p_camera, state);
	const bool visible = state.effect->set_profile(state.blended) | state.effect->set_custom_passes(custom_passes);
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

bool PostProcess::_update_shader_effects(CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted) {
	RenderingServer *rs = RenderingServer::get_singleton();

	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		E.value.seen = false;
		E.value.intensity = 0.0f;
		E.value.params.clear();
	}
	p_state.shader_order.clear();

	// Blend the parameters of every shader effect, per shader, in priority order. Effects run in the order
	// they are met here: the lower priority volumes first, inside a profile top to bottom.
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
			if (shader.is_null() || shader->get_mode() != Shader::MODE_POST_PROCESS) {
				continue;
			}

			ShaderEntry &entry = p_state.shader_entries[shader.ptr()];
			entry.shader = shader;
			if (!entry.seen) {
				p_state.shader_order.push_back(shader.ptr());
			}
			entry.seen = true;
			entry.intensity = Math::lerp(entry.intensity, effect->get_intensity(), weighted.weight);

			List<PropertyInfo> uniforms;
			shader->get_shader_uniform_list(&uniforms);
			for (const PropertyInfo &pi : uniforms) {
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
			unused.push_back(E.key);
		}
	}
	for (Shader *shader : unused) {
		p_state.shader_entries.erase(shader);
	}

	for (KeyValue<Shader *, ShaderEntry> &E : p_state.shader_entries) {
		ShaderEntry &entry = E.value;
		if (entry.material.is_null()) {
			entry.material.instantiate();
			entry.material->set_shader(entry.shader);
		}
		for (const KeyValue<StringName, Variant> &P : entry.params) {
			HashMap<StringName, Variant>::Iterator old = entry.applied.find(P.key);
			if (!old || !(old->value == P.value)) {
				entry.material->set_shader_parameter(P.key, P.value);
				entry.applied[P.key] = P.value;
			}
		}
	}
	return !p_state.shader_entries.is_empty();
}

PostProcess::PostProcess() {
	singleton = this;
}

PostProcess::~PostProcess() {
	_release_all();
	PostProcessShaderState::release();
	singleton = nullptr;
}
