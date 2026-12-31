/**************************************************************************/
/*  virtual_shadow_mark.h                                                 */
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
#include "servers/rendering/renderer_rd/pipeline_cache_rd.h"
#include "servers/rendering/renderer_rd/shaders/effects/virtual_shadow_mark.glsl.gen.h"

namespace RendererRD {

// Godot-Noa: finds the pages of the sun's virtual shadow map that the depth buffer shows (design: docs/godot-noa/VIRTUAL_SHADOW_MAPS.md,
// stage 5). A compute shader looks at every few pixels of the depth buffer, works out the level and the page of the pixel's
// position and sets its bit in a buffer, which the light storage reads back a few frames later.
class VirtualShadowMark {
private:
	struct PushConstant {
		float inv_projection[16];
		int32_t screen_size[2];
		int32_t stride;
		uint32_t pad;
	};

	VirtualShadowMarkShaderRD shader;
	RID shader_version;
	RID pipeline;

public:
	// Look at one pixel in each stride x stride block.
	static constexpr int32_t STRIDE = 4;

	VirtualShadowMark();
	~VirtualShadowMark();

	// p_depth: the resolved depth buffer (reversed z). p_header_buffer: the buffer of the light storage with the header and the page table.
	// p_mark_buffer: cleared, one bit per page of each level's window.
	void mark(RID p_depth, RID p_header_buffer, RID p_mark_buffer, const Projection &p_inverse_projection, const Vector2i &p_screen_size);
};

} // namespace RendererRD
