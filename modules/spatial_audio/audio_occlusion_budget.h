/**************************************************************************/
/*  audio_occlusion_budget.h                                              */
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

#include "core/typedefs.h"

// The number of physics queries that the occlusion nodes may use per physics frame, shared by all of them
// (project setting audio/occlusion/max_queries_per_frame). Nodes that find the budget empty keep their last value
// and try again in a later frame, so a scene with many sources never costs more than the budget.
class AudioOcclusionBudget {
	static inline uint64_t frame = UINT64_MAX;
	static inline int used = 0;
	static inline int used_for_refresh = 0;
	static inline float frames_between_updates = 1.0f;

	static void _begin_frame();
	static inline int node_count = 0;

public:
	static void register_node() { node_count++; }
	static void unregister_node() { node_count = MAX(0, node_count - 1); }

	// Tries to use `p_queries` queries in the current physics frame. `p_refresh` is true for a sound that
	// already has a value and only wants a newer one.
	static bool try_use(int p_queries, bool p_refresh);
	// Physics frames between two updates of one node so that all nodes together stay inside the budget.
	static int get_update_interval(int p_queries_per_update);
};
