/**************************************************************************/
/*  light_overview.cpp                                                    */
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

#include "light_overview.h"

#include "core/object/class_db.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/2d/light_2d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/reflection_probe.h"
#include "scene/main/node.h"
#include "scene/resources/material.h"
#include "scene/resources/mesh.h"

String LightOverview::get_property_name(Object *p_object, const String &p_column) {
	if (!p_object) {
		return String();
	}
	if (Object::cast_to<Light3D>(p_object)) {
		if (p_column == "enabled") {
			return "visible";
		} else if (p_column == "energy") {
			return "light_energy";
		} else if (p_column == "color") {
			return "light_color";
		} else if (p_column == "shadow") {
			return "shadow_enabled";
		} else if (p_column == "range") {
			if (Object::cast_to<OmniLight3D>(p_object)) {
				return "omni_range";
			}
			if (Object::cast_to<SpotLight3D>(p_object)) {
				return "spot_range";
			}
		}
	} else if (Object::cast_to<Light2D>(p_object)) {
		if (p_column == "enabled") {
			return "enabled";
		} else if (p_column == "energy") {
			return "energy";
		} else if (p_column == "color") {
			return "color";
		} else if (p_column == "shadow") {
			return "shadow_enabled";
		}
	} else if (Object::cast_to<ReflectionProbe>(p_object)) {
		if (p_column == "enabled") {
			return "visible";
		} else if (p_column == "energy") {
			return "intensity";
		} else if (p_column == "shadow") {
			return "enable_shadows";
		}
	} else if (Object::cast_to<BaseMaterial3D>(p_object)) {
		if (p_column == "enabled") {
			return "emission_enabled";
		} else if (p_column == "energy") {
			return "emission_energy_multiplier";
		} else if (p_column == "color") {
			return "emission";
		}
	}
	return String();
}

static const char *const COLUMNS[] = { "enabled", "energy", "color", "shadow", "range" };

static void _add_entry(Array &r_out, Object *p_object, const String &p_kind, const String &p_name, const String &p_type) {
	Dictionary d;
	d["object"] = p_object;
	d["kind"] = p_kind;
	d["name"] = p_name;
	d["type"] = p_type;
	for (const char *column : COLUMNS) {
		const String prop = LightOverview::get_property_name(p_object, column);
		if (!prop.is_empty()) {
			d[column] = p_object->get(prop);
		}
	}
	r_out.push_back(d);
}

static void _collect_node(Node *p_root, Node *p_node, Array &r_out, HashSet<ObjectID> &r_seen_materials) {
	const String path = p_node == p_root ? String(p_node->get_name()) : String(p_root->get_path_to(p_node));
	if (Object::cast_to<Light3D>(p_node) || Object::cast_to<Light2D>(p_node)) {
		_add_entry(r_out, p_node, "light", path, p_node->get_class());
	} else if (Object::cast_to<ReflectionProbe>(p_node)) {
		_add_entry(r_out, p_node, "probe", path, p_node->get_class());
	} else if (MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(p_node)) {
		auto add_material = [&](const Ref<Material> &p_material, const String &p_label) {
			BaseMaterial3D *bm = Object::cast_to<BaseMaterial3D>(p_material.ptr());
			if (!bm || !bm->get_feature(BaseMaterial3D::FEATURE_EMISSION) || r_seen_materials.has(bm->get_instance_id())) {
				return;
			}
			r_seen_materials.insert(bm->get_instance_id());
			String name = path + " / " + p_label;
			if (!bm->get_name().is_empty()) {
				name += " (" + bm->get_name() + ")";
			} else if (!bm->get_path().is_empty() && !bm->get_path().contains("::")) {
				name += " (" + bm->get_path().get_file() + ")";
			}
			_add_entry(r_out, bm, "material", name, "Emissive Material");
		};
		add_material(mi->get_material_override(), "Material Override");
		Ref<Mesh> mesh = mi->get_mesh();
		const int surfaces = mesh.is_valid() ? mesh->get_surface_count() : 0;
		for (int s = 0; s < surfaces; s++) {
			Ref<Material> m = mi->get_surface_override_material(s);
			if (m.is_null()) {
				m = mesh->surface_get_material(s);
			}
			add_material(m, vformat("Surface %d", s));
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_node(p_root, p_node->get_child(i), r_out, r_seen_materials);
	}
}

Array LightOverview::collect(Node *p_root) {
	Array out;
	if (p_root) {
		HashSet<ObjectID> seen;
		_collect_node(p_root, p_root, out, seen);
	}
	return out;
}

int LightOverview::apply(const Array &p_objects, const String &p_column, const Variant &p_value, bool p_multiply, Node *p_scene_root) {
	struct Change {
		Object *object;
		String property;
		Variant before;
		Variant after;
	};
	Vector<Change> changes;
	for (int i = 0; i < p_objects.size(); i++) {
		Object *obj = p_objects[i];
		const String prop = get_property_name(obj, p_column);
		if (!obj || prop.is_empty()) {
			continue;
		}
		Change c;
		c.object = obj;
		c.property = prop;
		c.before = obj->get(prop);
		if (p_multiply && (c.before.get_type() == Variant::FLOAT || c.before.get_type() == Variant::INT)) {
			c.after = double(c.before) * double(p_value);
		} else {
			c.after = p_value;
		}
		if (c.after != c.before) {
			changes.push_back(c);
		}
	}
	if (changes.is_empty()) {
		return 0;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(vformat("Change %s of %d objects", p_column, changes.size()), UndoRedo::MERGE_DISABLE, p_scene_root);
	for (const Change &c : changes) {
		ur->add_do_property(c.object, c.property, c.after);
		ur->add_undo_property(c.object, c.property, c.before);
	}
	ur->commit_action();
	return changes.size();
}

void LightOverview::_bind_methods() {
	ClassDB::bind_static_method("LightOverview", D_METHOD("collect", "root"), &LightOverview::collect);
	ClassDB::bind_static_method("LightOverview", D_METHOD("get_property_name", "object", "column"), &LightOverview::get_property_name);
	ClassDB::bind_static_method("LightOverview", D_METHOD("apply", "objects", "column", "value", "multiply", "scene_root"), &LightOverview::apply, DEFVAL(false), DEFVAL(Variant()));
}

#endif // TOOLS_ENABLED
