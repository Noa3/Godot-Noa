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

struct _VolumeWeight {
	PostProcessVolume3D *volume = nullptr;
	float weight = 0.0f;
	int order = 0;
};

struct _VolumeWeightComparator {
	bool operator()(const _VolumeWeight &p_a, const _VolumeWeight &p_b) const {
		if (p_a.volume->get_priority() != p_b.volume->get_priority()) {
			return p_a.volume->get_priority() < p_b.volume->get_priority();
		}
		return p_a.order < p_b.order;
	}
};

void PostProcess::blend_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, const Ref<PostProcessProfile> &p_result) {
	ERR_FAIL_COND(p_result.is_null());
	p_result->reset_to_neutral();

	LocalVector<_VolumeWeight> weighted;
	for (PostProcessVolume3D *volume : p_volumes) {
		if (!volume->is_inside_tree() || volume->get_profile().is_null()) {
			continue;
		}
		const float w = volume->get_influence_at(p_position);
		if (w > 0.0f) {
			weighted.push_back({ volume, w, int(weighted.size()) });
		}
	}

	// Volumes with a higher priority are applied last, so they win where volumes overlap.
	SortArray<_VolumeWeight, _VolumeWeightComparator> sorter;
	sorter.sort(weighted.ptr(), weighted.size());

	for (const _VolumeWeight &entry : weighted) {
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
			WARN_PRINT("Post-processing volumes need the Forward+ or Mobile renderer. They have no effect with the Compatibility renderer.");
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

void PostProcess::_release_camera(CameraState &p_state) {
	Camera3D *camera = ObjectDB::get_instance<Camera3D>(p_state.camera_id);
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

void PostProcess::_update() {
	// The editor's own viewports are left alone: the effects show in the running game.
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	const bool active = enabled && bool(GLOBAL_GET("rendering/post_process/enabled")) && !volumes.is_empty() && _renderer_supported();
	if (!active) {
		if (!cameras.is_empty()) {
			_release_all();
		}
		return;
	}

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

	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		E.value.seen = false;
	}
	for (KeyValue<Viewport *, LocalVector<PostProcessVolume3D *>> &E : by_viewport) {
		Camera3D *camera = E.key->get_camera_3d();
		if (camera) {
			_update_camera(camera, E.value);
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

	if (state.effect.is_null()) {
		state.effect.instantiate();
		state.compositor.instantiate();
		state.blended.instantiate();
	}

	blend_volumes(p_volumes, p_camera->get_global_position(), state.blended);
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

PostProcess::PostProcess() {
	singleton = this;
}

PostProcess::~PostProcess() {
	_release_all();
	PostProcessShaderState::release();
	singleton = nullptr;
}
