/**************************************************************************/
/*  post_process_shader_state.cpp                                         */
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

#include "post_process_shader_state.h"

#include "core/object/callable_mp.h"
#include "servers/rendering/rendering_server.h"

PostProcessShaderState *PostProcessShaderState::singleton = nullptr;

PostProcessShaderState::PostProcessShaderState() {
	Vector<String> modes;
	modes.push_back("");
	modes.push_back("\n#define MODE_COPY\n");
	shader.initialize(modes);

	version = shader.version_create();
	for (int i = 0; i < MODE_MAX; i++) {
		pipelines[i] = RD::get_singleton()->compute_pipeline_create(shader.version_get_shader(version, i));
	}

	Vector<String> exposure_modes;
	exposure_modes.push_back("\n#define MODE_DOWNSAMPLE\n");
	exposure_modes.push_back("\n#define MODE_BLUR\n");
	exposure_modes.push_back("\n#define MODE_REFERENCE\n");
	exposure_modes.push_back("\n#define MODE_APPLY\n");
	exposure_shader.initialize(exposure_modes);
	exposure_version = exposure_shader.version_create();
	for (int i = 0; i < EXPOSURE_MAX; i++) {
		exposure_pipelines[i] = RD::get_singleton()->compute_pipeline_create(exposure_shader.version_get_shader(exposure_version, i));
	}
}

// The motion blur shaders are only compiled when a camera really uses motion blur.
void PostProcessShaderState::_ensure_motion_blur() {
	if (motion_blur_version.is_valid()) {
		return;
	}
	Vector<String> motion_blur_modes;
	motion_blur_modes.push_back("\n#define MODE_PREPARE\n");
	motion_blur_modes.push_back("\n#define MODE_PREPARE_CAMERA\n");
	motion_blur_modes.push_back("\n#define MODE_TILE_HORIZONTAL\n");
	motion_blur_modes.push_back("\n#define MODE_TILE_VERTICAL\n");
	motion_blur_modes.push_back("\n#define MODE_NEIGHBOR\n");
	motion_blur_modes.push_back("\n#define MODE_GATHER\n");
	motion_blur_modes.push_back("\n#define MODE_COPY\n");
	motion_blur_shader.initialize(motion_blur_modes);
	motion_blur_version = motion_blur_shader.version_create();
	for (int i = 0; i < MOTION_BLUR_MAX; i++) {
		motion_blur_pipelines[i] = RD::get_singleton()->compute_pipeline_create(motion_blur_shader.version_get_shader(motion_blur_version, i));
	}
}

// Likewise the depth of field shaders.
void PostProcessShaderState::_ensure_depth_of_field() {
	if (depth_of_field_version.is_valid()) {
		return;
	}
	Vector<String> modes;
	modes.push_back("\n#define MODE_PREPARE\n");
	modes.push_back("\n#define MODE_TILE_HORIZONTAL\n");
	modes.push_back("\n#define MODE_TILE_VERTICAL\n");
	modes.push_back("\n#define MODE_NEIGHBOR\n");
	modes.push_back("\n#define MODE_GATHER\n");
	modes.push_back("\n#define MODE_EXTRACT\n");
	modes.push_back("\n#define MODE_SPLAT\n");
	modes.push_back("\n#define MODE_RESOLVE\n");
	modes.push_back("\n#define MODE_COMPOSITE\n");
	modes.push_back("\n#define MODE_COPY\n");
	depth_of_field_shader.initialize(modes);
	depth_of_field_version = depth_of_field_shader.version_create();
	for (int i = 0; i < DEPTH_OF_FIELD_MAX; i++) {
		depth_of_field_pipelines[i] = RD::get_singleton()->compute_pipeline_create(depth_of_field_shader.version_get_shader(depth_of_field_version, i));
	}
}

PostProcessShaderState::~PostProcessShaderState() {
	shader.version_free(version);
	exposure_shader.version_free(exposure_version);
	if (motion_blur_version.is_valid()) {
		motion_blur_shader.version_free(motion_blur_version);
	}
	if (depth_of_field_version.is_valid()) {
		depth_of_field_shader.version_free(depth_of_field_version);
	}
}

PostProcessShaderState *PostProcessShaderState::get_or_create() {
	if (!singleton) {
		singleton = memnew(PostProcessShaderState);
	}
	return singleton;
}

void PostProcessShaderState::_free_on_render_thread() {
	if (singleton) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

void PostProcessShaderState::release() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs) {
		rs->call_on_render_thread(callable_mp_static(&PostProcessShaderState::_free_on_render_thread));
	}
}
