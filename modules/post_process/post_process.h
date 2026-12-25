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
#include "post_process_profile.h"
#include "post_process_volume.h"

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "scene/3d/camera_3d.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/compositor.h"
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

	// Layers 21 to 24 are free in the editor and in the default camera masks.
	static constexpr uint32_t SHADER_LAYER_FIRST = 20;
	static constexpr uint32_t SHADER_LAYER_COUNT = 4;

	// One user-built shader effect on one camera: a full-screen quad drawn with the blended parameters.
	struct ShaderEntry {
		Ref<Shader> shader;
		Ref<ShaderMaterial> material;
		RID instance;
		RID scenario;
		HashMap<StringName, Variant> params;
		HashMap<StringName, Variant> applied;
		float intensity = 0.0f;
		bool has_intensity_uniform = false;
		bool seen = false;
	};

	struct CameraState {
		ObjectID camera_id;
		Ref<Compositor> compositor; // Ours: the camera's own effects plus the post-processing effect.
		Ref<PostProcessCompositorEffect> effect;
		Ref<PostProcessProfile> blended;
		Ref<Compositor> user_compositor; // What the camera used before (may be null).
		bool seen = false;
		bool attached = false;
		bool enabled = false;
		HashMap<Shader *, ShaderEntry> shader_entries;
		uint32_t layer_bit = 0; // Layer that only this camera sees its shader effects on (0 = none).
		uint32_t applied_cull_mask = 0; // The camera's own cull mask when layer_bit was added.
	};

	bool enabled = true;
	bool warned_renderer = false;
	bool editor_preview = true;
	bool rd_supported = false;
	LocalVector<ObjectID> preview_cameras;
	LocalVector<PostProcessVolume3D *> volumes;
	HashMap<ObjectID, CameraState> cameras;

	void _update();
	Ref<QuadMesh> quad_mesh;
	uint32_t used_layer_bits = 0;

	void _update_camera(Camera3D *p_camera, const LocalVector<PostProcessVolume3D *> &p_volumes);
	void _update_shader_effects(Camera3D *p_camera, CameraState &p_state, const LocalVector<PostProcessVolumeWeight> &p_weighted);
	void _free_shader_entry(ShaderEntry &p_entry);
	void _release_shader_effects(Camera3D *p_camera, CameraState &p_state);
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

	// Blends p_volumes at p_position into p_result (which is reset first).
	static void blend_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, const Ref<PostProcessProfile> &p_result);
	Ref<PostProcessProfile> get_blended_profile(const Vector3 &p_position) const;

	PostProcess();
	~PostProcess();
};
