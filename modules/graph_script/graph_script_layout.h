/**************************************************************************/
/*  graph_script_layout.h                                                 */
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

#include "graph_script_model.h"

#include "core/variant/dictionary.h"

// Remembers where the user put the nodes of a graph, in a text file next to the script:
// `player.gd` gets `player.gd.layout`. The file is only written when a node was moved by hand
// and holds nothing but those positions, so it is small, readable and fine to keep in Git.
// The `.gd` file stays the only source of what the script does. The layout file is not a
// resource, so it is not part of an exported game.
//
// A node is found again by where it stands in its function (line offset from the start of
// the function, column and title), not by a number. Lines added above the function do not
// matter. If the code of the function changes, nodes whose place changed fall back to the
// automatic layout.
class GraphScriptLayout {
public:
	static String get_layout_path(const String &p_script_path);

	// "3:2:var x", stable while the function is not edited.
	static String node_key(const GraphScriptFunction &p_function, const GraphScriptNode &p_node);
	// Positions of the graph with folded values and the graph with all values as nodes are
	// kept apart.
	static String function_key(const GraphScriptFunction &p_function, bool p_folded);

	// Parses the file content. Anything that is not understood is ignored (empty result).
	static Dictionary parse(const String &p_text);
	// Sorted keys and tabs, so a change in one function is a small change in Git.
	static String serialize(const Dictionary &p_data);

	// Saved position of a node, false when there is none.
	static bool get_position(const Dictionary &p_data, const String &p_function_key, const String &p_node_key, Vector2 &r_position);
	// Replaces the saved positions of one function. An empty dictionary removes them.
	static void set_function(Dictionary &r_data, const String &p_function_key, const Dictionary &p_positions);

	// File access. Loading a missing file gives an empty result. Saving empty data removes
	// the file.
	static Dictionary load(const String &p_script_path);
	static Error save(const String &p_script_path, const Dictionary &p_data);
};
