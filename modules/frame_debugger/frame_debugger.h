/**************************************************************************/
/*  frame_debugger.h                                                      */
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

#include "core/object/object.h"

class FrameRecorder;

// Writes down what the renderer does during one frame. Only exists in the editor and in debug builds of a game.
class FrameDebugger : public Object {
	GDCLASS(FrameDebugger, Object);

	static inline FrameDebugger *singleton = nullptr;

	FrameRecorder *recorder = nullptr;
	bool requested_by_editor = false;
	bool image_requested_by_editor = false;

	static Error _parse_message(void *p_user, const String &p_msg, const Array &p_args, bool &r_captured);

protected:
	static void _bind_methods();

public:
	static FrameDebugger *get_singleton() { return singleton; }

	static void initialize();
	static void deinitialize();

	bool is_available() const;
	bool is_capture_pending() const;
	void request_capture();
	// Renders the next frame again and returns the render target after the given step (0-based, in the order of the capture)
	// and after the first p_draw_limit draw calls of that step. p_draw_limit -1 means the whole step.
	void request_step_image(int p_step, int p_draw_limit = -1);

	// Called on the main thread once the rendering thread finished recording.
	void _frame_captured(const Vector<uint8_t> &p_packed, int p_draw_calls, int p_passes);
	void _image_captured(int p_step, int p_draw_limit, const Vector<uint8_t> &p_png, const String &p_note);

	FrameDebugger();
	~FrameDebugger();
};
