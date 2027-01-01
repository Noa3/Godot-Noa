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

#include "servers/rendering/renderer_rd/pipeline_cache_rd.h"
#include "servers/rendering/rendering_device.h"

#include "modules/post_process/post_process.glsl.gen.h"
#include "modules/post_process/post_process_exposure.glsl.gen.h"
#include "modules/post_process/post_process_god_rays.glsl.gen.h"
#include "modules/post_process/post_process_god_rays_blend.glsl.gen.h"
#include "modules/post_process/post_process_god_rays_shadow.glsl.gen.h"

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

	// The pass of the light shafts that looks at the screen (post_process_god_rays.glsl).
	enum GodRaysMode {
		GOD_RAYS_SHAFTS,
		GOD_RAYS_MAX
	};

	// The passes of the light shafts that follow the shadow map of the sun (post_process_god_rays_shadow.glsl).
	enum GodRaysShadowMode {
		GOD_RAYS_SHADOW_SHAFTS,
		GOD_RAYS_SHADOW_BLUR,
		GOD_RAYS_SHADOW_MAX
	};

	// The raster pass that adds either kind of shafts to the image by blending (post_process_god_rays_blend.glsl).
	enum GodRaysBlendMode {
		GOD_RAYS_BLEND_SCREEN,
		GOD_RAYS_BLEND_SHADOW,
		GOD_RAYS_BLEND_MAX
	};

private:
	PostProcessShaderRD shader;
	RID version;
	RID pipelines[MODE_MAX];
	PostProcessExposureShaderRD exposure_shader;
	RID exposure_version;
	RID exposure_pipelines[EXPOSURE_MAX];
	PostProcessGodRaysShaderRD god_rays_shader;
	RID god_rays_version;
	RID god_rays_pipelines[GOD_RAYS_MAX];
	PostProcessGodRaysShadowShaderRD god_rays_shadow_shader;
	RID god_rays_shadow_version;
	RID god_rays_shadow_pipelines[GOD_RAYS_SHADOW_MAX];
	PostProcessGodRaysBlendShaderRD god_rays_blend_shader;
	RID god_rays_blend_version;
	PipelineCacheRD god_rays_blend_pipelines[GOD_RAYS_BLEND_MAX];
	RID shadow_sampler; // Compares the depth of a point with a shadow map, as the renderers do.

	static PostProcessShaderState *singleton;

	static void _free_on_render_thread();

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
	RID get_god_rays_shader(GodRaysMode p_mode) { return god_rays_shader.version_get_shader(god_rays_version, p_mode); }
	RID get_god_rays_pipeline(GodRaysMode p_mode) const { return god_rays_pipelines[p_mode]; }
	RID get_god_rays_shadow_shader(GodRaysShadowMode p_mode) { return god_rays_shadow_shader.version_get_shader(god_rays_shadow_version, p_mode); }
	RID get_god_rays_shadow_pipeline(GodRaysShadowMode p_mode) const { return god_rays_shadow_pipelines[p_mode]; }
	RID get_shadow_sampler() const { return shadow_sampler; }
	RID get_god_rays_blend_shader(GodRaysBlendMode p_mode) { return god_rays_blend_shader.version_get_shader(god_rays_blend_version, p_mode); }
	RID get_god_rays_blend_pipeline(GodRaysBlendMode p_mode, RD::FramebufferFormatID p_format) { return god_rays_blend_pipelines[p_mode].get_render_pipeline(RD::INVALID_ID, p_format); }
};
