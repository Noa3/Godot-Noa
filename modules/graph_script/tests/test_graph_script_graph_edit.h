/**************************************************************************/
/*  test_graph_script_graph_edit.h                                        */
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

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_GDSCRIPT_ENABLED

#include "../editor/graph_script_graph_edit.h"

#include "core/math/geometry_2d.h"
#include "tests/test_macros.h"

namespace TestGraphScriptGraphEdit {

static bool crosses(const PackedVector2Array &p_line, const Rect2 &p_rect) {
	for (int i = 0; i + 1 < p_line.size(); i++) {
		if (Geometry2D::segment_intersects_rect(p_line[i], p_line[i + 1], p_rect)) {
			return true;
		}
	}
	return false;
}

TEST_CASE("[GraphScriptGraphEdit] a clear wire keeps the standard curve") {
	Vector<Rect2> obstacles;
	obstacles.push_back(Rect2(200, 100, 100, 50)); // Far below the wire.
	const PackedVector2Array line = GraphScriptGraphEdit::route(Vector2(0, 0), Vector2(500, 0), obstacles, 1.0f, PackedVector2Array());
	CHECK(line.is_empty());
}

TEST_CASE("[GraphScriptGraphEdit] a wire goes around a node in its way") {
	Vector<Rect2> obstacles;
	obstacles.push_back(Rect2(200, -20, 100, 40));
	const PackedVector2Array line = GraphScriptGraphEdit::route(Vector2(0, 0), Vector2(500, 0), obstacles, 1.0f, PackedVector2Array());
	REQUIRE(line.size() >= 2);
	CHECK(line[0] == Vector2(0, 0));
	CHECK(line[line.size() - 1] == Vector2(500, 0));
	CHECK_FALSE(crosses(line, obstacles[0]));
}

TEST_CASE("[GraphScriptGraphEdit] the channel is found between two rows of nodes and scales with zoom") {
	Vector<Rect2> obstacles;
	obstacles.push_back(Rect2(100, -20, 80, 40)); // In the row of the wire.
	obstacles.push_back(Rect2(220, -20, 80, 40));
	obstacles.push_back(Rect2(100, 60, 200, 40)); // The row below.
	for (const float scale : { 1.0f, 0.5f }) {
		Vector<Rect2> scaled;
		for (const Rect2 &r : obstacles) {
			scaled.push_back(Rect2(r.position * scale, r.size * scale));
		}
		const PackedVector2Array line = GraphScriptGraphEdit::route(Vector2(0, 0) * scale, Vector2(400, 0) * scale, scaled, scale, PackedVector2Array());
		REQUIRE(line.size() >= 2);
		for (const Rect2 &r : scaled) {
			CHECK_FALSE(crosses(line, r));
		}
	}
}

TEST_CASE("[GraphScriptGraphEdit] a wire that cannot be routed keeps the standard curve") {
	// A wall right behind the output: no way out of it.
	Vector<Rect2> obstacles;
	obstacles.push_back(Rect2(10, -5000, 20, 10000));
	const PackedVector2Array line = GraphScriptGraphEdit::route(Vector2(0, 0), Vector2(500, 0), obstacles, 1.0f, PackedVector2Array());
	CHECK(line.is_empty());
}

TEST_CASE("[GraphScriptGraphEdit] the minimap bounds follow the nodes, not the scrollable area") {
	Vector<Rect2> nodes;
	nodes.push_back(Rect2(0, 0, 300, 100));
	nodes.push_back(Rect2(1000, 400, 200, 100));
	// A view far wider than the nodes (a big screen) still has to fit.
	const Rect2 view(-100, -50, 3000, 800);
	const Rect2 bounds = GraphScriptGraphEdit::compute_minimap_bounds(nodes, view);
	CHECK(bounds.encloses(view));
	for (const Rect2 &node : nodes) {
		CHECK(bounds.encloses(node));
	}
	// The scrollable area reaches one view size past the nodes on every side; the minimap
	// does not add that.
	CHECK(bounds.size.x < view.size.x * 1.2f);

	// A view that sits inside the nodes adds nothing: the nodes decide.
	const Rect2 inner = GraphScriptGraphEdit::compute_minimap_bounds(nodes, Rect2(100, 50, 200, 100));
	CHECK(inner.position.x > -100);
	CHECK(inner.size.x < 1500);
}

} // namespace TestGraphScriptGraphEdit

#endif // MODULE_GDSCRIPT_ENABLED
