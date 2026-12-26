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

#include "graph_script_reader.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/object/script_language.h"
#include "core/templates/hash_map.h"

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
		for (uint32_t p = 0; p < func->parameters.size(); p++) {
			const GP::ParameterNode *param = func->parameters[p];
			if (!param || !param->identifier) {
				continue;
			}
			const String type = text_of(lines, param->datatype_specifier);
			signature += (p > 0 ? ", " : "") + String(param->identifier->name) + (type.is_empty() ? String() : ": " + type);
			if (param->initializer) {
				signature += " = " + text_of(lines, param->initializer);
			} else {
				arguments += (arguments.is_empty() ? String() : ", ") + get_placeholder(type);
			}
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
	};
	static const Basic basics[] = {
		{ "Print", "Writes a message to the Output panel.", "print(\"Hello\")" },
		{ "Variable", "Creates a variable in this function.", "var new_variable := 0" },
		{ "If", "Runs the block below only when the condition is true.", "if true:\n\tpass" },
		{ "For Loop", "Repeats the block below for each value.", "for i in range(10):\n\tpass" },
		{ "Wait One Frame", "Pauses this function until the next frame.", "await get_tree().process_frame" },
		{ "Return", "Leaves the function.", "return" },
	};
	Vector<GraphScriptNodeEntry> entries;
	for (const Basic &b : basics) {
		GraphScriptNodeEntry e;
		e.name = b.name;
		e.category = "Basics";
		e.description = b.description;
		e.code = String::utf8(b.code);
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
