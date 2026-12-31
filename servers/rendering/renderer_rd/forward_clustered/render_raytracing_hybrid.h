/**************************************************************************/
/*  render_raytracing_hybrid.h                                            */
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
#include "core/math/transform_3d.h"
#include "core/templates/hash_map.h"
#include "servers/rendering/renderer_rd/shaders/raytracing/hybrid_reflections.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rt_scene_request.h"

namespace RendererSceneRenderImplementation {

// Ray-traced reflections of the hybrid mode (RAYTRACING_MODE_HYBRID), see docs/godot-noa/HYBRID_RAYTRACING.md.
// Runs where the screen space reflections run and writes the same texture, so the forward shader is unchanged.
class RTHybridReflections {
public:
	struct Inputs {
		Ref<RenderSceneBuffersRD> render_buffers;
		RTSceneInfo scene;
		RID normal_roughness; // The rasterizer's view space normal and encoded roughness.
		RID sky_radiance; // Octahedral radiance map of the environment's sky (texture array or 2D, see use_octmap_array).
		bool use_octmap_array = true;
		float sky_border_size = 0.0f;
		float sky_energy = 1.0f;
		float max_roughness_lod = 0.0f;
		Projection projection; // View to clip (with the depth correction the SSR uses).
		Transform3D cam_transform;
		bool has_sun = false;
		Vector3 sun_direction; // World, towards the sun.
		Color sun_color; // Color times energy.
		Color ambient; // Color times energy; a = 1 when the ambient light comes from the sky.
		float max_roughness = 0.4f;
		bool ssr_ran = false;
		bool ssr_half_size = false; // rendering/environment/screen_space_reflection/half_size: the forward shader reads RB_FINAL.
		uint64_t frame = 0;
	};

	static bool is_supported();
	bool initialize();
	bool is_ready() const { return pipeline_trace[0].is_valid() && pipeline_resolve.is_valid(); }
	// Traces, filters and writes the SSR texture of the render buffers (view 0). Returns false if nothing was written.
	bool process(const Inputs &p_inputs);
	~RTHybridReflections();

private:
	struct HistoryState {
		uint64_t last_frame = 0;
		Size2i size;
		Projection prev_projection;
		Transform3D prev_transform;
	};

	struct ParamsUBO {
		float inv_projection[16];
		float view_to_world[16];
		float prev_world_to_clip[16];
		float sun_direction[4];
		float sun_color[4];
		float ambient[4];
		float sky[4];
		int32_t size[2];
		uint32_t frame_index;
		uint32_t history_valid;
		uint32_t ssr_ran;
		uint32_t ssr_half_size;
		uint32_t pad[2];
	};

	HybridReflectionsShaderRD shader;
	RID shader_version;
	RID shader_trace[2]; // [0] array radiance map, [1] 2D radiance map.
	RID shader_resolve;
	RID pipeline_trace[2];
	RID pipeline_resolve;
	RID params_ubo;
	RID bindless_set[2];
	uint64_t bindless_version[2] = { 0, 0 };
	HashMap<const RenderSceneBuffersRD *, HistoryState> history;
};

} // namespace RendererSceneRenderImplementation
