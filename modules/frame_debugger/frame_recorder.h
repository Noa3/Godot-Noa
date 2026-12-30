/**************************************************************************/
/*  frame_recorder.h                                                      */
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

#include "frame_capture.h"

#include "core/os/mutex.h"
#include "core/templates/safe_refcount.h"
#include "servers/rendering/rendering_device_observer.h"

class FrameDebugger;

// Listens to RenderingDevice and writes down one frame when asked. Runs on the rendering thread.
class FrameRecorder : public RenderingDeviceObserver {
	struct State {
		bool valid = false;
		RID pipeline;
		RID shader;
		RID vertex_array;
		RID index_array;
		RID sets[MAX_SETS];
		uint32_t push_hash = 0;
		Rect2i scissor;
		Rect2i viewport;
	};

	FrameDebugger *debugger = nullptr;
	SafeFlag capture_requested;

	// A picture of the render target after a pass (or after the first draw calls of a pass) was requested.
	Mutex image_mutex;
	bool image_requested = false;
	int requested_step = 0;
	int requested_limit = -1;

	// Only used on the rendering thread while a frame is recorded.
	FrameCapture capture;
	Vector<String> labels;
	HashMap<RID, int> shader_names;
	int current_step = -1;
	int subpass = 0;
	State previous;
	uint32_t push_hash = 0;
	Rect2i scissor;
	Rect2i viewport;

	// While a picture is recorded (rendering thread).
	bool image_mode = false;
	bool image_done = false;
	int target_step = 0;
	int target_limit = -1;
	int list_first_step = -1;
	Vector<Attachment> list_attachments;

	void _read_image(RenderingDevice *p_rd);
	void _deliver_image(const Vector<uint8_t> &p_png, const String &p_note);
	String _get_label_path() const;
	int _get_shader_name(RenderingDevice *p_rd, RID p_shader);
	void _begin_step(FrameCapture::StepKind p_kind);

public:
	void request_capture() { capture_requested.set(); }
	bool is_capture_requested() const { return capture_requested.is_set(); }
	void request_image(int p_step, int p_draw_limit);

	virtual bool frame_begin() override;
	virtual void frame_end(RenderingDevice *p_rd) override;
	virtual void label_begin(const Span<char> &p_label) override;
	virtual void label_end() override;
	virtual void draw_list_begin(RenderingDevice *p_rd, const DrawListInfo &p_info) override;
	virtual void draw_list_next_subpass() override;
	virtual void draw_list_set_push_constant(const void *p_data, uint32_t p_size) override;
	virtual void draw_list_set_scissor(const Rect2i &p_rect) override;
	virtual void draw_list_set_viewport(const Rect2i &p_rect) override;
	virtual bool draw_list_draw(RenderingDevice *p_rd, const DrawInfo &p_info) override;
	virtual void draw_list_end(RenderingDevice *p_rd) override;
	virtual void compute_list_begin() override;
	virtual void compute_list_dispatch(RenderingDevice *p_rd, const ComputeInfo &p_info) override;
	virtual void compute_list_end() override;

	explicit FrameRecorder(FrameDebugger *p_debugger) :
			debugger(p_debugger) {}
};
