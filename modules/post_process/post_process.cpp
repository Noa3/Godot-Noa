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
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/templates/sort_array.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

PostProcess *PostProcess::singleton = nullptr;

void PostProcess::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &PostProcess::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &PostProcess::is_enabled);
	ClassDB::bind_method(D_METHOD("set_motion_blur_enabled", "enabled"), &PostProcess::set_motion_blur_enabled);
	ClassDB::bind_method(D_METHOD("is_motion_blur_enabled"), &PostProcess::is_motion_blur_enabled);
	ClassDB::bind_method(D_METHOD("reset_motion_blur"), &PostProcess::reset_motion_blur);
	ClassDB::bind_method(D_METHOD("get_blended_profile", "position"), &PostProcess::get_blended_profile);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "motion_blur_enabled"), "set_motion_blur_enabled", "is_motion_blur_enabled");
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

void PostProcess::set_motion_blur_enabled(bool p_enabled) {
	motion_blur_enabled = p_enabled;
}

bool PostProcess::is_motion_blur_enabled() const {
	return motion_blur_enabled;
}

void PostProcess::reset_motion_blur() {
	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		if (E.value.motion_blur.is_valid()) {
			E.value.motion_blur->request_cut();
		}
	}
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
	_release_ambient_occlusion(p_state);
	_release_depth_of_field(p_state);
	if (camera && p_state.attached) {
		// Give the camera back what it had before.
		Ref<Compositor> current = camera->get_compositor();
		RS::get_singleton()->camera_set_compositor(camera->get_camera(), current.is_valid() ? current->get_rid() : RID());
	}
	if (p_state.effect.is_valid()) {
		p_state.effect->set_enabled(false);
	}
	if (p_state.motion_blur.is_valid()) {
		p_state.motion_blur->set_enabled(false);
	}
	p_state.motion_blur_active = false;
	if (p_state.depth_of_field.is_valid()) {
		p_state.depth_of_field->set_enabled(false);
	}
	p_state.depth_of_field_active = false;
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

// The signal of an Environment has one connection however many cameras use it (a connection with a bound camera id would be the same
// connection for every camera: Godot compares only the method), so every copy is made again when any watched Environment changes.
void PostProcess::_source_environment_changed() {
	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		if (E.value.ao_source.is_valid()) {
			E.value.ao_dirty = true;
		}
	}
}

void PostProcess::_source_attributes_changed() {
	for (KeyValue<ObjectID, CameraState> &E : cameras) {
		if (E.value.dof_source.is_valid()) {
			E.value.dof_dirty = true;
		}
	}
}

void PostProcess::_update_depth_of_field(Camera3D *p_camera, CameraState &p_state) {
	Ref<PostProcessDepthOfField> override = p_state.blended->get_override(SNAME("PostProcessDepthOfField"));
	// The Compatibility renderer has no depth of field blur.
	const bool wanted = override.is_valid() && override->get_intensity() > 0.001f && RS::get_singleton()->get_current_rendering_method() != "gl_compatibility";
	if (!wanted) {
		if (p_state.dof_attached || p_state.dof_attributes.is_valid()) {
			_release_depth_of_field(p_state);
		}
		return;
	}

	Ref<CameraAttributes> user_attributes = p_camera->get_attributes();
	Ref<CameraAttributes> source = user_attributes;
	if (source.is_null()) {
		Ref<World3D> world = p_camera->get_world_3d();
		if (world.is_valid()) {
			source = world->get_camera_attributes();
		}
	}

	// Make a new copy when the attributes were swapped or changed. Without any attributes the copy starts from the defaults.
	if (p_state.dof_attributes.is_null() || p_state.dof_source != source || p_state.dof_dirty) {
		if (p_state.dof_source != source && p_state.dof_source.is_valid()) {
			_release_depth_of_field(p_state);
		}
		if (p_state.dof_source != source) {
			p_state.dof_source = source;
			if (source.is_valid()) {
				const Callable changed_callable = callable_mp(this, &PostProcess::_source_attributes_changed);
				if (!source->is_connected(CoreStringName(changed), changed_callable)) {
					source->connect(CoreStringName(changed), changed_callable);
				}
			}
		}
		if (source.is_valid()) {
			p_state.dof_attributes = Ref<CameraAttributes>(source->duplicate());
		} else {
			p_state.dof_attributes = Ref<CameraAttributes>(memnew(CameraAttributesPractical));
		}
		p_state.dof_dirty = false;
		p_state.dof_attached = false;
	}

	// The values go straight to the rendering server: the copy's own depth of field properties are not used (a negative transition
	// asks the renderer to scale the blur like a real lens, which the properties of CameraAttributesPractical do not allow).
	// With the layered method the renderer's own blur is switched off (it would blur twice).
	PostProcessDepthOfField::Result r;
	if (override->get_method() == PostProcessDepthOfField::METHOD_RENDERER) {
		r = override->get_result(p_camera->get_near(), p_camera->get_far());
	}
	RS::get_singleton()->camera_attributes_set_dof_blur(p_state.dof_attributes->get_rid(), r.far_enabled, r.far_distance, r.far_transition, r.near_enabled, r.near_distance, r.near_transition, r.amount);

	if (!p_state.dof_attached || user_attributes != p_state.dof_user_attributes) {
		p_state.dof_user_attributes = user_attributes;
		RS::get_singleton()->camera_set_camera_attributes(p_camera->get_camera(), p_state.dof_attributes->get_rid());
		p_state.dof_attached = true;
	}
}

void PostProcess::_release_depth_of_field(CameraState &p_state) {
	if (p_state.dof_source.is_valid()) {
		bool used_by_other = false;
		for (const KeyValue<ObjectID, CameraState> &E : cameras) {
			if (&E.value != &p_state && E.value.dof_source == p_state.dof_source) {
				used_by_other = true;
				break;
			}
		}
		const Callable changed_callable = callable_mp(this, &PostProcess::_source_attributes_changed);
		if (!used_by_other && p_state.dof_source->is_connected(CoreStringName(changed), changed_callable)) {
			p_state.dof_source->disconnect(CoreStringName(changed), changed_callable);
		}
	}
	Camera3D *camera = ObjectDB::get_instance<Camera3D>(p_state.camera_id);
	if (camera && p_state.dof_attached) {
		// Give the camera back the attributes it had.
		Ref<CameraAttributes> current = camera->get_attributes();
		RS::get_singleton()->camera_set_camera_attributes(camera->get_camera(), current.is_valid() ? current->get_rid() : RID());
	}
	p_state.dof_attached = false;
	p_state.dof_dirty = true;
	p_state.dof_attributes.unref();
	p_state.dof_source.unref();
	p_state.dof_user_attributes.unref();
}

void PostProcess::_release_ambient_occlusion(CameraState &p_state) {
	if (p_state.ao_source.is_valid()) {
		// The connection stays while another camera still uses the same Environment.
		bool used_by_other = false;
		for (const KeyValue<ObjectID, CameraState> &E : cameras) {
			if (&E.value != &p_state && E.value.ao_source == p_state.ao_source) {
				used_by_other = true;
				break;
			}
		}
		const Callable changed_callable = callable_mp(this, &PostProcess::_source_environment_changed);
		if (!used_by_other && p_state.ao_source->is_connected(CoreStringName(changed), changed_callable)) {
			p_state.ao_source->disconnect(CoreStringName(changed), changed_callable);
		}
	}
	Camera3D *camera = ObjectDB::get_instance<Camera3D>(p_state.camera_id);
	if (camera && p_state.ao_attached) {
		// Give the camera back the Environment it had.
		Ref<Environment> current = camera->get_environment();
		RS::get_singleton()->camera_set_environment(camera->get_camera(), current.is_valid() ? current->get_rid() : RID());
	}
	p_state.ao_attached = false;
	p_state.ao_dirty = true;
	p_state.ao_environment.unref();
	p_state.ao_source.unref();
	p_state.ao_user_environment.unref();
}

// The Environment of the camera stays untouched. While a volume with a PostProcessAmbientOcclusion override reaches
// the camera, the renderer gets a copy of it (set on the rendering server, nothing is saved) with the occlusion
// values moved towards those of the volumes. Only the Forward+ renderer has screen-space occlusion.
void PostProcess::_update_ambient_occlusion(Camera3D *p_camera, CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted) {
	struct Layer {
		Ref<PostProcessAmbientOcclusion> override;
		float amount = 0.0f;
	};
	LocalVector<Layer> layers;
	if (RS::get_singleton()->get_current_rendering_method() == "forward_plus") {
		for (const PostProcessVolumeWeight &entry : p_weighted) {
			Ref<PostProcessAmbientOcclusion> ao = entry.volume->get_profile()->get_override(SNAME("PostProcessAmbientOcclusion"));
			if (ao.is_null() || !ao->is_active()) {
				continue;
			}
			const float amount = CLAMP(entry.weight * ao->get_intensity(), 0.0f, 1.0f);
			if (amount > 0.001f) {
				layers.push_back({ ao, amount });
			}
		}
	}

	Ref<Environment> user_environment = p_camera->get_environment();
	Ref<Environment> source = user_environment;
	if (source.is_null()) {
		Ref<World3D> world = p_camera->get_world_3d();
		if (world.is_valid()) {
			source = world->get_environment();
		}
	}

	if (layers.is_empty() || source.is_null()) {
		if (!layers.is_empty() && !warned_environment) {
			warned_environment = true;
			WARN_PRINT("A PostProcessAmbientOcclusion override needs an Environment on the camera or in the world (WorldEnvironment) to change.");
		}
		if (p_state.ao_attached || p_state.ao_source.is_valid()) {
			_release_ambient_occlusion(p_state);
		}
		return;
	}

	// Make a new copy when the Environment was swapped or changed.
	if (p_state.ao_environment.is_null() || p_state.ao_source != source || p_state.ao_dirty) {
		if (p_state.ao_source != source && p_state.ao_source.is_valid()) {
			_release_ambient_occlusion(p_state);
		}
		if (p_state.ao_source != source) {
			p_state.ao_source = source;
			const Callable changed_callable = callable_mp(this, &PostProcess::_source_environment_changed);
			if (!source->is_connected(CoreStringName(changed), changed_callable)) {
				source->connect(CoreStringName(changed), changed_callable);
			}
		}
		p_state.ao_environment = Ref<Environment>(source->duplicate());
		p_state.ao_dirty = false;
		p_state.ao_attached = false;
	}

	// Start from the values of the Environment and move towards each volume, lowest priority first.
	bool enabled = source->is_ssao_enabled();
	float radius = source->get_ssao_radius();
	float strength = source->get_ssao_intensity();
	float power = source->get_ssao_power();
	float direct = source->get_ssao_direct_light_affect();
	Environment::SSAOMethod method = source->get_ssao_method();
	for (const Layer &layer : layers) {
		enabled = true; // A volume with this override turns the occlusion on.
		radius = Math::lerp(radius, layer.override->get_radius(), layer.amount);
		strength = Math::lerp(strength, layer.override->get_strength(), layer.amount);
		power = Math::lerp(power, layer.override->get_power(), layer.amount);
		direct = Math::lerp(direct, layer.override->get_direct_light_affect(), layer.amount);
		if (layer.amount >= 0.5f) {
			method = layer.override->get_method() == PostProcessAmbientOcclusion::METHOD_GTAO ? Environment::SSAO_METHOD_GTAO : Environment::SSAO_METHOD_ASSAO;
		}
	}
	// Set only what differs, every set tells the rendering server.
	Ref<Environment> target = p_state.ao_environment;
	if (target->is_ssao_enabled() != enabled) {
		target->set_ssao_enabled(enabled);
	}
	if (target->get_ssao_radius() != radius) {
		target->set_ssao_radius(radius);
	}
	if (target->get_ssao_intensity() != strength) {
		target->set_ssao_intensity(strength);
	}
	if (target->get_ssao_power() != power) {
		target->set_ssao_power(power);
	}
	if (target->get_ssao_direct_light_affect() != direct) {
		target->set_ssao_direct_light_affect(direct);
	}
	if (target->get_ssao_method() != method) {
		target->set_ssao_method(method);
	}

	if (!p_state.ao_attached || user_environment != p_state.ao_user_environment) {
		p_state.ao_user_environment = user_environment;
		RS::get_singleton()->camera_set_environment(p_camera->get_camera(), target->get_rid());
		p_state.ao_attached = true;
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
	_update_ambient_occlusion(p_camera, state, weighted);
	_update_depth_of_field(p_camera, state);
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
	// The depth of field comes before the motion blur: a camera's lens focuses first, the shutter then smears the picture.
	if (_update_layered_depth_of_field(p_camera, state)) {
		desired.push_back(state.depth_of_field);
	}
	if (_update_motion_blur(p_camera, state)) {
		desired.push_back(state.motion_blur);
	}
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

int PostProcess::_resolve_quality_level(int p_quality) const {
	if (p_quality != PostProcessMotionBlur::QUALITY_AUTOMATIC) {
		return CLAMP(p_quality, int(PostProcessMotionBlur::QUALITY_LOW), int(PostProcessMotionBlur::QUALITY_ULTRA));
	}
	// Follow the quality level of the game (the RenderQuality singleton, when that module is built in). Its levels 1 to 4
	// (Low to Ultra) are the same numbers as the qualities of the effects; "Custom" (0) keeps the middle one.
	int quality = PostProcessMotionBlur::QUALITY_MEDIUM;
	Object *render_quality = Engine::get_singleton()->get_singleton_object("RenderQuality");
	if (render_quality) {
		const int level = render_quality->call("get_level");
		if (level >= PostProcessMotionBlur::QUALITY_LOW && level <= PostProcessMotionBlur::QUALITY_ULTRA) {
			quality = level;
		}
	}
	return quality;
}

int PostProcess::_get_motion_blur_samples(int p_quality) const {
	// Samples along the blur, by quality level (Low to Ultra).
	static const int SAMPLES[] = { 0, 6, 10, 16, 24 };
	return SAMPLES[_resolve_quality_level(p_quality)];
}

bool PostProcess::_update_layered_depth_of_field(Camera3D *p_camera, CameraState &p_state) {
	Ref<PostProcessDepthOfField> override = p_state.blended->get_override(SNAME("PostProcessDepthOfField"));
	bool wanted = rd_supported && override.is_valid() && override->get_method() == PostProcessDepthOfField::METHOD_LAYERED && override->get_intensity() > 0.001f;
	if (wanted && _depth_unavailable(p_camera)) {
		WARN_PRINT_ONCE("The layered depth of field needs the resolved depth buffer, which the mobile renderer does not provide with MSAA. It is skipped.");
		wanted = false;
	}
	if (!wanted) {
		if (p_state.depth_of_field.is_valid() && p_state.depth_of_field_active) {
			p_state.depth_of_field->set_enabled(false);
		}
		p_state.depth_of_field_active = false;
		return false;
	}

	if (p_state.depth_of_field.is_null()) {
		p_state.depth_of_field.instantiate();
		// The distance of every pixel is needed (and resolved when MSAA is on).
		p_state.depth_of_field->set_access_resolved_depth(true);
	}

	PostProcessDepthOfFieldEffect::Settings settings;
	settings.range_mode = override->get_mode() == PostProcessDepthOfField::MODE_RANGE;
	settings.focus_distance = override->get_focus_distance();
	settings.focal_length = override->get_focal_length();
	settings.aperture = override->get_aperture();
	settings.far_enabled = override->is_far_enabled();
	settings.near_enabled = override->is_near_enabled();
	settings.far_start = override->get_far_distance();
	settings.far_end = override->get_far_distance() + override->get_far_transition();
	settings.near_start = override->get_near_distance();
	settings.near_end = override->get_near_distance() - override->get_near_transition();
	// The range mode's amount, which the renderer's blur counts in 64 pixel steps, is a fraction of the width here.
	settings.range_radius = override->get_blur_amount() * 64.0f / 1920.0f;
	settings.intensity = override->get_intensity();
	settings.max_radius = override->get_max_blur_radius();
	// Samples of each field, by quality level (Low to Ultra).
	static const int SAMPLES[] = { 0, 20, 32, 48, 80 };
	const int level = _resolve_quality_level(override->get_quality());
	settings.samples = SAMPLES[level];
	// Blades need enough samples to draw the corners: below High the opening is a circle of the same area.
	settings.blade_count = (level >= PostProcessDepthOfField::QUALITY_HIGH && override->get_blade_count() >= 4) ? override->get_blade_count() : 0;
	settings.blade_curvature = override->get_blade_curvature();
	settings.blade_rotation = Math::deg_to_rad(override->get_blade_rotation());
	static const int SPRITES[] = { 0, 256, 512, 1024, 2048 };
	settings.max_highlights = override->has_highlight_discs() ? SPRITES[level] : 0;
	settings.highlight_threshold = override->get_highlight_threshold();
	settings.highlight_intensity = override->get_highlight_intensity();
	p_state.depth_of_field->set_settings(settings);

	if (!p_state.depth_of_field_active) {
		p_state.depth_of_field->set_enabled(true);
		p_state.depth_of_field_active = true;
	}
	return true;
}

// The mobile renderer cannot hand the resolved depth buffer to an effect while MSAA is on.
bool PostProcess::_depth_unavailable(Camera3D *p_camera) const {
	Viewport *viewport = p_camera->get_viewport();
	return viewport != nullptr && viewport->get_msaa_3d() != Viewport::MSAA_DISABLED && RS::get_singleton()->get_current_rendering_method() == "mobile";
}

bool PostProcess::_update_motion_blur(Camera3D *p_camera, CameraState &p_state) {
	Ref<PostProcessMotionBlur> override = p_state.blended->get_override(SNAME("PostProcessMotionBlur"));
	bool wanted = motion_blur_enabled && bool(GLOBAL_GET("rendering/post_process/motion_blur/enabled")) && override.is_valid() && override->get_intensity() > 0.001f && override->get_shutter_angle() > 0.5f && (override->is_camera_motion() || override->is_object_motion());
	if (wanted && _depth_unavailable(p_camera)) {
		WARN_PRINT_ONCE("Motion blur needs the resolved depth buffer, which the mobile renderer does not provide with MSAA. It is skipped.");
		wanted = false;
	}
	if (!wanted) {
		if (p_state.motion_blur.is_valid() && p_state.motion_blur_active) {
			p_state.motion_blur->set_enabled(false);
		}
		p_state.motion_blur_active = false;
		return false;
	}

	if (p_state.motion_blur.is_null()) {
		p_state.motion_blur.instantiate();
		// Depth is needed for the camera's movement (and resolved when MSAA is on).
		p_state.motion_blur->set_access_resolved_depth(true);
	}

	PostProcessMotionBlurEffect::Settings settings;
	settings.scale = CLAMP(override->get_shutter_angle() / 360.0f * override->get_intensity(), 0.0f, 2.0f);
	settings.max_blur_length = override->get_max_blur_length();
	settings.samples = _get_motion_blur_samples(override->get_quality());
	settings.camera_motion = override->is_camera_motion();
	settings.object_motion = override->is_object_motion();
	p_state.motion_blur->set_settings(settings);

	// Motion vectors for objects only exist in the Forward+ renderer, and only cost something while an effect asks for them.
	const bool forward_plus = RenderingServer::get_singleton()->get_current_rendering_method() == "forward_plus";
	const bool needs_vectors = forward_plus && settings.object_motion;
	if (p_state.motion_blur->get_needs_motion_vectors() != needs_vectors) {
		p_state.motion_blur->set_needs_motion_vectors(needs_vectors);
	}
	if (!p_state.motion_blur_active) {
		p_state.motion_blur->set_enabled(true);
		p_state.motion_blur_active = true;
	}
	return true;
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
