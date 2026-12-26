/**************************************************************************/
/*  save_marker.cpp                                                       */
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

#include "save_marker.h"

#include "save_container.h"

#include "core/object/class_db.h"

const char *SaveMarker::GROUP_NAME = "savegame_markers";

void SaveMarker::set_properties(const PackedStringArray &p_properties) {
	properties = p_properties;
	update_configuration_warnings();
}

String SaveMarker::get_effective_id() const {
	if (!save_id.is_empty()) {
		return save_id;
	}
	Node *parent = get_parent();
	if (parent && is_inside_tree()) {
		return String(parent->get_path());
	}
	return String();
}

static Vector<StringName> _path_names(const String &p_name) {
	Vector<StringName> names;
	for (const String &part : p_name.split(":")) {
		names.push_back(part);
	}
	return names;
}

static Variant _get_property(Object *p_object, const String &p_name, bool &r_valid) {
	if (p_name.contains_char(':')) {
		return p_object->get_indexed(_path_names(p_name), &r_valid);
	}
	return p_object->get(p_name, &r_valid);
}

Dictionary SaveMarker::collect() const {
	Dictionary out;
	Node *parent = get_parent();
	if (!parent) {
		return out;
	}
	Dictionary values;
	for (const String &name : properties) {
		bool valid = false;
		const Variant value = _get_property(parent, name, valid);
		String problem;
		if (!valid) {
			WARN_PRINT(vformat("SaveMarker: \"%s\" has no property \"%s\".", String(parent->get_path()), name));
			continue;
		}
		if (SaveContainer::validate_variant(value, problem) != OK) {
			WARN_PRINT(vformat("SaveMarker: property \"%s\" of \"%s\" is not saved: %s", name, String(parent->get_path()), problem));
			continue;
		}
		values[name] = value;
	}
	out["p"] = values;
	if (parent->has_method("_get_save_data")) {
		const Variant custom = parent->call("_get_save_data");
		String problem;
		if (custom.get_type() == Variant::DICTIONARY && SaveContainer::validate_variant(custom, problem) == OK) {
			out["c"] = custom;
		} else {
			WARN_PRINT(vformat("SaveMarker: _get_save_data() of \"%s\" must return a Dictionary without objects.", String(parent->get_path())));
		}
	}
	return out;
}

PackedStringArray SaveMarker::apply(const Dictionary &p_data) {
	PackedStringArray skipped;
	Node *parent = get_parent();
	if (!parent) {
		return skipped;
	}
	const Variant values_variant = p_data.get("p", Dictionary());
	if (values_variant.get_type() == Variant::DICTIONARY) {
		const Dictionary values = values_variant;
		// Only the properties listed in the scene are touched, whatever the file contains.
		for (const String &name : properties) {
			if (!values.has(name)) {
				skipped.push_back(name + ": not in the save");
				continue;
			}
			const Variant value = values[name];
			bool valid = false;
			const Variant current = _get_property(parent, name, valid);
			if (!valid) {
				skipped.push_back(name + ": property does not exist");
				continue;
			}
			if (value.get_type() != current.get_type() && !Variant::can_convert_strict(value.get_type(), current.get_type())) {
				skipped.push_back(name + ": type of the saved value does not fit");
				continue;
			}
			if (name.contains_char(':')) {
				parent->set_indexed(_path_names(name), value, &valid);
			} else {
				parent->set(name, value, &valid);
			}
			if (!valid) {
				skipped.push_back(name + ": could not be set");
			}
		}
	}
	const Variant custom = p_data.get("c", Variant());
	if (custom.get_type() == Variant::DICTIONARY && parent->has_method("_apply_save_data")) {
		parent->call("_apply_save_data", custom);
	}
	return skipped;
}

void SaveMarker::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			add_to_group(GROUP_NAME);
		} break;
		case NOTIFICATION_EXIT_TREE: {
			remove_from_group(GROUP_NAME);
		} break;
	}
}

#ifdef TOOLS_ENABLED
PackedStringArray SaveMarker::get_configuration_warnings() const {
	PackedStringArray warnings = Node::get_configuration_warnings();
	Node *parent = get_parent();
	if (!parent) {
		warnings.push_back(RTR("A SaveMarker saves its parent node. Add it as a child of the node that should be saved."));
	} else if (properties.is_empty() && !parent->has_method("_get_save_data")) {
		warnings.push_back(RTR("Nothing is saved yet. List properties of the parent in \"Properties\", or give the parent a _get_save_data() method."));
	}
	return warnings;
}
#endif

void SaveMarker::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_save_id", "save_id"), &SaveMarker::set_save_id);
	ClassDB::bind_method(D_METHOD("get_save_id"), &SaveMarker::get_save_id);
	ClassDB::bind_method(D_METHOD("set_properties", "properties"), &SaveMarker::set_properties);
	ClassDB::bind_method(D_METHOD("get_properties"), &SaveMarker::get_properties);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &SaveMarker::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &SaveMarker::is_enabled);
	ClassDB::bind_method(D_METHOD("get_effective_id"), &SaveMarker::get_effective_id);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "save_id"), "set_save_id", "get_save_id");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "properties"), "set_properties", "get_properties");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
}
