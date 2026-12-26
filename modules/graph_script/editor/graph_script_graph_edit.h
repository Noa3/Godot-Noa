/**************************************************************************/
/*  graph_script_graph_edit.h                                             */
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

#include "scene/gui/graph_edit.h"

// A GraphEdit whose wires go around nodes instead of behind them.
//
// The standard wire is one smooth curve from output to input. In a long function that curve
// runs straight through the nodes in between. This draws such a wire as a path of horizontal
// and vertical pieces instead: out of the output, along a free channel between the rows of
// nodes, and into the input. Wires that do not cross a node keep the standard curve.
class GraphScriptGraphEdit : public GraphEdit {
	GDCLASS(GraphScriptGraphEdit, GraphEdit);

public:
	virtual PackedVector2Array get_connection_line(const Vector2 &p_from, const Vector2 &p_to) const override;

	// The minimap shows the nodes (and the part of the graph in view), not the whole scrollable
	// area. That area reaches one window size past the nodes on every side, so on a wide screen
	// the nodes were a few pixels in the minimap.
	virtual Rect2 get_minimap_bounds() const override;

	// Nodes are drawn in the colour of their header (meta "gs_header"), so the kinds of nodes can
	// be told apart in the minimap.
	virtual Color get_minimap_node_color(const GraphElement *p_element) const override;

	// The bounds for the given node rectangles and view, without any node access (so it can be
	// tested). Rectangles are in the space of the scroll offset.
	static Rect2 compute_minimap_bounds(const Vector<Rect2> &p_nodes, const Rect2 &p_view);

	// The routing, without any node or theme access (so it can be tested). The rectangles are
	// the other nodes, in the same space as the wire ends. p_standard is the standard line of the wire; when it crosses no node the
	// wire keeps it. Returns an empty array when the standard line is fine or no route is
	// found, so the caller uses the standard line.
	static PackedVector2Array route(const Vector2 &p_from, const Vector2 &p_to, const Vector<Rect2> &p_obstacles, float p_scale, const PackedVector2Array &p_standard);
};
