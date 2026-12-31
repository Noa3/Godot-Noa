/**************************************************************************/
/*  frame_capture.h                                                       */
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

#include "core/io/compression.h"
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// What the Frame Debugger knows about one rendered frame: a list of steps (render passes and compute passes),
// each with its draw calls and, for every draw call, the reasons why it could not be merged into the one before it.
// The same structure is used in the game (to record) and in the editor (to show), and travels between them as a Dictionary.
struct FrameCapture {
	enum StepKind {
		STEP_DRAW_LIST = 0,
		STEP_COMPUTE = 1,
	};

	// Why a draw call starts a new batch instead of being merged into the previous one.
	enum BreakReason {
		BREAK_FIRST_IN_PASS = 1 << 0,
		BREAK_SHADER = 1 << 1, // A different shader.
		BREAK_PIPELINE_STATE = 1 << 2, // Same shader, but other blending, depth, culling or vertex layout.
		BREAK_VERTEX_ARRAY = 1 << 3, // Another mesh.
		BREAK_INDEX_ARRAY = 1 << 4,
		BREAK_PUSH_CONSTANT = 1 << 5, // Only per-draw values changed (for example the instance index).
		BREAK_SCISSOR = 1 << 6,
		BREAK_VIEWPORT = 1 << 7,
		BREAK_INDIRECT = 1 << 8, // The draw count comes from the GPU.
	};

	static const int DRAW_STRIDE = 8;
	static const int DISPATCH_STRIDE = 4;

	struct Draw {
		int shader = -1; // Index into strings.
		uint32_t vertex_count = 0;
		uint32_t index_count = 0;
		uint32_t instances = 1;
		uint64_t primitives = 0;
		uint32_t break_flags = 0;
		uint32_t set_mask = 0; // Bit n set: uniform set n differs from the previous draw call.
		bool indexed = false;
	};

	struct Dispatch {
		int shader = -1;
		uint32_t groups[3] = { 0, 0, 0 };
	};

	struct Step {
		StepKind kind = STEP_DRAW_LIST;
		int label = -1; // Index into strings. The path of the debug labels active when the pass began.
		int target = -1; // Index into strings. Description of the render target.
		int width = 0;
		int height = 0;
		bool has_color = false;
		bool has_depth = false;
		bool multisampled = false;
		Vector<Draw> draws;
		Vector<Dispatch> dispatches;
	};

	Vector<String> strings;
	Vector<Step> steps;
	String renderer; // Name of the rendering driver, for the title of the capture.
	uint64_t frame_index = 0;

	int intern(const String &p_string);
	String get_string(int p_index) const;

	// Totals for the summary line.
	int get_draw_call_count() const;
	uint64_t get_primitive_count() const;
	int get_pass_count() const;
	int get_dispatch_count() const;

	Dictionary to_dictionary() const;
	static bool from_dictionary(const Dictionary &p_dict, FrameCapture &r_capture);

	// Compressed form that is sent from the game to the editor (the debugger connection has a size limit per message).
	Vector<uint8_t> to_packed_bytes() const;
	static bool from_packed_bytes(const Vector<uint8_t> &p_bytes, FrameCapture &r_capture);

private:
	HashMap<String, int> string_lookup;
};
