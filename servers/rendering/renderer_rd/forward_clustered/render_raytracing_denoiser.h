/**************************************************************************/
/*  render_raytracing_denoiser.h                                          */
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

#include "core/math/projection.h"
#include "core/object/ref_counted.h"
#include "core/templates/hash_map.h"
#include "servers/rendering/renderer_rd/shaders/raytracing/pt_denoise.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"
#include "servers/rendering/rendering_device.h"

class RenderDataRD;

// Vendor-neutral denoiser for the path tracer: temporal accumulation with reprojection, then an a-trous wavelet
// filter guided by depth, normal and luminance variance. It works on irradiance (radiance divided by the albedo
// guides), so textures stay sharp. Used whenever DLSS Ray Reconstruction is not doing the job (any GPU, any OS).
class RenderRaytracingDenoiser {
public:
	struct Inputs {
		RID noisy_color; // RGBA16F radiance of the path tracer.
		RID ndc_depth; // R32F, 0 for sky.
		RID normal_roughness; // World normal in rgb (zero for sky), roughness in a.
		RID diffuse_albedo;
		RID specular_albedo;
		RID velocity; // RG16F, previous uv minus current uv.
		RID specular_velocity;
	};

	RenderRaytracingDenoiser();
	~RenderRaytracingDenoiser();

	// Denoises p_inputs into the returned texture (owned by the render buffers). Returns an invalid RID if it cannot run.
	RID process(RenderSceneBuffersRD *p_render_buffers, const RenderDataRD *p_render_data, const Inputs &p_inputs);
	// Frees the history of a view that no longer uses the denoiser, so it starts clean when it is used again.
	void free_buffers(RenderSceneBuffersRD *p_render_buffers);

private:
	enum Mode {
		MODE_LINEARIZE,
		MODE_TEMPORAL,
		MODE_ATROUS,
		MODE_TEMPORAL_STABLE, // Same as MODE_TEMPORAL with the second, short history.
		MODE_MAX,
	};

	struct PushConstant {
		int32_t size[2];
		int32_t step_size;
		int32_t final_pass;
		float max_history;
		float luminance_sigma;
		float spatial_strength;
		int32_t kernel_radius;
	};

	PtDenoiseShaderRD shader;
	RID shader_version;
	RID shader_rid[MODE_MAX];
	RID pipeline[MODE_MAX];


	// Frame each view last used the denoiser: a gap (mode switched off and on, view hidden) drops the history.
	HashMap<RenderSceneBuffersRD *, uint64_t> last_frame;

	void _ensure_buffers(RenderSceneBuffersRD *p_render_buffers);
	void _ensure_short_history(RenderSceneBuffersRD *p_render_buffers);
};
