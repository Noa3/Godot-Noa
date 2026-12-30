/**************************************************************************/
/*  graph_script_graph_edit.cpp                                           */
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

#include "graph_script_graph_edit.h"

#include "core/math/geometry_2d.h"
#include "scene/gui/graph_node.h"

namespace {

// A line crosses a rectangle (corners count, the rectangle is shrunk by p_inset).
bool segment_hits(const Vector2 &p_a, const Vector2 &p_b, const Rect2 &p_rect, float p_inset) {
	return Geometry2D::segment_intersects_rect(p_a, p_b, p_rect.grow(-p_inset));
}

bool path_hits(const Vector<Vector2> &p_points, const Vector<Rect2> &p_obstacles, float p_inset) {
	for (int i = 0; i + 1 < p_points.size(); i++) {
		for (const Rect2 &r : p_obstacles) {
			if (segment_hits(p_points[i], p_points[i + 1], r, p_inset)) {
				return true;
			}
		}
	}
	return false;
}

// Cuts the corners of a path of straight pieces a little, so it reads as a wire.
PackedVector2Array round_corners(const Vector<Vector2> &p_points, float p_radius) {
	PackedVector2Array out;
	if (p_points.size() < 3) {
		for (const Vector2 &p : p_points) {
			out.push_back(p);
		}
		return out;
	}
	out.push_back(p_points[0]);
	for (int i = 1; i + 1 < p_points.size(); i++) {
		const Vector2 prev = p_points[i - 1];
		const Vector2 corner = p_points[i];
		const Vector2 next = p_points[i + 1];
		const float r = MIN(p_radius, MIN(prev.distance_to(corner), corner.distance_to(next)) * 0.5f);
		const Vector2 a = corner + (prev - corner).normalized() * r;
		const Vector2 b = corner + (next - corner).normalized() * r;
		for (int s = 0; s <= 4; s++) {
			const float t = s / 4.0f;
			// Quadratic curve from a through the corner to b.
			out.push_back(a.lerp(corner, t).lerp(corner.lerp(b, t), t));
		}
	}
	out.push_back(p_points[p_points.size() - 1]);
	return out;
}

} // namespace

PackedVector2Array GraphScriptGraphEdit::route(const Vector2 &p_from, const Vector2 &p_to, const Vector<Rect2> &p_obstacles, float p_scale, const PackedVector2Array &p_standard) {
	const float stub_out = 18.0f * p_scale;
	const float stub_in = 12.0f * p_scale;
	const float gap = 10.0f * p_scale;
	const float inset = 2.0f * p_scale;
	const float x0 = p_from.x + stub_out;
	const float x1 = p_to.x - stub_in;

	// Only what is near the wire matters.
	const float left = MIN(x0, x1) - gap;
	const float right = MAX(x0, x1) + gap;
	Vector<Rect2> nearby;
	for (const Rect2 &r : p_obstacles) {
		if (r.position.x < right && r.position.x + r.size.x > left) {
			nearby.push_back(r);
		}
	}

	// A wire whose standard line crosses no node does not need a route.
	{
		Vector<Vector2> line;
		if (p_standard.size() >= 2) {
			for (const Vector2 &p : p_standard) {
				line.push_back(p);
			}
		} else {
			line.push_back(p_from);
			line.push_back(p_to);
		}
		if (!path_hits(line, nearby, inset)) {
			return PackedVector2Array();
		}
	}

	// Channels: just above and below every node near the wire, and the two ends' own heights.
	// Wires that share a channel get slightly different heights, so they stay apart.
	const float lane = ((int(Math::abs(p_from.y) + Math::abs(p_to.y) * 3.0f + Math::abs(p_from.x)) % 4) * 5.0f) * p_scale;
	Vector<float> candidates;
	candidates.push_back(p_from.y);
	candidates.push_back(p_to.y);
	for (const Rect2 &r : nearby) {
		candidates.push_back(r.position.y - gap - lane);
		candidates.push_back(r.position.y + r.size.y + gap + lane);
	}

	float best_cost = Math::INF;
	Vector<Vector2> best;
	for (const float y : candidates) {
		Vector<Vector2> path;
		path.push_back(p_from);
		path.push_back(Vector2(x0, p_from.y));
		path.push_back(Vector2(x0, y));
		path.push_back(Vector2(x1, y));
		path.push_back(Vector2(x1, p_to.y));
		path.push_back(p_to);
		if (path_hits(path, nearby, inset)) {
			continue;
		}
		const float cost = Math::abs(y - p_from.y) + Math::abs(y - p_to.y);
		if (cost < best_cost) {
			best_cost = cost;
			best = path;
		}
	}
	if (best.is_empty()) {
		return PackedVector2Array();
	}
	return round_corners(best, 10.0f * p_scale);
}

PackedVector2Array GraphScriptGraphEdit::get_connection_line(const Vector2 &p_from, const Vector2 &p_to) const {
	const float zoom = get_zoom();
	// The nodes in the space of the wire ends. The minimap and the wire that is being dragged
	// call this with ends that are not at a node; they get the standard line.
	Vector<Rect2> obstacles;
	bool from_found = false;
	bool to_found = false;
	const float touch = 10.0f * zoom;
	for (int i = 0; i < get_child_count(); i++) {
		const GraphNode *node = Object::cast_to<GraphNode>(get_child(i));
		if (!node || !node->is_visible()) {
			continue;
		}
		const Rect2 rect(node->get_position_offset() * zoom, node->get_size() * zoom);
		if (rect.grow(touch).has_point(p_from) && !from_found) {
			from_found = true;
			continue; // The node the wire leaves is not an obstacle.
		}
		if (rect.grow(touch).has_point(p_to) && !to_found) {
			to_found = true;
			continue;
		}
		obstacles.push_back(rect);
	}
	const PackedVector2Array standard = GraphEdit::get_connection_line(p_from, p_to);
	if (from_found && to_found) {
		const PackedVector2Array routed = route(p_from, p_to, obstacles, zoom, standard);
		if (!routed.is_empty()) {
			return routed;
		}
	}
	return standard;
}

Rect2 GraphScriptGraphEdit::compute_minimap_bounds(const Vector<Rect2> &p_nodes, const Rect2 &p_view) {
	Rect2 bounds = p_view;
	for (const Rect2 &node : p_nodes) {
		bounds = bounds.merge(node);
	}
	// A little air around it, so nodes at the edge do not touch the frame.
	const Vector2 margin = (bounds.size * 0.05).max(Vector2(20, 20));
	return bounds.grow_individual(margin.x, margin.y, margin.x, margin.y);
}

Rect2 GraphScriptGraphEdit::get_minimap_bounds() const {
	Vector<Rect2> rects;
	const float zoom = get_zoom();
	for (int i = 0; i < get_child_count(); i++) {
		const GraphElement *element = Object::cast_to<GraphElement>(get_child(i));
		if (element && element->is_visible()) {
			rects.push_back(Rect2(element->get_position_offset() * zoom, element->get_size() * zoom));
		}
	}
	if (rects.is_empty()) {
		return GraphEdit::get_minimap_bounds();
	}
	return compute_minimap_bounds(rects, Rect2(get_scroll_offset(), get_size()));
}

Color GraphScriptGraphEdit::get_minimap_node_color(const GraphElement *p_element) const {
	if (p_element && p_element->has_meta("gs_header")) {
		Color color = p_element->get_meta("gs_header");
		GraphElement *element = const_cast<GraphElement *>(p_element); // is_selected() is not const.
		return element->is_selected() ? color.lightened(0.25) : color;
	}
	return GraphEdit::get_minimap_node_color(p_element);
}
