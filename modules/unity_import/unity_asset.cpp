/**************************************************************************/
/*  unity_asset.cpp                                                       */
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

#include "unity_asset.h"

#include "unity_import_report.h"
#include "unity_project.h"
#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "core/io/resource.h"

Variant UnityAsset::resolve_references(const Variant &p_value) {
	if (p_value.get_type() == Variant::ARRAY) {
		Array out;
		for (const Variant &v : Array(p_value)) {
			out.push_back(resolve_references(v));
		}
		return out;
	}
	if (p_value.get_type() != Variant::DICTIONARY) {
		return p_value;
	}
	Dictionary d = p_value;
	if (d.has("fileID")) {
		Dictionary ref;
		ref["__ref"] = "none";
		if (d.has("guid")) {
			const String asset = UnityProject::get_path(String(d["guid"]));
			if (!asset.is_empty()) {
				ref["__ref"] = "asset";
				ref["path"] = asset;
				ref["id"] = UnityYAML::to_int(d["fileID"]);
			}
		}
		return ref;
	}
	Dictionary out;
	for (const Variant &k : d.get_key_list()) {
		out[k] = resolve_references(d[k]);
	}
	return out;
}

Error UnityAsset::read(const String &p_path, Dictionary &r_asset) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	ERR_FAIL_COND_V_MSG(f.is_null(), ERR_FILE_CANT_OPEN, "Cannot open " + p_path);
	if (f->get_length() > MAX_TEXT_SIZE) {
		return ERR_OUT_OF_MEMORY;
	}
	if (!f->get_line().begins_with("%YAML")) {
		return ERR_UNAVAILABLE; // Binary serialization.
	}
	f.unref();
	Vector<UnityYAML::Document> docs;
	if (UnityYAML::parse_file(p_path, docs) != OK || docs.is_empty()) {
		return ERR_PARSE_ERROR;
	}
	const UnityYAML::Document &doc = docs[0];
	r_asset["type"] = doc.type_name;
	r_asset["class_id"] = doc.class_id;
	String script;
	Dictionary fields;
	for (const Variant &k : doc.data.get_key_list()) {
		const String key = k;
		if (key == "m_Script") {
			Dictionary s = doc.data[k];
			if (s.has("guid")) {
				script = UnityProject::get_path(String(s["guid"]));
			}
		} else if (key == "m_Name") {
			r_asset["name"] = doc.data[k];
		} else if (!key.begins_with("m_") || doc.class_id != 114) {
			fields[key] = resolve_references(doc.data[k]);
		}
	}
	r_asset["script"] = script;
	r_asset["fields"] = fields;
	return OK;
}

Error UnityAsset::read_guid(const String &p_guid, Dictionary &r_asset) {
	const String path = UnityProject::get_path(p_guid);
	if (path.is_empty()) {
		return ERR_FILE_NOT_FOUND;
	}
	return read(path, r_asset);
}

Ref<Resource> UnityAsset::make_resource(const Dictionary &p_asset) {
	Ref<Resource> res;
	res.instantiate();
	res->set_meta("unity_asset", p_asset);
	return res;
}
