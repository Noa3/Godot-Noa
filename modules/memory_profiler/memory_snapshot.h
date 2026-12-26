/**************************************************************************/
/*  memory_snapshot.h                                                     */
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

#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

// A picture of how much memory a running game uses, split by resource and type. Taken in the game, shown and compared in the editor.
// Sizes are estimates: CPU bytes count the data a resource holds (arrays, strings, image data), GPU bytes come from the
// rendering server (textures and meshes). Engine internals that no resource owns show up as "unattributed".
struct MemorySnapshot {
	enum Kind {
		KIND_RESOURCE = 0, // One resource, big enough or with a path. name is the path or a built-in description.
		KIND_RESOURCE_GROUP = 1, // Many small or empty resources of one type, summed up.
		KIND_NODES = 2, // Nodes of one type that are part of the scene tree.
		KIND_ORPHAN_NODES = 3, // Nodes of one type that are in no tree and have no parent.
		KIND_GPU_ONLY = 4, // Textures and meshes in the rendering server that no resource owns (viewports, internals).
	};

	static const int ROW_STRIDE = 7;

	struct Row {
		int name = -1; // Index into strings.
		int type = -1; // Index into strings.
		Kind kind = KIND_RESOURCE;
		int64_t count = 1;
		int64_t refs = 0; // Reference count of a resource.
		int64_t cpu_bytes = 0;
		int64_t gpu_bytes = 0;
	};

	// Whether a row appears in the other snapshot, for compare().
	enum Change {
		CHANGE_SAME,
		CHANGE_NEW,
		CHANGE_REMOVED,
		CHANGE_GREW,
		CHANGE_SHRANK,
	};

	struct Difference {
		String name;
		String type;
		Kind kind = KIND_RESOURCE;
		Change change = CHANGE_SAME;
		int64_t count_before = 0;
		int64_t count_after = 0;
		int64_t cpu_before = 0;
		int64_t cpu_after = 0;
		int64_t gpu_before = 0;
		int64_t gpu_after = 0;
		int64_t get_delta() const { return (cpu_after + gpu_after) - (cpu_before + gpu_before); }
	};

	Vector<String> strings;
	Vector<Row> rows;
	HashMap<String, int64_t> totals; // static_memory, static_peak, texture_mem, buffer_mem, video_mem, objects, nodes, orphan_nodes, resources, cpu_attributed, gpu_attributed, timestamp, frame

	int intern(const String &p_string);
	String get_string(int p_index) const;
	int64_t get_total(const String &p_key) const;

	// Walks all live objects. Must run on the main thread.
	static void collect(MemorySnapshot &r_snapshot);

	// Rows and totals that differ between the two snapshots, biggest growth first.
	static Vector<Difference> compare(const MemorySnapshot &p_before, const MemorySnapshot &p_after);

	Dictionary to_dictionary() const;
	static bool from_dictionary(const Dictionary &p_dict, MemorySnapshot &r_snapshot);
	Vector<uint8_t> to_packed_bytes() const;
	static bool from_packed_bytes(const Vector<uint8_t> &p_bytes, MemorySnapshot &r_snapshot);

private:
	HashMap<String, int> string_lookup;
};
