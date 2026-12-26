/**************************************************************************/
/*  graph_script_layout.cpp                                               */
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

#include "graph_script_layout.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"

namespace {
constexpr int LAYOUT_VERSION = 1;
}

String GraphScriptLayout::get_layout_path(const String &p_script_path) {
	return p_script_path + ".layout";
}

String GraphScriptLayout::node_key(const GraphScriptFunction &p_function, const GraphScriptNode &p_node) {
	if (!p_node.range.is_valid() || !p_function.range.is_valid()) {
		return "id" + itos(p_node.id) + ":" + p_node.title;
	}
	return itos(p_node.range.start_line - p_function.range.start_line) + ":" + itos(p_node.range.start_column) + ":" + p_node.title;
}

String GraphScriptLayout::function_key(const GraphScriptFunction &p_function, bool p_folded) {
	return p_folded ? p_function.name : p_function.name + " (all values as nodes)";
}

Dictionary GraphScriptLayout::parse(const String &p_text) {
	Dictionary result;
	if (p_text.strip_edges().is_empty()) {
		return result;
	}
	// Not JSON::parse_string: a damaged file is no reason for an error message.
	Ref<JSON> json;
	json.instantiate();
	if (json->parse(p_text) != OK) {
		return result;
	}
	const Variant parsed = json->get_data();
	if (parsed.get_type() != Variant::DICTIONARY) {
		return result;
	}
	const Dictionary data = parsed;
	if (!data.has("functions") || data["functions"].get_type() != Variant::DICTIONARY) {
		return result;
	}
	const Dictionary functions = data["functions"];
	Dictionary clean;
	const Array function_keys = functions.keys();
	for (const Variant &key : function_keys) {
		if (functions[key].get_type() != Variant::DICTIONARY) {
			continue;
		}
		const Dictionary positions = functions[key];
		Dictionary kept;
		const Array node_keys = positions.keys();
		for (const Variant &node_key : node_keys) {
			if (positions[node_key].get_type() != Variant::ARRAY) {
				continue;
			}
			const Array xy = positions[node_key];
			if (xy.size() == 2 && xy[0].is_num() && xy[1].is_num()) {
				kept[String(node_key)] = Vector2(xy[0], xy[1]);
			}
		}
		if (!kept.is_empty()) {
			clean[String(key)] = kept;
		}
	}
	result = clean;
	return result;
}

String GraphScriptLayout::serialize(const Dictionary &p_data) {
	Dictionary functions;
	const Array data_keys = p_data.keys();
	for (const Variant &key : data_keys) {
		const Dictionary positions = p_data[key];
		Dictionary written;
		const Array node_keys = positions.keys();
		for (const Variant &node_key : node_keys) {
			const Vector2 p = positions[node_key];
			Array xy;
			// Whole pixels are enough and keep the file stable.
			xy.push_back(Math::round(p.x));
			xy.push_back(Math::round(p.y));
			written[node_key] = xy;
		}
		functions[key] = written;
	}
	Dictionary root;
	root["version"] = LAYOUT_VERSION;
	root["functions"] = functions;
	return JSON::stringify(root, "\t", true) + "\n";
}

bool GraphScriptLayout::get_position(const Dictionary &p_data, const String &p_function_key, const String &p_node_key, Vector2 &r_position) {
	if (!p_data.has(p_function_key)) {
		return false;
	}
	const Dictionary positions = p_data[p_function_key];
	if (!positions.has(p_node_key)) {
		return false;
	}
	r_position = positions[p_node_key];
	return true;
}

void GraphScriptLayout::set_function(Dictionary &r_data, const String &p_function_key, const Dictionary &p_positions) {
	if (p_positions.is_empty()) {
		r_data.erase(p_function_key);
	} else {
		r_data[p_function_key] = p_positions;
	}
}

Dictionary GraphScriptLayout::load(const String &p_script_path) {
	const String path = get_layout_path(p_script_path);
	if (!FileAccess::exists(path)) {
		return Dictionary();
	}
	return parse(FileAccess::get_file_as_string(path));
}

Error GraphScriptLayout::save(const String &p_script_path, const Dictionary &p_data) {
	const String path = get_layout_path(p_script_path);
	if (p_data.is_empty()) {
		if (FileAccess::exists(path)) {
			Ref<DirAccess> dir = DirAccess::create_for_path(path);
			return dir.is_valid() ? dir->remove(path) : ERR_CANT_OPEN;
		}
		return OK;
	}
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE, &err);
	if (file.is_null()) {
		return err;
	}
	file->store_string(serialize(p_data));
	return OK;
}
