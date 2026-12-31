/**************************************************************************/
/*  depth_pyramid.h                                                       */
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
#include "servers/rendering/renderer_rd/pipeline_deferred_rd.h"
#include "servers/rendering/renderer_rd/shaders/effects/depth_pyramid.glsl.gen.h"
#include "servers/rendering/renderer_rd/storage_rd/render_scene_buffers_rd.h"

namespace RendererRD {

// Depth pyramid (hierarchical depth, "Hi-Z") of the opaque depth of a frame, kept per render buffers.
//
// Typical use is occlusion culling with the previous frame's depth:
//   - A consumer calls request() every frame it needs the pyramid; nothing is built otherwise.
//   - build() runs after the opaque pass (Forward+) and keeps the last two pyramids per kind.
//   - get_texture() returns the most recently built one: at the start of a frame that is the previous
//     frame's, after build() it is the current frame's (so a second culling pass can use the new depth).
//   - Always check is_valid() first. It is false before the first build, after a resize, after
//     invalidate_all() (camera cut, floating origin shift) or when the pyramid is older than 2 frames.
//
// Layout: R32F, mip 0 at half the depth size (rounded down, at least 1), full mip chain, one layer per view.
// Depth convention: Godot's reversed Z (near = 1, far = 0). KIND_FARTHEST keeps the smallest depth of a
// region (for culling), KIND_NEAREST the largest (for screen space rays that need the closest surface).
class DepthPyramid {
public:
	enum Kind {
		KIND_FARTHEST,
		KIND_NEAREST,
		KIND_MAX,
	};

	static constexpr uint32_t MAX_VIEWS = 2;

	class Buffers : public RenderBufferCustomDataRD {
		GDCLASS(Buffers, RenderBufferCustomDataRD);

	public:
		Size2i size; // Size of mip 0.
		uint32_t mip_count = 0;
		uint32_t view_count = 0;
		bool created[KIND_MAX] = {};
		uint32_t latest[KIND_MAX] = {}; // Index (0/1) of the most recently built texture.
		uint64_t built_frame[KIND_MAX] = {}; // 0 = never built.
		uint64_t generation[KIND_MAX] = {};
		Projection view_projection[KIND_MAX][2][MAX_VIEWS]; // [kind][texture index][view].

		virtual void configure(RenderSceneBuffersRD *p_render_buffers) override;
		virtual void free_data() override;
	};

private:
	enum {
		MODE_NEAREST = 1,
		MODE_ODD_WIDTH = 2,
		MODE_ODD_HEIGHT = 4,
		MODE_MAX = 8,
	};

	struct PushConstant {
		int32_t dest_size[2];
		int32_t source_size[2];
	};

	DepthPyramidShaderRD shader;
	RID shader_version;
	PipelineDeferredRD pipelines[MODE_MAX];

	static uint64_t request_frame[KIND_MAX];
	static uint64_t invalidation_generation;

	static StringName _texture_name(Kind p_kind, uint32_t p_index);
	Ref<Buffers> _get_buffers(Ref<RenderSceneBuffersRD> p_render_buffers, bool p_create) const;

public:
	DepthPyramid();
	~DepthPyramid();

	// Ask for a pyramid kind. Valid for the current and the next frame.
	static void request(Kind p_kind);
	static bool is_requested(Kind p_kind);
	// Everything built so far becomes unusable (camera cut, world shifted by a floating origin).
	static void invalidate_all();

	// Builds the requested kinds from the (resolved) opaque depth. p_view_projections: one matrix per view,
	// the camera's view-projection used to render that depth.
	// p_force_mask: bit k builds kind k even when nobody requested it (a pass that needs the pyramid of the depth
	// drawn so far in this frame builds it itself; the end of frame build then replaces it).
	void build(Ref<RenderSceneBuffersRD> p_render_buffers, const Projection *p_view_projections, uint32_t p_view_count, uint32_t p_force_mask = 0);

	bool is_valid(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind) const;
	RID get_texture(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind) const; // All layers and mips.
	RID get_texture_slice(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind, uint32_t p_view, uint32_t p_mip = 0) const;
	Size2i get_size(Ref<RenderSceneBuffersRD> p_render_buffers) const; // Size of mip 0.
	uint32_t get_mip_count(Ref<RenderSceneBuffersRD> p_render_buffers) const;
	Projection get_view_projection(Ref<RenderSceneBuffersRD> p_render_buffers, Kind p_kind, uint32_t p_view) const;
};

} // namespace RendererRD
