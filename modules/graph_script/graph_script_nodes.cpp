/**************************************************************************/
/*  graph_script_nodes.cpp                                                */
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

#include "graph_script_nodes.h"

#include "graph_script_class_members.h"
#include "graph_script_reader.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "core/string/translation_server.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

#include "modules/gdscript/gdscript_parser.h"

using GP = GDScriptParser;

namespace {

String text_of(const Vector<String> &p_lines, const GP::Node *p_node) {
	if (!p_node || p_node->start_line < 1) {
		return String();
	}
	GraphScriptRange r;
	r.start_line = p_node->start_line;
	r.start_column = p_node->start_column;
	r.end_line = p_node->end_line;
	r.end_column = p_node->end_column;
	return GraphScriptReader::get_range_text(p_lines, r);
}

struct CacheEntry {
	uint64_t modified = 0;
	Vector<GraphScriptNodeEntry> entries;
};

HashMap<String, CacheEntry> &get_cache() {
	static HashMap<String, CacheEntry> cache;
	return cache;
}

// Reads a script file from disk, remembering the result until the file changes.
void read_file_cached(const String &p_path, const String &p_prefix, bool p_static_only, const String &p_category, Vector<GraphScriptNodeEntry> &r_entries) {
	const String key = p_path + "|" + p_prefix;
	const uint64_t modified = FileAccess::get_modified_time(p_path);
	CacheEntry *cached = get_cache().getptr(key);
	if (!cached || cached->modified != modified) {
		CacheEntry fresh;
		fresh.modified = modified;
		GraphScriptNodes::read_functions(FileAccess::get_file_as_string(p_path), p_prefix, p_static_only, p_category, fresh.entries);
		for (int i = 0; i < fresh.entries.size(); i++) {
			fresh.entries.write[i].source_path = p_path;
		}
		get_cache()[key] = fresh;
		cached = get_cache().getptr(key);
	}
	for (const GraphScriptNodeEntry &e : cached->entries) {
		r_entries.push_back(e);
	}
}

} // namespace

const char *GraphScriptNodes::VALUE_MARKER = "@VALUE@";

bool GraphScriptNodes::types_compatible(const String &p_param, const String &p_value) {
	const String param = p_param.strip_edges();
	const String value = p_value.strip_edges();
	if (param.is_empty() || value.is_empty() || param == "Variant" || value == "Variant" || param == value) {
		return true;
	}
	if (param == "float" && value == "int") {
		return true;
	}
	// Two classes: ask the class database when both are engine classes. A script class is
	// not known here, so it is allowed (the type analysis checks the result).
	if (ClassDB::class_exists(StringName(param)) && ClassDB::class_exists(StringName(value))) {
		return ClassDB::is_parent_class(StringName(value), StringName(param));
	}
	static const char *builtins[] = { "bool", "int", "float", "String", "StringName", "NodePath", "Vector2", "Vector2i", "Vector3", "Vector3i", "Vector4", "Vector4i", "Color", "Rect2", "Rect2i", "Transform2D", "Transform3D", "Basis", "Quaternion", "AABB", "Plane", "Projection", "RID", "Callable", "Signal", "Dictionary", "Array" };
	for (const char *builtin : builtins) {
		if (param == builtin || value == builtin) {
			return false; // A builtin type is only given to itself (and int to float).
		}
	}
	if (param.begins_with("Packed") || value.begins_with("Packed") || param.begins_with("Array[") || value.begins_with("Array[") || param.begins_with("Dictionary[") || value.begins_with("Dictionary[")) {
		return false;
	}
	return true;
}

bool GraphScriptNodes::make_entry_for_value(const GraphScriptNodeEntry &p_entry, const String &p_value_type, const String &p_value_text, GraphScriptNodeEntry &r_entry) {
	if (p_entry.custom) {
		return false;
	}
	r_entry = p_entry;
	if (!p_entry.value_template.is_empty()) {
		if (!types_compatible(p_entry.value_type, p_value_type)) {
			return false;
		}
		r_entry.code = p_entry.value_template.replace(VALUE_MARKER, p_value_text);
		return true;
	}
	// A function: the first parameter that takes the value. The parameters before it get
	// their default or a placeholder, the ones after it their placeholder unless they have a
	// default.
	int target = -1;
	for (int i = 0; i < p_entry.parameters.size(); i++) {
		if (types_compatible(p_entry.parameters[i].type, p_value_type)) {
			target = i;
			break;
		}
	}
	if (target < 0) {
		return false;
	}
	String arguments;
	for (int i = 0; i < p_entry.parameters.size(); i++) {
		const GraphScriptNodeParam &param = p_entry.parameters[i];
		String argument;
		if (i == target) {
			argument = p_value_text;
		} else if (i < target) {
			argument = param.default_text.is_empty() ? get_placeholder(param.type) : param.default_text;
		} else if (param.default_text.is_empty()) {
			argument = get_placeholder(param.type);
		} else {
			break; // The rest keeps its defaults.
		}
		arguments += (arguments.is_empty() ? String() : ", ") + argument;
	}
	r_entry.code = p_entry.call_prefix + p_entry.name + "(" + arguments + ")";
	return true;
}

String GraphScriptNodes::get_placeholder(const String &p_type) {
	const String type = p_type.strip_edges();
	if (type == "int") {
		return "0";
	}
	if (type == "float") {
		return "0.0";
	}
	if (type == "bool") {
		return "false";
	}
	if (type == "String") {
		return "\"\"";
	}
	if (type == "StringName") {
		return "&\"\"";
	}
	if (type == "NodePath") {
		return "NodePath()";
	}
	if (type == "Array" || type.begins_with("Array[")) {
		return "[]";
	}
	if (type == "Dictionary" || type.begins_with("Dictionary[")) {
		return "{}";
	}
	if (type == "Vector2" || type == "Vector2i" || type == "Vector3" || type == "Vector3i" || type == "Vector4" || type == "Vector4i") {
		return type + ".ZERO";
	}
	if (type == "Color") {
		return "Color.WHITE";
	}
	if (type == "Transform2D" || type == "Transform3D" || type == "Basis" || type == "Quaternion" || type == "Projection") {
		return type + ".IDENTITY";
	}
	if (type == "Rect2" || type == "Rect2i" || type == "AABB" || type == "Plane" || type == "RID" || type == "Callable" || type == "Signal" || type.begins_with("Packed")) {
		return type + "()";
	}
	return "null";
}

bool GraphScriptNodes::make_value_entry(const GraphScriptNodeEntry &p_entry, const String &p_wanted_type, GraphScriptNodeEntry &r_entry) {
	if (p_entry.custom || p_entry.signature.is_empty() || !p_entry.value_template.is_empty()) {
		return false;
	}
	String expression;
	String type;
	if (p_entry.signature.contains_char('(')) {
		// A function or method: `name(a: int) -> float`.
		const int arrow = p_entry.signature.rfind(" -> ");
		if (arrow >= 0) {
			type = p_entry.signature.substr(arrow + 4).strip_edges();
			if (type == "void") {
				return false;
			}
		} else if (p_entry.engine) {
			return false; // The class database writes a return type for everything that returns.
		}
		expression = p_entry.code;
		if (expression.begins_with("var ")) {
			// "var child = get_child(0)": only the call is the value.
			const int equals = expression.find(" = ");
			if (equals < 0) {
				return false;
			}
			expression = expression.substr(equals + 3);
		}
	} else {
		// A variable or property: `health: int`, the code is `health = 100`.
		const int colon = p_entry.signature.find(": ");
		if (colon >= 0) {
			type = p_entry.signature.substr(colon + 2).strip_edges();
		}
		const int equals = p_entry.code.find(" = ");
		expression = equals >= 0 ? p_entry.code.substr(0, equals) : p_entry.code;
	}
	expression = expression.strip_edges();
	if (expression.is_empty() || expression.contains_char('\n') || !types_compatible(p_wanted_type, type)) {
		return false;
	}
	r_entry = p_entry;
	r_entry.code = expression;
	r_entry.value_template = String();
	if (!p_entry.signature.contains_char('(')) {
		r_entry.name = expression;
		r_entry.description = vformat(TTR("The value of %s."), expression);
	}
	return true;
}

void GraphScriptNodes::read_functions(const String &p_source, const String &p_prefix, bool p_static_only, const String &p_default_category, Vector<GraphScriptNodeEntry> &r_entries) {
	GP parser;
	parser.parse(p_source, "res://graph_script_nodes.gd", false);
	const GP::ClassNode *root = parser.get_tree();
	if (!root) {
		return;
	}
	const Vector<String> lines = p_source.replace("\r\n", "\n").split("\n", true);

	for (uint32_t i = 0; i < root->members.size(); i++) {
		const GP::ClassNode::Member &m = root->members[i];
		if (m.type != GP::ClassNode::Member::FUNCTION || !m.function || !m.function->identifier) {
			continue;
		}
		const GP::FunctionNode *func = m.function;
		const String name = String(func->identifier->name);
		if (name.begins_with("_") || (p_static_only && !func->is_static)) {
			continue;
		}

		GraphScriptNodeEntry entry;
		entry.name = name;
		entry.category = p_default_category;

		// Doc comment: the `##` lines right above the function (annotations like @rpc may sit
		// in between). A line "@category Some/Path" chooses the menu category.
		String description;
		{
			int line = func->start_line - 2; // Index of the line above the function.
			while (line >= 0 && line < lines.size() && lines[line].strip_edges().begins_with("@")) {
				line--;
			}
			Vector<String> doc_lines;
			while (line >= 0 && line < lines.size() && lines[line].strip_edges().begins_with("##")) {
				String text = lines[line].strip_edges().substr(2);
				if (text.begins_with(" ")) {
					text = text.substr(1);
				}
				doc_lines.push_back(text);
				line--;
			}
			for (int d = doc_lines.size() - 1; d >= 0; d--) {
				const String stripped = doc_lines[d].strip_edges();
				if (stripped.begins_with("@category")) {
					const String category = stripped.substr(String("@category").length()).strip_edges();
					if (!category.is_empty()) {
						entry.category = category;
					}
					continue;
				}
				description += (description.is_empty() ? String() : "\n") + doc_lines[d];
			}
		}
		entry.description = description.strip_edges();

		String signature = name + "(";
		String arguments;
		entry.call_prefix = p_prefix;
		for (uint32_t p = 0; p < func->parameters.size(); p++) {
			const GP::ParameterNode *param = func->parameters[p];
			if (!param || !param->identifier) {
				continue;
			}
			const String type = text_of(lines, param->datatype_specifier);
			signature += (p > 0 ? ", " : "") + String(param->identifier->name) + (type.is_empty() ? String() : ": " + type);
			GraphScriptNodeParam entry_param;
			entry_param.name = String(param->identifier->name);
			entry_param.type = type;
			if (param->initializer) {
				entry_param.default_text = text_of(lines, param->initializer);
				signature += " = " + entry_param.default_text;
			} else {
				arguments += (arguments.is_empty() ? String() : ", ") + get_placeholder(type);
			}
			entry.parameters.push_back(entry_param);
		}
		signature += ")";
		const String return_type = text_of(lines, func->return_type);
		if (!return_type.is_empty()) {
			signature += " -> " + return_type;
		}
		entry.signature = signature;
		entry.code = p_prefix + name + "(" + arguments + ")";
		r_entries.push_back(entry);
	}
}

namespace {

// The type of `var x := value` when the value plainly says it: a literal, an array or
// dictionary, a constructor such as Vector3(...) or `Label.new()`. Empty when it does not.
String plain_type_of(const GDScriptParser::ExpressionNode *p_value) {
	using GP = GDScriptParser;
	if (!p_value) {
		return String();
	}
	switch (p_value->type) {
		case GP::Node::LITERAL: {
			const Variant::Type type = static_cast<const GP::LiteralNode *>(p_value)->value.get_type();
			if (type == Variant::BOOL || type == Variant::INT || type == Variant::FLOAT || type == Variant::STRING || type == Variant::STRING_NAME) {
				return Variant::get_type_name(type);
			}
		} break;
		case GP::Node::ARRAY:
			return "Array";
		case GP::Node::DICTIONARY:
			return "Dictionary";
		case GP::Node::CALL: {
			const GP::CallNode *call = static_cast<const GP::CallNode *>(p_value);
			if (call->callee && call->callee->type == GP::Node::IDENTIFIER) {
				const String name = String(static_cast<const GP::IdentifierNode *>(call->callee)->name);
				const Variant::Type type = Variant::get_type_by_name(name);
				if (type != Variant::VARIANT_MAX && type != Variant::NIL) {
					return name;
				}
			}
		} break;
		default:
			break;
	}
	return String();
}

} // namespace

void GraphScriptNodes::read_variables(const String &p_source, const String &p_prefix, const String &p_category, Vector<GraphScriptNodeEntry> &r_entries) {
	GP parser;
	parser.parse(p_source, "res://graph_script_nodes.gd", false);
	const GP::ClassNode *root = parser.get_tree();
	if (!root) {
		return;
	}
	const Vector<String> lines = p_source.replace("\r\n", "\n").split("\n", true);
	for (uint32_t i = 0; i < root->members.size(); i++) {
		const GP::ClassNode::Member &m = root->members[i];
		if (m.type != GP::ClassNode::Member::VARIABLE || !m.variable || !m.variable->identifier) {
			continue;
		}
		const String name = String(m.variable->identifier->name);
		if (name.begins_with("_")) {
			continue;
		}
		String type = text_of(lines, m.variable->datatype_specifier);
		if (type.is_empty() && m.variable->initializer) {
			type = plain_type_of(m.variable->initializer);
		}
		GraphScriptNodeEntry entry;
		entry.name = vformat(TTR("Set %s"), name);
		entry.category = p_category;
		entry.signature = name + (type.is_empty() ? String() : ": " + type);
		entry.code = p_prefix + name + " = " + get_placeholder(type);
		entry.description = vformat(TTR("Sets the variable %s."), name);
		r_entries.push_back(entry);
	}
}

void GraphScriptNodes::collect_class_members(const String &p_type, const String &p_value_text, const String &p_current_path, Vector<GraphScriptNodeEntry> &r_entries) {
	const String prefix = p_value_text.is_empty() ? String() : p_value_text + ".";
	String current = p_type.strip_edges();
	HashSet<String> visited;
	while (!current.is_empty() && !visited.has(current)) {
		visited.insert(current);
		String path;
		String base;
		String label = current;
		if (current.begins_with("res://")) {
			path = current;
			label = current.get_file().get_basename();
		} else if (ScriptServer::is_global_class(current)) {
			path = ScriptServer::get_global_class_path(current);
			base = String(ScriptServer::get_global_class_base(current));
		} else {
			break;
		}
		if (path.get_extension().to_lower() != "gd") {
			break;
		}
		if (path != p_current_path || !p_value_text.is_empty()) {
			const String source = FileAccess::get_file_as_string(path);
			const String category = (p_value_text.is_empty() ? String("Inherited/") : String("Classes/")) + label;
			Vector<GraphScriptNodeEntry> found;
			read_functions(source, prefix, false, category, found);
			read_variables(source, prefix, category, found);
			for (int i = 0; i < found.size(); i++) {
				found.write[i].source_path = path;
				r_entries.push_back(found[i]);
			}
		}
		current = base;
	}
	if (GraphScriptClassMembers::has_members(current)) {
		GraphScriptClassMembers::collect(current, p_value_text, r_entries);
	}
}

void GraphScriptNodes::collect_project(const String &p_current_path, const String &p_current_source, Vector<GraphScriptNodeEntry> &r_entries) {
	// The open script: all of its functions can be called.
	read_functions(p_current_source, String(), false, "This Script", r_entries);
	for (int i = 0; i < r_entries.size(); i++) {
		r_entries.write[i].source_path = p_current_path;
	}

	// Autoloads: "autoload/Name" = "*res://script.gd". Autoloads that are scenes are skipped.
	List<PropertyInfo> properties;
	ProjectSettings::get_singleton()->get_property_list(&properties);
	for (const PropertyInfo &pi : properties) {
		if (!pi.name.begins_with("autoload/")) {
			continue;
		}
		const String autoload_name = pi.name.get_slicec('/', 1);
		String path = String(ProjectSettings::get_singleton()->get_setting(pi.name));
		if (path.begins_with("*")) {
			path = path.substr(1);
		}
		if (path.get_extension().to_lower() != "gd" || path == p_current_path) {
			continue;
		}
		read_file_cached(path, autoload_name + ".", false, "Autoloads/" + autoload_name, r_entries);
	}

	// Scripts with a class_name: static functions, called through the class name.
	LocalVector<StringName> classes;
	ScriptServer::get_global_class_list(classes);
	for (const StringName &class_name : classes) {
		const String path = ScriptServer::get_global_class_path(class_name);
		if (path.get_extension().to_lower() != "gd" || path == p_current_path) {
			continue;
		}
		read_file_cached(path, String(class_name) + ".", true, "Classes/" + String(class_name), r_entries);
	}
}

Vector<GraphScriptNodeEntry> GraphScriptNodes::get_builtin_entries() {
	struct Basic {
		const char *name;
		const char *description;
		const char *code;
		const char *value_template; // With the value marker, or null if the entry takes no value.
		const char *value_type;
	};
	static const Basic basics[] = {
		{ "Print", "Writes a message to the Output panel.", "print(\"Hello\")", "print(@VALUE@)", "" },
		{ "Variable", "Creates a variable in this function.", "var new_variable := 0", "var new_variable = @VALUE@", "" },
		{ "If", "Runs the block below only when the condition is true.", "if true:\n\tpass", "if @VALUE@:\n\tpass", "bool" },
		{ "For Loop", "Repeats the block below for each value.", "for i in range(10):\n\tpass", "for i in range(@VALUE@):\n\tpass", "int" },
		{ "Wait One Frame", "Pauses this function until the next frame.", "await get_tree().process_frame", nullptr, "" },
		{ "Return", "Leaves the function.", "return", "return @VALUE@", "" },
	};
	Vector<GraphScriptNodeEntry> entries;
	for (const Basic &b : basics) {
		GraphScriptNodeEntry e;
		e.name = b.name;
		e.category = "Basics";
		e.description = b.description;
		e.code = String::utf8(b.code);
		if (b.value_template) {
			e.value_template = String::utf8(b.value_template);
			e.value_type = String::utf8(b.value_type);
		}
		entries.push_back(e);
	}
	GraphScriptNodeEntry custom;
	custom.name = "Custom Code...";
	custom.category = "Basics";
	custom.description = "Type any statements to add.";
	custom.custom = true;
	entries.push_back(custom);
	return entries;
}
