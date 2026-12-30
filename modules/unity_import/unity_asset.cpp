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
#include "unity_meta_settings.h"
#include "unity_project.h"
#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "core/io/resource.h"

Dictionary UnityAsset::sprite_data(const String &p_texture_path, int64_t p_file_id) {
	Dictionary out;
	const Dictionary meta = UnityProject::get_meta(p_texture_path);
	Dictionary importer;
	for (const Variant &key : meta.get_key_list()) {
		if (String(key).ends_with("Importer") && meta[key].get_type() == Variant::DICTIONARY) {
			importer = meta[key];
			break;
		}
	}
	if (UnityYAML::to_int(importer.get("spriteMode", 1), 1) != 2) {
		return out;
	}
	Dictionary sheet = importer.get("spriteSheet", Dictionary());
	if (sheet.get("sprites", Variant()).get_type() != Variant::ARRAY) {
		return out;
	}
	Array sprites = sheet["sprites"];
	const String wanted_name = UnityProject::get_sub_asset_name(p_texture_path, p_file_id);
	for (const Variant &sv : sprites) {
		if (sv.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary s = sv;
		if (UnityYAML::to_int(s.get("internalID", 0)) != p_file_id && (wanted_name.is_empty() || String(s.get("name", "")) != wanted_name)) {
			continue;
		}
		Dictionary r = s.get("rect", Dictionary());
		Array rect;
		rect.push_back(UnityYAML::to_float(r.get("x", 0)));
		rect.push_back(UnityYAML::to_float(r.get("y", 0)));
		rect.push_back(UnityYAML::to_float(r.get("width", 0)));
		rect.push_back(UnityYAML::to_float(r.get("height", 0)));
		Vector2 pivot(0.5, 0.5);
		const int alignment = (int)UnityYAML::to_int(s.get("alignment", 0));
		if (alignment == 9) {
			pivot = UnityYAML::to_vector2(s.get("pivot", Variant()), pivot);
		} else {
			static const Vector2 ALIGN[9] = { Vector2(0.5, 0.5), Vector2(0, 1), Vector2(0.5, 1), Vector2(1, 1), Vector2(0, 0.5), Vector2(1, 0.5), Vector2(0, 0), Vector2(0.5, 0), Vector2(1, 0) };
			pivot = ALIGN[CLAMP(alignment, 0, 8)];
		}
		Array pv;
		pv.push_back(pivot.x);
		pv.push_back(pivot.y);
		out["name"] = s.get("name", "");
		out["rect"] = rect;
		out["pivot"] = pv;
		out["ppu"] = UnityYAML::to_float(importer.get("spritePixelsToUnits", 100.0), 100.0);
		// Rects are in the pixels of the source image; Maximum Texture Size may have shrunk the imported texture.
		const Vector2i src = UnityMetaSettings::source_image_size(p_texture_path);
		Array ss;
		ss.push_back(src.x);
		ss.push_back(src.y);
		out["source_size"] = ss;
		return out;
	}
	// A sprite sheet without the referenced sprite: the reference falls back to the whole texture.
	UnityImportReport::count("warning:sprite id " + itos(p_file_id) + " is not in the sprite sheet " + UnityImportReport::mark(p_texture_path.get_file()) + " (" + itos(sprites.size()) + " sprites listed), the whole texture is used");
	return out;
}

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
				const Dictionary sprite = sprite_data(asset, UnityYAML::to_int(d["fileID"]));
				if (!sprite.is_empty()) {
					ref["sprite"] = sprite;
				}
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
	if (doc.unparsed_lines > 0) {
		// The parser lost the structure: say where, instead of silently importing a truncated asset.
		String last;
		if (doc.data.size() > 0) {
			last = doc.data.get_key_at_index(doc.data.size() - 1);
		}
		UnityImportReport::count("warning:asset " + UnityImportReport::mark(p_path.get_file()) + ": " + itos(doc.unparsed_lines) + " lines were not read (after field '" + last + "')");
	}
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
		} else if (key == "m_SourceFontFile_EditorRef") {
			// A TextMeshPro or UI Toolkit font asset: the font file it was made from.
			const Dictionary src = doc.data[k];
			if (src.has("guid")) {
				r_asset["font_source"] = UnityProject::get_path(String(src["guid"]));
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
