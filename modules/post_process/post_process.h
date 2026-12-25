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
#include "scene/resources/compositor.h"

// Blends the post-processing volumes around each camera and hands the result to the renderer.
class PostProcess : public Object {
	GDCLASS(PostProcess, Object);

	static PostProcess *singleton;

	struct CameraState {
		ObjectID camera_id;
		Ref<Compositor> compositor; // Ours: the camera's own effects plus the post-processing effect.
		Ref<PostProcessCompositorEffect> effect;
		Ref<PostProcessProfile> blended;
		Ref<Compositor> user_compositor; // What the camera used before (may be null).
		bool seen = false;
		bool attached = false;
		bool enabled = false;
	};

	bool enabled = true;
	bool warned_renderer = false;
	LocalVector<PostProcessVolume3D *> volumes;
	HashMap<ObjectID, CameraState> cameras;

	void _update();
	void _update_camera(Camera3D *p_camera, const LocalVector<PostProcessVolume3D *> &p_volumes);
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

	void set_enabled(bool p_enabled);
	bool is_enabled() const;

	// Blends p_volumes at p_position into p_result (which is reset first).
	static void blend_volumes(const LocalVector<PostProcessVolume3D *> &p_volumes, const Vector3 &p_position, const Ref<PostProcessProfile> &p_result);
	Ref<PostProcessProfile> get_blended_profile(const Vector3 &p_position) const;

	PostProcess();
	~PostProcess();
};
