/**************************************************************************/
/*  upscaler_plugin_effect.h                                              */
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
#include "servers/rendering/renderer_rd/shaders/effects/motion_vector_decode.glsl.gen.h"
#include "servers/rendering/upscaler_plugin.h"

namespace RendererRD {

// Per viewport state of a temporal upscaler that comes from an UpscalerPlugin (a downloadable package).
class UpscalerPluginContext {
public:
	struct Parameters {
		Size2i internal_size;
		Size2i target_size;
		uint32_t view = 0;
		RID color;
		RID depth;
		RID velocity;
		RID reactive;
		RID exposure;
		RID output;
		// Extra guide buffers by name (for example the ray reconstruction inputs).
		HashMap<String, RID> guides;
		float z_near = 0.0f;
		float z_far = 0.0f;
		float fovy = 0.0f;
		bool reverse_depth = true;
		Vector2 jitter;
		float delta_time = 0.0f;
		float sharpness = 0.0f;
		bool reset_accumulation = false;
		Projection reprojection;
		Projection cam_projection;
		Projection prev_cam_projection;
		Transform3D cam_transform;
		Transform3D prev_cam_transform;
	};

	Ref<UpscalerPlugin> plugin;
	int64_t handle = 0;
	bool needs_decoded_motion_vectors = true;
	Size2i render_size;
	Size2i target_size;

	// Frame data for the callback that runs inside the render graph, one slot per view.
	struct ViewSlot {
		UpscalerPluginContext *context = nullptr;
		Dictionary params;
	};
	Vector<ViewSlot> view_slots;

	~UpscalerPluginContext();
};

class UpscalerPluginEffect {
public:
	UpscalerPluginEffect();
	~UpscalerPluginEffect();

	// Returns null when the plugin refuses to create a context.
	UpscalerPluginContext *create_context(const Ref<UpscalerPlugin> &p_plugin, const Size2i &p_internal_size, const Size2i &p_target_size, uint32_t p_view_count);
	void upscale(UpscalerPluginContext *p_context, const UpscalerPluginContext::Parameters &p_params);
	bool is_ready(UpscalerPluginContext *p_context) const;

private:
	struct Shaders {
		MotionVectorDecodeShaderRD mvec_decode_shader;
		RID mvec_decode_version;
		RID mvec_decode_pipeline;
	} shaders;

	void _decode_motion_vectors(const UpscalerPluginContext::Parameters &p_params);
#ifdef DEBUG_ENABLED
	// Debug aid: writes every input of the plugin as a picture and prints its value ranges (see rendering/scaling_3d/debug/dump_plugin_inputs).
	// Compiled out of release templates.
	void _dump_inputs(const UpscalerPluginContext::Parameters &p_params);
	struct DumpStats {
		bool ok = false;
		int channels = 0;
		float mins[4] = {};
		float maxs[4] = {};
		float means[4] = {};
		int64_t non_finite = 0;
	};
	// p_absolute: the picture shows the values 0..1 as they are instead of stretching them to their own range.
	static DumpStats _dump_texture(const String &p_dir, int p_request, const String &p_name, RID p_texture, bool p_absolute = false);
	int last_dump_request = 0;
	// After a dump the output is filled with a known colour; the next frame writes it out again, so the dump shows
	// whether the plugin wrote the output at all and what it wrote.
	RID pending_output_dump;
	int pending_output_request = 0;
#endif // DEBUG_ENABLED
	static Dictionary _texture_info(RID p_texture, bool p_writable);
	static void _graph_callback(RenderingDeviceDriver *p_driver, RDD::CommandBufferID p_command_buffer, void *p_userdata);
};

} // namespace RendererRD
