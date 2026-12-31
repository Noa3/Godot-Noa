/**************************************************************************/
/*  post_process_shader_state.h                                           */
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

#include "servers/rendering/rendering_device.h"

#include "modules/post_process/post_process.glsl.gen.h"
#include "modules/post_process/post_process_depth_of_field.glsl.gen.h"
#include "modules/post_process/post_process_exposure.glsl.gen.h"
#include "modules/post_process/post_process_motion_blur.glsl.gen.h"

// The compiled compute shader and pipelines of the built-in effects. Created on first use on the render
// thread, freed (also on the render thread) when the module shuts down.
class PostProcessShaderState {
public:
	enum Mode {
		MODE_EFFECTS,
		MODE_COPY,
		MODE_MAX
	};

	// The passes of the local exposure (post_process_exposure.glsl).
	enum ExposureMode {
		EXPOSURE_DOWNSAMPLE,
		EXPOSURE_BLUR,
		EXPOSURE_REFERENCE,
		EXPOSURE_APPLY,
		EXPOSURE_MAX
	};

	// The passes of the motion blur (post_process_motion_blur.glsl).
	enum MotionBlurMode {
		MOTION_BLUR_PREPARE,
		MOTION_BLUR_PREPARE_CAMERA,
		MOTION_BLUR_TILE_HORIZONTAL,
		MOTION_BLUR_TILE_VERTICAL,
		MOTION_BLUR_NEIGHBOR,
		MOTION_BLUR_GATHER,
		MOTION_BLUR_COPY,
		MOTION_BLUR_MAX
	};

	// The passes of the layered depth of field (post_process_depth_of_field.glsl).
	enum DepthOfFieldMode {
		DEPTH_OF_FIELD_PREPARE,
		DEPTH_OF_FIELD_TILE_HORIZONTAL,
		DEPTH_OF_FIELD_TILE_VERTICAL,
		DEPTH_OF_FIELD_NEIGHBOR,
		DEPTH_OF_FIELD_GATHER,
		DEPTH_OF_FIELD_EXTRACT,
		DEPTH_OF_FIELD_SPLAT,
		DEPTH_OF_FIELD_RESOLVE,
		DEPTH_OF_FIELD_COMPOSITE,
		DEPTH_OF_FIELD_COPY,
		DEPTH_OF_FIELD_MAX
	};

private:
	PostProcessShaderRD shader;
	RID version;
	RID pipelines[MODE_MAX];
	PostProcessExposureShaderRD exposure_shader;
	RID exposure_version;
	RID exposure_pipelines[EXPOSURE_MAX];
	PostProcessMotionBlurShaderRD motion_blur_shader;
	RID motion_blur_version;
	RID motion_blur_pipelines[MOTION_BLUR_MAX];
	PostProcessDepthOfFieldShaderRD depth_of_field_shader;
	RID depth_of_field_version;
	RID depth_of_field_pipelines[DEPTH_OF_FIELD_MAX];

	static PostProcessShaderState *singleton;

	static void _free_on_render_thread();
	void _ensure_motion_blur();
	void _ensure_depth_of_field();

public:
	PostProcessShaderState();
	~PostProcessShaderState();

	// Render thread only.
	static PostProcessShaderState *get_or_create();
	// Any thread. Schedules the release on the render thread.
	static void release();

	RID get_shader(Mode p_mode) { return shader.version_get_shader(version, p_mode); }
	RID get_pipeline(Mode p_mode) const { return pipelines[p_mode]; }
	RID get_exposure_shader(ExposureMode p_mode) { return exposure_shader.version_get_shader(exposure_version, p_mode); }
	RID get_exposure_pipeline(ExposureMode p_mode) const { return exposure_pipelines[p_mode]; }
	RID get_motion_blur_shader(MotionBlurMode p_mode) {
		_ensure_motion_blur();
		return motion_blur_shader.version_get_shader(motion_blur_version, p_mode);
	}
	RID get_motion_blur_pipeline(MotionBlurMode p_mode) {
		_ensure_motion_blur();
		return motion_blur_pipelines[p_mode];
	}
	RID get_depth_of_field_shader(DepthOfFieldMode p_mode) {
		_ensure_depth_of_field();
		return depth_of_field_shader.version_get_shader(depth_of_field_version, p_mode);
	}
	RID get_depth_of_field_pipeline(DepthOfFieldMode p_mode) {
		_ensure_depth_of_field();
		return depth_of_field_pipelines[p_mode];
	}
};
