/**************************************************************************/
/*  rendering_device_observer.h                                           */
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

#ifdef DEBUG_ENABLED

#include "core/math/rect2i.h"
#include "core/string/ustring.h"
#include "core/templates/rid.h"
#include "core/templates/span.h"
#include "core/templates/vector.h"
#include "servers/rendering/rendering_device_commons.h"

class RenderingDevice;

// Lets a debugging tool (the Frame Debugger) watch the commands that RenderingDevice receives during one frame.
// Only exists in editor and debug builds. In release builds the whole thing, including every hook call in
// RenderingDevice, is compiled out. All methods are called on the thread that submits the rendering commands.
class RenderingDeviceObserver {
public:
	static const uint32_t MAX_SETS = RenderingDeviceCommons::MAX_UNIFORM_SETS;

	struct Attachment {
		RID texture;
		RenderingDeviceCommons::DataFormat format = RenderingDeviceCommons::DATA_FORMAT_MAX;
		const char *format_name = "";
		RenderingDeviceCommons::TextureSamples samples = RenderingDeviceCommons::TEXTURE_SAMPLES_1;
		uint32_t width = 0;
		uint32_t height = 0;
		bool is_depth_stencil = false;
		bool is_color = false;
		bool cleared = false;
	};

	struct DrawListInfo {
		Rect2i region;
		Vector<Attachment> attachments;
	};

	struct DrawInfo {
		RID pipeline;
		RID shader;
		RID vertex_array;
		RID index_array;
		RID sets[MAX_SETS];
		uint32_t set_count = 0;
		uint32_t vertex_count = 0; // Vertices of the bound array, or procedural vertices.
		uint32_t index_count = 0; // Indices of the bound index array when the draw is indexed.
		uint32_t instances = 1;
		uint32_t primitive_divisor = 3; // Indices per primitive (3 = triangles).
		bool indexed = false;
		bool indirect = false;
		Rect2i viewport;
	};

	struct ComputeInfo {
		RID pipeline;
		RID shader;
		RID sets[MAX_SETS];
		uint32_t set_count = 0;
		uint32_t groups[3] = { 0, 0, 0 };
	};

	virtual ~RenderingDeviceObserver() {}

	// Called once per frame after the new frame has started. Returns true to record the frame that is starting.
	virtual bool frame_begin() = 0;
	// Called at the end of a recorded frame, before the commands are submitted.
	virtual void frame_end(RenderingDevice *p_rd) = 0;

	virtual void label_begin(const Span<char> &p_label) = 0;
	virtual void label_end() = 0;

	virtual void draw_list_begin(RenderingDevice *p_rd, const DrawListInfo &p_info) = 0;
	virtual void draw_list_next_subpass() = 0;
	virtual void draw_list_set_push_constant(const void *p_data, uint32_t p_size) = 0;
	virtual void draw_list_set_scissor(const Rect2i &p_rect) = 0;
	virtual void draw_list_set_viewport(const Rect2i &p_rect) = 0;
	// Returns false to skip this draw call.
	virtual bool draw_list_draw(RenderingDevice *p_rd, const DrawInfo &p_info) = 0;
	// Called after the draw list was finished, so textures it wrote to can be read back.
	virtual void draw_list_end(RenderingDevice *p_rd) = 0;

	virtual void compute_list_begin() = 0;
	virtual void compute_list_dispatch(RenderingDevice *p_rd, const ComputeInfo &p_info) = 0;
	virtual void compute_list_end() = 0;
};

#endif // DEBUG_ENABLED
