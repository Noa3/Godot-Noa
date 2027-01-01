/**************************************************************************/
/*  probe_light_meter.h                                                   */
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

#include "servers/rendering/renderer_rd/shaders/effects/probe_light_meter.glsl.gen.h"
#include "servers/rendering/renderer_rd/shaders/effects/probe_light_patch.glsl.gen.h"
#include "servers/rendering/rendering_device.h"

namespace RendererRD {

// Godot-Noa: the reference light of reflection probes. While a probe is captured the scene shader writes the luminance of the
// ambient light it shades into the alpha channel of the cubemap faces. measure() averages that over the whole sphere and stores
// it for the atlas layer of the probe; patch() copies the stored values into the reflection data buffer of the frame.
// Everything stays on the GPU, nothing is read back. See docs/godot-noa/PROBE_LOCAL_LIGHT.md.
class ProbeLightMeter {
public:
	ProbeLightMeter();
	~ProbeLightMeter();

	// A buffer with one float per atlas layer, zero filled.
	static RID create_buffer(uint32_t p_layer_count);
	// Averages the encoded alpha of the six faces of p_cube and stores it for p_layer.
	void measure(RID p_cube, RID p_buffer, uint32_t p_layer, uint32_t p_layer_count);
	// Writes the stored value of each entry of p_reflection_buffer (p_count entries of p_stride_bytes) into the float at p_target_offset_bytes.
	void patch(RID p_buffer, uint32_t p_layer_count, RID p_reflection_buffer, uint32_t p_count, uint32_t p_stride_bytes, uint32_t p_index_offset_bytes, uint32_t p_target_offset_bytes);

private:
	struct MeterPushConstant {
		uint32_t layer;
		uint32_t grid;
		uint32_t layer_count;
		uint32_t pad;
	};

	struct PatchPushConstant {
		uint32_t count;
		uint32_t stride;
		uint32_t index_offset;
		uint32_t target_offset;
		uint32_t layer_count;
		uint32_t pad0;
		uint32_t pad1;
		uint32_t pad2;
	};

	ProbeLightMeterShaderRD meter_shader;
	RID meter_version;
	RID meter_pipeline;
	ProbeLightPatchShaderRD patch_shader;
	RID patch_version;
	RID patch_pipeline;
	RID sampler;
};

} // namespace RendererRD
