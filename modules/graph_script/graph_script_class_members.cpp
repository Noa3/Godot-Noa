/**************************************************************************/
/*  graph_script_class_members.cpp                                        */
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

#include "graph_script_class_members.h"

#include "core/object/class_db.h"
#include "core/string/translation_server.h"
#include "core/templates/hash_set.h"
#include "core/variant/variant.h"

namespace {

String type_text(const PropertyInfo &p_info) {
	if (p_info.usage & (PROPERTY_USAGE_CLASS_IS_ENUM | PROPERTY_USAGE_CLASS_IS_BITFIELD)) {
		return p_info.class_name.is_empty() ? String("int") : String(p_info.class_name);
	}
	if (p_info.type == Variant::OBJECT && !p_info.class_name.is_empty()) {
		return String(p_info.class_name);
	}
	if (p_info.type == Variant::NIL) {
		return String(); // A Variant: no type written.
	}
	return Variant::get_type_name(p_info.type);
}

String placeholder_of(const PropertyInfo &p_info) {
	if (p_info.usage & (PROPERTY_USAGE_CLASS_IS_ENUM | PROPERTY_USAGE_CLASS_IS_BITFIELD)) {
		return "0";
	}
	if (p_info.type == Variant::NIL || p_info.type == Variant::OBJECT) {
		return "null";
	}
	return GraphScriptNodes::get_placeholder(Variant::get_type_name(p_info.type));
}

bool returns_value(const MethodInfo &p_method) {
	return p_method.return_val.type != Variant::NIL || (p_method.return_val.usage & PROPERTY_USAGE_NIL_IS_VARIANT);
}

// A name for the variable that gets the result: get_child -> child.
String result_name(const String &p_method) {
	String name = p_method;
	if (name.begins_with("get_") && name.length() > 4) {
		name = name.substr(4);
	}
	if (name.is_empty() || !name.is_valid_ascii_identifier()) {
		name = "result";
	}
	return name;
}

GraphScriptNodeEntry make_method_entry(const String &p_category, const String &p_value, const MethodInfo &p_method) {
	GraphScriptNodeEntry entry;
	entry.name = p_method.name;
	entry.category = p_category;
	entry.engine = true;

	// The arguments without default come first in the call; the ones with a default are left out.
	const int required = p_method.arguments.size() - p_method.default_arguments.size();
	String arguments;
	String signature = p_method.name + "(";
	for (int i = 0; i < p_method.arguments.size(); i++) {
		const PropertyInfo &argument = p_method.arguments[i];
		const String type = type_text(argument);
		signature += (i > 0 ? ", " : "") + String(argument.name) + (type.is_empty() ? String() : ": " + type);
		if (i < required) {
			arguments += (arguments.is_empty() ? String() : ", ") + placeholder_of(argument);
		}
	}
	if (p_method.flags & METHOD_FLAG_VARARG) {
		signature += p_method.arguments.is_empty() ? "..." : ", ...";
	}
	signature += ")";
	const bool has_result = returns_value(p_method);
	if (has_result) {
		const String return_type = type_text(p_method.return_val);
		signature += " -> " + (return_type.is_empty() ? String("Variant") : return_type);
	}
	entry.signature = signature;

	const String call = (p_value.is_empty() ? String() : p_value + ".") + p_method.name + "(" + arguments + ")";
	if (has_result) {
		entry.code = "var " + result_name(p_method.name) + " = " + call;
		entry.description = TTR("Calls the method and keeps what it returns in a new variable.");
	} else {
		entry.code = call;
		entry.description = TTR("Calls the method.");
	}
	return entry;
}

GraphScriptNodeEntry make_property_entry(const String &p_category, const String &p_value, const PropertyInfo &p_property) {
	GraphScriptNodeEntry entry;
	entry.name = vformat(TTR("Set %s"), String(p_property.name));
	entry.category = p_category;
	entry.engine = true;
	const String type = type_text(p_property);
	entry.signature = String(p_property.name) + (type.is_empty() ? String() : ": " + type);
	entry.code = (p_value.is_empty() ? String() : p_value + ".") + String(p_property.name) + " = " + placeholder_of(p_property);
	entry.description = vformat(TTR("Sets the property %s."), String(p_property.name));
	return entry;
}

struct MethodNameOrder {
	bool operator()(const MethodInfo &p_a, const MethodInfo &p_b) const {
		return p_a.name < p_b.name;
	}
};

struct PropertyNameOrder {
	bool operator()(const PropertyInfo &p_a, const PropertyInfo &p_b) const {
		return p_a.name < p_b.name;
	}
};

bool is_offered(const MethodInfo &p_method) {
	return !p_method.name.begins_with("_") && !(p_method.flags & (METHOD_FLAG_VIRTUAL | METHOD_FLAG_STATIC));
}

bool is_offered(const PropertyInfo &p_property) {
	return (p_property.usage & PROPERTY_USAGE_EDITOR) && p_property.type != Variant::NIL && !p_property.name.contains_char('/') && !String(p_property.name).begins_with("_");
}

} // namespace

String GraphScriptClassMembers::get_base_type(const String &p_type) {
	const String type = p_type.strip_edges();
	const int bracket = type.find_char('[');
	return bracket >= 0 ? type.substr(0, bracket) : type;
}

bool GraphScriptClassMembers::has_members(const String &p_type) {
	const String type = get_base_type(p_type);
	if (type.is_empty()) {
		return false;
	}
	if (ClassDB::class_exists(StringName(type))) {
		return true;
	}
	const Variant::Type variant_type = Variant::get_type_by_name(type);
	return variant_type != Variant::VARIANT_MAX && variant_type != Variant::NIL && variant_type != Variant::OBJECT && (Variant::get_builtin_method_count(variant_type) > 0 || Variant::get_member_count(variant_type) > 0);
}

Vector<String> GraphScriptClassMembers::get_common_names() {
	// What is used most often in scripts, by name. A type that has none of them shows none.
	return Vector<String>({
			"queue_free",
			"add_child",
			"remove_child",
			"get_node",
			"get_parent",
			"get_children",
			"get_tree",
			"reparent",
			"duplicate",
			"connect",
			"emit_signal",
			"is_inside_tree",
			"is_queued_for_deletion",
			"set_process",
			"set_physics_process",
			"add_to_group",
			"is_in_group",
			"show",
			"hide",
			"is_visible",
			"set_visible",
			"look_at",
			"translate",
			"rotate",
			"global_translate",
			"set_position",
			"set_global_position",
			"play",
			"stop",
			"pause",
			"start",
			"set_text",
			"grab_focus",
			"set_pressed",
			"append",
			"push_back",
			"push_front",
			"pop_back",
			"pop_front",
			"erase",
			"clear",
			"has",
			"size",
			"is_empty",
			"insert",
			"remove_at",
			"sort",
			"shuffle",
			"pick_random",
			"keys",
			"values",
			"normalized",
			"length",
			"distance_to",
			"direction_to",
			"lerp",
			"dot",
			"cross",
			"rotated",
			"abs",
			"clamp",
			"round",
			"floor",
			"ceil",
			"to_upper",
			"to_lower",
			"split",
			"replace",
			"format",
			"begins_with",
			"ends_with",
			"contains",
			"substr",
			"strip_edges",
			"to_int",
			"to_float",
	});
}

void GraphScriptClassMembers::collect(const String &p_type, const String &p_value_text, Vector<GraphScriptNodeEntry> &r_entries) {
	const String type = get_base_type(p_type);
	if (!has_members(type)) {
		return;
	}
	const Vector<String> common = get_common_names();

	Vector<GraphScriptNodeEntry> common_entries;
	Vector<GraphScriptNodeEntry> class_entries;
	HashSet<String> common_done;

	auto add_method = [&](const String &p_category, const MethodInfo &p_method) {
		const int common_index = common.find(p_method.name);
		if (common_index >= 0 && !common_done.has(p_method.name)) {
			common_done.insert(p_method.name);
			GraphScriptNodeEntry entry = make_method_entry("Common", p_value_text, p_method);
			entry.category = "Common";
			common_entries.push_back(entry);
			// The ones in the list appear in that order: remember it in the sort key.
			common_entries.write[common_entries.size() - 1].call_prefix = String::num_int64(common_index + 1000);
		}
		class_entries.push_back(make_method_entry(p_category, p_value_text, p_method));
	};

	if (ClassDB::class_exists(StringName(type))) {
		StringName current = StringName(type);
		while (current != StringName()) {
			List<MethodInfo> methods;
			ClassDB::get_method_list(current, &methods, true);
			Vector<MethodInfo> sorted_methods;
			for (const MethodInfo &m : methods) {
				if (is_offered(m)) {
					sorted_methods.push_back(m);
				}
			}
			sorted_methods.sort_custom<MethodNameOrder>();
			for (const MethodInfo &m : sorted_methods) {
				add_method(String(current), m);
			}
			List<PropertyInfo> properties;
			ClassDB::get_property_list(current, &properties, true);
			Vector<PropertyInfo> sorted_properties;
			for (const PropertyInfo &pi : properties) {
				if (is_offered(pi) && ClassDB::get_property_setter(current, pi.name) != StringName()) {
					sorted_properties.push_back(pi);
				}
			}
			sorted_properties.sort_custom<PropertyNameOrder>();
			for (const PropertyInfo &pi : sorted_properties) {
				class_entries.push_back(make_property_entry(String(current), p_value_text, pi));
			}
			current = ClassDB::get_parent_class(current);
		}
	} else {
		const Variant::Type variant_type = Variant::get_type_by_name(type);
		List<StringName> names;
		Variant::get_builtin_method_list(variant_type, &names);
		Vector<MethodInfo> sorted_methods;
		for (const StringName &name : names) {
			MethodInfo m = Variant::get_builtin_method_info(variant_type, name);
			m.name = String(name);
			if (is_offered(m)) {
				sorted_methods.push_back(m);
			}
		}
		sorted_methods.sort_custom<MethodNameOrder>();
		for (const MethodInfo &m : sorted_methods) {
			add_method(type, m);
		}
		List<StringName> members;
		Variant::get_member_list(variant_type, &members);
		for (const StringName &member : members) {
			PropertyInfo pi;
			pi.name = String(member);
			pi.type = Variant::get_member_type(variant_type, member);
			pi.usage = PROPERTY_USAGE_DEFAULT;
			class_entries.push_back(make_property_entry(type, p_value_text, pi));
		}
	}

	// The common ones in the order of the list.
	struct CommonOrder {
		bool operator()(const GraphScriptNodeEntry &p_a, const GraphScriptNodeEntry &p_b) const {
			return p_a.call_prefix.to_int() < p_b.call_prefix.to_int();
		}
	};
	common_entries.sort_custom<CommonOrder>();
	for (const GraphScriptNodeEntry &common_entry : common_entries) {
		GraphScriptNodeEntry entry = common_entry;
		entry.call_prefix = String();
		r_entries.push_back(entry);
	}
	for (const GraphScriptNodeEntry &entry : class_entries) {
		r_entries.push_back(entry);
	}
}
