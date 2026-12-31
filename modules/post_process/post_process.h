/**************************************************************************/
/*  post_process.h                                                        */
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

#pragma once

#include "post_process_compositor.h"
#include "post_process_depth_of_field.h"
#include "post_process_motion_blur.h"
#include "post_process_profile.h"
#include "post_process_volume.h"

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "scene/3d/camera_3d.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/compositor.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"

struct PostProcessVolumeWeight {
	PostProcessVolume3D *volume = nullptr;
	float weight = 0.0f;
	int order = 0;
};

// Blends the post-processing volumes around each camera and hands the result to the renderer.
class PostProcess : public Object {
	GDCLASS(PostProcess, Object);

	static PostProcess *singleton;

	// One user-made post_process shader on one camera, with the parameters blended from the volumes around it.
	struct ShaderEntry {
		Ref<Shader> shader;
		Ref<ShaderMaterial> material;
		HashMap<StringName, Variant> params;
		HashMap<StringName, Variant> applied;
		float intensity = 0.0f;
		bool seen = false;
	};

	struct CameraState {
		ObjectID camera_id;
		Ref<Compositor> compositor; // Ours: the camera's own effects plus the post-processing effect.
		Ref<PostProcessCompositorEffect> effect;
		Ref<PostProcessProfile> blended;
		Ref<PostProcessMotionBlurEffect> motion_blur; // Created when a volume first asks for motion blur.
		bool motion_blur_active = false;
		Ref<PostProcessDepthOfFieldEffect> depth_of_field; // Created when a volume first asks for the layered depth of field.
		bool depth_of_field_active = false;
		Ref<Compositor> user_compositor; // What the camera used before (may be null).
		bool seen = false;
		bool attached = false;
		bool enabled = false;
		// Ambient occlusion override: a copy of the Environment the camera renders with, with the occlusion values changed.
		Ref<Environment> ao_environment;
		Ref<Environment> ao_source; // The Environment the copy was made from.
		Ref<Environment> ao_user_environment; // What the camera itself has (may be null).
		bool ao_attached = false;
		bool ao_dirty = true;
		// Depth of field override: a copy of the CameraAttributes the camera renders with, with the depth of field values changed.
		Ref<CameraAttributes> dof_attributes;
		Ref<CameraAttributes> dof_source; // The CameraAttributes the copy was made from (null: made from nothing).
		Ref<CameraAttributes> dof_user_attributes; // What the camera itself has (may be null).
		bool dof_attached = false;
		bool dof_dirty = true;
		HashMap<Shader *, ShaderEntry> shader_entries;
		LocalVector<Shader *> shader_order; // The order the shaders run in.
	};

	bool enabled = true;
	bool motion_blur_enabled = true;
	bool warned_renderer = false;
	bool warned_environment = false;
	bool editor_preview = true;
	bool rd_supported = false;
	LocalVector<ObjectID> preview_cameras;
	LocalVector<PostProcessVolume3D *> volumes;
	HashMap<ObjectID, CameraState> cameras;

	void _update();

	void _update_camera(Camera3D *p_camera, const LocalVector<PostProcessVolume3D *> &p_volumes);
	bool _update_shader_effects(CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted);
	void _release_shader_effects(CameraState &p_state);
	void _update_ambient_occlusion(Camera3D *p_camera, CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted);
	void _release_ambient_occlusion(CameraState &p_state);
	void _update_depth_of_field(Camera3D *p_camera, CameraState &p_state);
	void _release_depth_of_field(CameraState &p_state);
	// Returns true if the motion blur effect has to be part of the camera's compositor.
	bool _update_motion_blur(Camera3D *p_camera, CameraState &p_state);
	int _get_motion_blur_samples(int p_quality) const;
	// Returns true if the layered depth of field effect has to be part of the camera's compositor.
	bool _update_layered_depth_of_field(Camera3D *p_camera, CameraState &p_state);
	// The quality level (1 to 4, Low to Ultra) an effect with the quality setting "Automatic" or a fixed one works at.
	int _resolve_quality_level(int p_quality) const;
	bool _depth_unavailable(Camera3D *p_camera) const;
	void _source_environment_changed();
	void _source_attributes_changed();
	void _release_camera(CameraState &p_state);
	void _release_all();
	bool _renderer_supported();

protected:
	static void _bind_methods();

public:
	static PostProcess *get_singleton() { return singleton; }

	static void register_volume(PostProcessVolume3D *p_volume);
	static void unregister_volume(PostProcessVolume3D *p_volume);
	static void idle_callback();

	// Editor only: cameras of the 3D editor viewports that show the volumes of the edited scene.
	void add_preview_camera(Camera3D *p_camera);
	void remove_preview_camera(Camera3D *p_camera);
	void set_editor_preview(bool p_enabled);
	bool is_editor_preview() const;

	void set_enabled(bool p_enabled);
	bool is_enabled() const;

	// The player's switch for motion blur: volumes can ask for it, the player decides whether it is drawn.
	void set_motion_blur_enabled(bool p_enabled);
	bool is_motion_blur_enabled() const;
	// Skips the blur for one image: call it when the camera jumps (teleport, cut to another shot).
	void reset_motion_blur();

	// Blends p_volumes at p_position into p_result (which is reset first).
	static void blend_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, const Ref<PostProcessProfile> &p_result);
	Ref<PostProcessProfile> get_blended_profile(const Vector3 &p_position) const;

	PostProcess();
	~PostProcess();
};
