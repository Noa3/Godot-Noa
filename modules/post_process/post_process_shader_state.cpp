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

	Vector<String> god_rays_modes;
	god_rays_modes.push_back("\n#define MODE_SHAFTS\n");
	god_rays_shader.initialize(god_rays_modes);
	god_rays_version = god_rays_shader.version_create();
	for (int i = 0; i < GOD_RAYS_MAX; i++) {
		god_rays_pipelines[i] = RD::get_singleton()->compute_pipeline_create(god_rays_shader.version_get_shader(god_rays_version, i));
	}

	Vector<String> god_rays_shadow_modes;
	god_rays_shadow_modes.push_back("\n#define MODE_SHAFTS\n");
	god_rays_shadow_modes.push_back("\n#define MODE_BLUR\n");
	god_rays_shadow_shader.initialize(god_rays_shadow_modes);
	god_rays_shadow_version = god_rays_shadow_shader.version_create();
	for (int i = 0; i < GOD_RAYS_SHADOW_MAX; i++) {
		god_rays_shadow_pipelines[i] = RD::get_singleton()->compute_pipeline_create(god_rays_shadow_shader.version_get_shader(god_rays_shadow_version, i));
	}

	// The raster pass that adds the shafts: additive blending of the colour, the alpha stays as it is.
	Vector<String> god_rays_blend_modes;
	god_rays_blend_modes.push_back("\n#define MODE_SCREEN\n");
	god_rays_blend_modes.push_back("\n#define MODE_SHADOW\n");
	god_rays_blend_shader.initialize(god_rays_blend_modes);
	god_rays_blend_version = god_rays_blend_shader.version_create();
	RD::PipelineColorBlendState additive = RD::PipelineColorBlendState::create_disabled();
	additive.attachments.write[0].enable_blend = true;
	additive.attachments.write[0].src_color_blend_factor = RD::BLEND_FACTOR_ONE;
	additive.attachments.write[0].dst_color_blend_factor = RD::BLEND_FACTOR_ONE;
	additive.attachments.write[0].src_alpha_blend_factor = RD::BLEND_FACTOR_ZERO;
	additive.attachments.write[0].dst_alpha_blend_factor = RD::BLEND_FACTOR_ONE;
	for (int i = 0; i < GOD_RAYS_BLEND_MAX; i++) {
		god_rays_blend_pipelines[i].setup(god_rays_blend_shader.version_get_shader(god_rays_blend_version, i), RD::RENDER_PRIMITIVE_TRIANGLES, RD::PipelineRasterizationState(), RD::PipelineMultisampleState(), RD::PipelineDepthStencilState(), additive, 0);
	}

	// The same settings as the sampler of the scene shaders for the directional shadow atlas.
	RD::SamplerState compare;
	compare.mag_filter = RD::SAMPLER_FILTER_LINEAR;
	compare.min_filter = RD::SAMPLER_FILTER_LINEAR;
	compare.enable_compare = true;
	compare.compare_op = RD::COMPARE_OP_GREATER;
	shadow_sampler = RD::get_singleton()->sampler_create(compare);
}

PostProcessShaderState::~PostProcessShaderState() {
	shader.version_free(version);
	exposure_shader.version_free(exposure_version);
	god_rays_shader.version_free(god_rays_version);
	god_rays_shadow_shader.version_free(god_rays_shadow_version);
	god_rays_blend_shader.version_free(god_rays_blend_version);
	RD::get_singleton()->free_rid(shadow_sampler);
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
