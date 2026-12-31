/**************************************************************************/
/*  post_process_motion_blur.h                                            */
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

#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"
#include "scene/resources/compositor.h"

class PostProcessShaderState;
class UniformSetCacheRD;

// Motion blur as a compositor effect after anti-aliasing and upscaling (before tone mapping), see
// post_process_motion_blur.glsl for the method. Internal: PostProcess creates one per camera while a volume asks for
// motion blur, and feeds it the blended settings every frame.
class PostProcessMotionBlurEffect : public CompositorEffect {
	GDCLASS(PostProcessMotionBlurEffect, CompositorEffect);

public:
	struct Settings {
		// Blur length as a fraction of the movement during one frame: shutter angle / 360 times the intensity.
		float scale = 0.0f;
		// Longest blur in fractions of the image height.
		float max_blur_length = 0.05f;
		int samples = 10;
		bool camera_motion = true;
		bool object_motion = true;
	};

private:
	// Matches FrameData in post_process_motion_blur.glsl (std140).
	struct FrameData {
		float reprojection[16];
		float inv_projection[16];
		float sizes[4];
		float blur[4];
		int32_t config[4];
	};

	Mutex mutex; // The settings are set on the main thread and read on the render thread.
	Settings settings;
	SafeFlag cut_requested;
	LocalVector<RID> frame_buffers; // Render thread. One uniform buffer per view.

	// What the camera did last frame as this effect saw it; a mismatch with what the renderer reports as the previous
	// frame means the motion vectors do not describe the step from the last image to this one (a camera cut).
	bool has_last_camera = false;
	uint64_t last_frame = UINT64_MAX; // The frame the decision below was made in (a viewport may render twice in one frame).
	bool last_frame_was_cut = false;
	Transform3D last_camera_transform;
	Projection last_camera_projection;

	bool warned_unsupported = false;

	static void _free_buffers(const Array &p_buffers);
	void _render(int p_effect_callback_type, const RenderData *p_render_data);

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_settings(const Settings &p_settings);
	// The next image is not blurred and the blur starts again from the one after (teleport, scene change).
	void request_cut();

	PostProcessMotionBlurEffect();
	~PostProcessMotionBlurEffect();
};
