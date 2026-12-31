/**************************************************************************/
/*  project_checker_world.cpp                                             */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/math/transform_3d.h"
#include "core/object/class_db.h"
#include "core/string/translation_server.h"

// Content far from the origin loses precision in the single precision build (32-bit floats): the step between two
// positions is 1 mm at 10 km, 8 mm at 100 km (see docs/godot-noa/LARGE_WORLDS.md). The FloatingOrigin node of the
// large_world module keeps the player near the origin. This check only speaks up when a scene really places 3D nodes
// that far away and nothing in the project uses the module.

namespace {

constexpr double INFO_DISTANCE = 8000.0;
constexpr double WARNING_DISTANCE = 20000.0;

struct SceneNode {
	String parent_key; // "" for the root.
	Transform3D local;
	bool has_transform = false;
	bool counts = true; // False for nodes whose position does not matter (directional lights).
	int line = 0;
	String name;
};

// Numbers inside "Name(...)" of a value like "Transform3D(1, 0, 0, ...)".
Vector<double> _numbers(const String &p_value) {
	Vector<double> result;
	const int open = p_value.find_char('(');
	const int close = p_value.rfind_char(')');
	if (open < 0 || close <= open) {
		return result;
	}
	for (const String &part : p_value.substr(open + 1, close - open - 1).split(",")) {
		result.push_back(part.strip_edges().to_float());
	}
	return result;
}

// Local transform from "transform = Transform3D(...)" or "position = Vector3(...)". False if the line says neither.
bool _parse_transform(const String &p_key, const String &p_value, Transform3D &r_transform) {
	if (p_key == "transform" && p_value.begins_with("Transform3D(")) {
		const Vector<double> n = _numbers(p_value);
		if (n.size() != 12) {
			return false;
		}
		r_transform.basis = Basis(n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8]);
		r_transform.origin = Vector3(n[9], n[10], n[11]);
		return true;
	}
	if (p_key == "position" && p_value.begins_with("Vector3(")) {
		const Vector<double> n = _numbers(p_value);
		if (n.size() != 3) {
			return false;
		}
		r_transform.origin = Vector3(n[0], n[1], n[2]);
		return true;
	}
	return false;
}

// Distance of the point where a position is stored in 32 bits to the next one: the "step" a person can feel.
String _step_text(double p_distance) {
	const double step = Math::pow(2.0, Math::floor(Math::log2(p_distance)) - 23.0);
	if (step >= 0.01) {
		return vformat(TTR("%d cm"), int(Math::round(step * 100.0)));
	}
	return vformat(TTR("%s mm"), String::num(step * 1000.0, 1));
}

} // namespace

void ProjectChecker::_check_large_world(Context &p_ctx) {
#ifdef REAL_T_IS_DOUBLE
	return; // Double precision build: positions stay exact far from the origin.
#else
	if (!p_ctx.enabled("large_world_origin") || !ClassDB::class_exists("FloatingOrigin")) {
		return;
	}
	// A script that names the node (or WorldPosition) in its code means the project already deals with it.
	// A mention in a comment or in a text does not count.
	for (const KeyValue<String, String> &kv : p_ctx.scripts) {
		if (!kv.value.contains("FloatingOrigin") && !kv.value.contains("WorldPosition")) {
			continue;
		}
		for (const String &line : kv.value.split("\n")) {
			const String code = ProjectCheckerUtil::strip_gdscript_line(line, true);
			if (code.contains("FloatingOrigin") || code.contains("WorldPosition")) {
				return;
			}
		}
	}

	struct SceneInfo {
		bool has_origin = false;
		HashSet<String> instances; // Scenes this scene instances (by path).
		double max_distance = 0;
		int line = 0;
		String far_node;
	};
	HashMap<String, SceneInfo> scenes;

	for (const String &path : p_ctx.files) {
		if (path.get_extension().to_lower() != "tscn" || path.begins_with("res://addons/")) {
			continue;
		}
		const Vector<String> lines = p_ctx.read_text(path).split("\n");
		SceneInfo info;
		HashMap<String, String> packed_scene_ids; // ext_resource id -> path, for scenes.
		HashMap<String, SceneNode> nodes; // key -> node
		String current_key;
		bool root_seen = false;

		for (int i = 0; i < lines.size(); i++) {
			const String line = lines[i].strip_edges();
			if (line.begins_with("[ext_resource")) {
				if (ProjectCheckerUtil::get_attribute(line, "type") == "PackedScene") {
					packed_scene_ids[ProjectCheckerUtil::get_attribute(line, "id")] = ProjectCheckerUtil::get_attribute(line, "path");
				}
				current_key = String();
			} else if (line.begins_with("[node")) {
				const String name = ProjectCheckerUtil::get_attribute(line, "name");
				const String parent = ProjectCheckerUtil::get_attribute(line, "parent");
				const String type = ProjectCheckerUtil::get_attribute(line, "type");
				SceneNode node;
				node.name = name;
				node.line = i + 1;
				if (!root_seen && parent.is_empty()) {
					root_seen = true;
					current_key = ".";
				} else {
					node.parent_key = parent.is_empty() ? "." : parent;
					current_key = (parent == "." || parent.is_empty()) ? name : parent + "/" + name;
				}
				node.counts = type != "DirectionalLight3D";
				if (type == "FloatingOrigin") {
					info.has_origin = true;
				}
				// instance=ExtResource("2_abc"): the value is not a quoted string, so it is read by hand.
				const int instance_at = line.find("instance=ExtResource(\"");
				if (instance_at >= 0) {
					const int start = instance_at + 22;
					const int end = line.find_char('"', start);
					if (end > start && packed_scene_ids.has(line.substr(start, end - start))) {
						info.instances.insert(packed_scene_ids[line.substr(start, end - start)]);
					}
				}
				nodes[current_key] = node;
			} else if (line.begins_with("[")) {
				current_key.clear();
			} else if (!current_key.is_empty() && nodes.has(current_key)) {
				const int eq = line.find(" = ");
				if (eq > 0) {
					Transform3D t;
					if (_parse_transform(line.substr(0, eq), line.substr(eq + 3).strip_edges(), t)) {
						SceneNode &node = nodes[current_key];
						node.local = t;
						node.has_transform = true;
					}
				}
			}
		}

		// World position of each node: its transform composed with all its parents' (a parent without a
		// transform is at the origin of its own parent).
		for (const KeyValue<String, SceneNode> &kv : nodes) {
			if (!kv.value.has_transform || !kv.value.counts) {
				continue;
			}
			Transform3D world = kv.value.local;
			String parent = kv.value.parent_key;
			int guard = 0;
			while (!parent.is_empty() && nodes.has(parent) && guard++ < 64) {
				const SceneNode &p = nodes[parent];
				if (p.has_transform) {
					world = p.local * world;
				}
				parent = p.parent_key;
			}
			const double distance = Vector3(world.origin).length();
			if (distance > info.max_distance) {
				info.max_distance = distance;
				info.line = kv.value.line;
				info.far_node = kv.value.name;
			}
		}
		scenes[path] = info;
	}

	// A scene that a scene with a FloatingOrigin instances (directly or through other scenes) is covered.
	HashSet<String> covered;
	Vector<String> todo;
	for (const KeyValue<String, SceneInfo> &kv : scenes) {
		if (kv.value.has_origin) {
			todo.push_back(kv.key);
		}
	}
	while (!todo.is_empty()) {
		const String path = todo[todo.size() - 1];
		todo.remove_at(todo.size() - 1);
		if (covered.has(path)) {
			continue;
		}
		covered.insert(path);
		if (scenes.has(path)) {
			for (const String &child : scenes[path].instances) {
				todo.push_back(child);
			}
		}
	}

	Vector<String> paths;
	for (const KeyValue<String, SceneInfo> &kv : scenes) {
		paths.push_back(kv.key);
	}
	paths.sort();
	for (const String &path : paths) {
		const SceneInfo &info = scenes[path];
		if (covered.has(path) || info.max_distance <= INFO_DISTANCE) {
			continue;
		}
		const bool warning = info.max_distance > WARNING_DISTANCE;
		p_ctx.report("large_world_origin", warning ? SEVERITY_WARNING : SEVERITY_INFO, TTR("Scenes"), path, info.line,
				vformat(TTR("\"%s\" is %s from the origin and there is no FloatingOrigin"), info.far_node, vformat(TTR("%s km"), String::num(info.max_distance / 1000.0, 1))),
				vformat(TTR("Positions in the normal build are 32-bit numbers, and at this distance the smallest step between two positions is about %s. Meshes start to shake when the camera moves, slow bodies stop moving, and shots miss. Add a FloatingOrigin node (module large_world) so the player stays near the origin, or use a double precision build. See docs/godot-noa/LARGE_WORLDS.md. Only the position written in this scene file is looked at, not what scripts move there while the game runs."), _step_text(info.max_distance)));
	}
#endif
}

#endif // TOOLS_ENABLED
