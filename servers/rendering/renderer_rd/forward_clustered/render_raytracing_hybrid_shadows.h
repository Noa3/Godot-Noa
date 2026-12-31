/**************************************************************************/
/*  render_raytracing_hybrid_shadows.h                                    */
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
#include "servers/rendering/renderer_rd/shaders/raytracing/hybrid_shadows.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"
#include "servers/rendering/rendering_device.h"
#include "servers/rendering/rt_scene_request.h"

namespace RendererSceneRenderImplementation {

// Ray-traced shadows of the hybrid mode (RAYTRACING_MODE_HYBRID), see docs/godot-noa/HYBRID_RAYTRACING.md.
// One visibility texture (RGBA8) holds the shadow of up to four lights, one per channel. The forward shader reads it
// for every light whose LightData::rt_shadow is not zero and skips the shadow map, the contact shadow and the far shadow.
class RTHybridShadows {
public:
	static constexpr int MAX_LIGHTS = 4;

	struct Light {
		bool directional = true;
		Vector3 position_or_direction; // World. Directional: towards the light.
		float size = 0.0f; // Directional: tangent of the angular radius. Positional: radius of the light in meters.
		float range = 0.0f; // Positional lights only.
	};

	struct Inputs {
		Ref<RenderSceneBuffersRD> render_buffers;
		RTSceneInfo scene;
		RID normal_roughness; // The rasterizer's view space normal and encoded roughness.
		Projection projection; // View to clip (with the depth correction the SSR uses).
		Transform3D cam_transform;
		LocalVector<Light> lights; // Channel i belongs to lights[i].
		uint64_t frame = 0;
	};

	static bool is_supported();
	bool initialize();
	bool is_ready() const { return pipeline_trace.is_valid() && pipeline_resolve.is_valid(); }
	// Traces and filters. The result is the render buffers' RB_SCOPE_RT_HYBRID "shadow" texture.
	bool process(const Inputs &p_inputs);
	~RTHybridShadows();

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
		float lights[MAX_LIGHTS * 8];
		int32_t size[2];
		uint32_t frame_index;
		uint32_t history_valid;
		uint32_t light_count;
		uint32_t pad[3];
	};

	HybridShadowsShaderRD shader;
	RID shader_version;
	RID shader_trace;
	RID shader_resolve;
	RID pipeline_trace;
	RID pipeline_resolve;
	RID params_ubo;
	RID bindless_set;
	uint64_t bindless_version = 0;
	HashMap<const RenderSceneBuffersRD *, HistoryState> history;
};

} // namespace RendererSceneRenderImplementation
