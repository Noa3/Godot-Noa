/**************************************************************************/
/*  content_unity_import.cpp                                              */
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

#include "content_unity_import.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "core/object/class_db.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"

static const char *ADDRESSABLES_DIR = "res://Assets/AddressableAssetsData";

static String _unquote(const String &p_text) {
	String s = p_text.strip_edges();
	if (s.length() >= 2 && ((s.begins_with("'") && s.ends_with("'")) || (s.begins_with("\"") && s.ends_with("\"")))) {
		s = s.substr(1, s.length() - 2);
	}
	return s;
}

static int _indent(const String &p_line) {
	int i = 0;
	while (i < p_line.length() && p_line[i] == ' ') {
		i++;
	}
	return i;
}

// "key: value" from a trimmed line; false if the line has no such key.
static bool _key_value(const String &p_line, const String &p_key, String &r_value) {
	const String t = p_line.strip_edges().trim_prefix("- ");
	if (!t.begins_with(p_key + ":")) {
		return false;
	}
	r_value = _unquote(t.substr(p_key.length() + 1));
	return true;
}

// The guid in "{fileID: 1, guid: abc, type: 2}".
static String _guid_in(const String &p_text) {
	const int at = p_text.find("guid:");
	if (at < 0) {
		return String();
	}
	String rest = p_text.substr(at + 5).strip_edges();
	int end = 0;
	while (end < rest.length() && rest[end] != ',' && rest[end] != '}' && rest[end] != ' ') {
		end++;
	}
	return rest.left(end);
}

static bool _is_guid(const String &p_text) {
	if (p_text.length() != 32) {
		return false;
	}
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

static Vector<String> _lines(const String &p_path) {
	return FileAccess::get_file_as_string(p_path).replace("\r", "").split("\n", true);
}

// GUID -> res:// path of every asset that has a .meta file next to it.
static void _scan_meta(const String &p_dir, HashMap<String, String> &r_guids) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	da->list_dir_begin();
	String f = da->get_next();
	while (!f.is_empty()) {
		if (f.begins_with(".")) {
			f = da->get_next();
			continue;
		}
		const String full = p_dir.path_join(f);
		if (da->current_is_dir()) {
			_scan_meta(full, r_guids);
		} else if (f.ends_with(".meta")) {
			Ref<FileAccess> fa = FileAccess::open(full, FileAccess::READ);
			for (int i = 0; i < 30 && fa.is_valid() && !fa->eof_reached(); i++) {
				const String line = fa->get_line();
				String v;
				if (_key_value(line, "guid", v)) {
					r_guids[v] = full.trim_suffix(".meta");
					break;
				}
			}
		}
		f = da->get_next();
	}
	da->list_dir_end();
}

static String _make_group_name(const String &p_unity_name, HashSet<String> &r_used) {
	String name = p_unity_name.strip_edges();
	name = name.replace("(Default)", "").strip_edges();
	String out;
	for (int i = 0; i < name.length(); i++) {
		const char32_t c = name[i];
		const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
		const char32_t r = ok ? c : U'_';
		if (r == U'_' && (out.is_empty() || out.ends_with("_"))) {
			continue;
		}
		out += String::chr(r);
	}
	out = out.trim_suffix("_").left(44);
	if (out.is_empty()) {
		out = "group";
	}
	String candidate = out;
	int n = 2;
	while (r_used.has(candidate)) {
		candidate = out + "_" + itos(n++);
	}
	r_used.insert(candidate);
	return candidate;
}

bool ContentUnityImport::has_addressables() {
	return DirAccess::dir_exists_absolute(String(ADDRESSABLES_DIR).path_join("AssetGroups"));
}

Ref<ContentGroups> ContentUnityImport::read_addressables(String &r_report, int &r_entries) {
	r_entries = 0;
	const String groups_dir = String(ADDRESSABLES_DIR).path_join("AssetGroups");
	if (!DirAccess::dir_exists_absolute(groups_dir)) {
		r_report = TTR("This project has no Unity Addressables setup (Assets/AddressableAssetsData/AssetGroups is missing).");
		return Ref<ContentGroups>();
	}
	HashMap<String, String> guids;
	_scan_meta("res://", guids);

	// Names of the profile variables ("Remote.LoadPath"): a group is remote when its load path is one of the Remote ones.
	HashMap<String, String> profile_names;
	{
		const String settings = String(ADDRESSABLES_DIR).path_join("AddressableAssetSettings.asset");
		if (FileAccess::exists(settings)) {
			const Vector<String> lines = _lines(settings);
			String last_id;
			for (const String &line : lines) {
				String v;
				if (_key_value(line, "m_Id", v)) {
					last_id = v;
				} else if (_key_value(line, "m_Name", v) && !last_id.is_empty()) {
					profile_names[last_id] = v;
					last_id = String();
				}
			}
		}
	}

	Vector<String> files;
	{
		Ref<DirAccess> da = DirAccess::open(groups_dir);
		for (const String &f : da->get_files()) {
			if (f.ends_with(".asset")) {
				files.push_back(f);
			}
		}
		files.sort();
	}

	Ref<ContentGroups> result;
	result.instantiate();
	TypedArray<ContentGroup> out_groups;
	HashSet<String> used_names;
	String report;
	int skipped_entries = 0;
	int removed_groups = 0;

	for (const String &file : files) {
		const Vector<String> lines = _lines(groups_dir.path_join(file));
		String unity_name;
		Vector<String> schema_guids;
		struct Raw {
			String guid;
			String address;
			Vector<String> labels;
		};
		Vector<Raw> raw_entries;

		int entries_indent = -1;
		bool in_labels = false;
		bool in_schemas = false;
		int schemas_indent = -1;
		for (const String &line : lines) {
			if (line.strip_edges().is_empty()) {
				continue;
			}
			const int ind = _indent(line);
			String v;
			if (entries_indent >= 0) {
				if (ind <= entries_indent && !line.strip_edges().begins_with("- ")) {
					entries_indent = -1;
					in_labels = false;
				} else {
					if (_key_value(line, "m_GUID", v) && line.strip_edges().begins_with("- ")) {
						Raw r;
						r.guid = v;
						raw_entries.push_back(r);
						in_labels = false;
					} else if (_key_value(line, "m_Address", v) && !raw_entries.is_empty()) {
						raw_entries.write[raw_entries.size() - 1].address = v;
						in_labels = false;
					} else if (line.strip_edges().begins_with("m_SerializedLabels:")) {
						in_labels = !line.contains("[]");
					} else if (in_labels && line.strip_edges().begins_with("- ") && !raw_entries.is_empty()) {
						raw_entries.write[raw_entries.size() - 1].labels.push_back(_unquote(line.strip_edges().substr(2)));
					} else if (in_labels && !line.strip_edges().begins_with("- ")) {
						in_labels = false;
					}
					continue;
				}
			}
			if (in_schemas) {
				if (line.strip_edges().begins_with("- ") && ind >= schemas_indent) {
					const String g = _guid_in(line);
					if (!g.is_empty()) {
						schema_guids.push_back(g);
					}
					continue;
				}
				if (ind < schemas_indent) {
					in_schemas = false;
				}
			}
			if (_key_value(line, "m_GroupName", v)) {
				unity_name = v;
			} else if (line.strip_edges().begins_with("m_SerializeEntries:") && !line.contains("[]")) {
				entries_indent = ind;
			} else if (line.strip_edges().begins_with("m_Schemas:")) {
				in_schemas = true;
				schemas_indent = ind;
			}
		}
		if (unity_name.is_empty()) {
			unity_name = file.get_basename();
		}

		// Delivery and "include in build" from the schemas of the group.
		bool remote = false;
		bool include = true;
		for (const String &sg : schema_guids) {
			if (!guids.has(sg)) {
				continue;
			}
			const Vector<String> sl = _lines(guids[sg]);
			bool next_is_load_path_id = false;
			for (const String &line : sl) {
				String v;
				if (_key_value(line, "m_IncludeInBuild", v) && v == "0") {
					include = false;
				}
				if (line.strip_edges().begins_with("m_LoadPath:")) {
					next_is_load_path_id = true;
				} else if (next_is_load_path_id && _key_value(line, "m_Id", v)) {
					next_is_load_path_id = false;
					if (profile_names.has(v) && profile_names[v].to_lower().begins_with("remote")) {
						remote = true;
					}
				}
			}
		}
		if (!include) {
			removed_groups++;
			report += vformat(TTR("Group \"%s\": not included in the Unity build, left out."), unity_name) + "\n";
			continue;
		}

		Ref<ContentGroup> group;
		group.instantiate();
		const String name = _make_group_name(unity_name, used_names);
		group->set_group_name(name);
		// Local groups in Unity are part of the game: Bundled keeps that. Remote ones become packs for a server.
		group->set_delivery(remote ? ContentGroup::DELIVERY_REMOTE_PACK : ContentGroup::DELIVERY_BUNDLED);

		TypedArray<ContentEntry> entries;
		int added = 0;
		for (const Raw &r : raw_entries) {
			if (!_is_guid(r.guid) || !guids.has(r.guid)) {
				skipped_entries++;
				continue;
			}
			Ref<ContentEntry> e;
			e.instantiate();
			const String path = guids[r.guid];
			e->set_asset_path(path);
			// Unity's default address is the asset path: leave it empty then, our default is the same path.
			if (!r.address.is_empty() && r.address != path.trim_prefix("res://")) {
				e->set_address(r.address);
			}
			if (!r.labels.is_empty()) {
				PackedStringArray labels;
				for (const String &l : r.labels) {
					labels.push_back(l);
				}
				e->set_labels(labels);
			}
			entries.push_back(e);
			added++;
		}
		group->set_entries(entries);
		out_groups.push_back(group);
		r_entries += added;
		report += vformat(TTR("Group \"%s\" (Unity: \"%s\"): %d entries, %s."), name, unity_name, added, remote ? TTR("Remote Pack") : TTR("Bundled")) + "\n";
	}
	result->set_groups(out_groups);

	if (skipped_entries > 0) {
		report += vformat(TTR("%d entries were skipped because their asset is not in the project (missing .meta file, built-in data, or the folder was not copied)."), skipped_entries) + "\n";
	}
	report += "\n" + TTR("Unity's own asset bundles are not read and not needed: the packs are built again from the project files by the export. Scripts and native code in a Remote group are refused by the export unless \"Allow Code In Packs\" is on (see the Content Packs docs).") + "\n";
	r_report = report;
	return result;
}

Dictionary ContentUnityImport::import_addressables(const String &p_save_path, bool p_overwrite) {
	Dictionary result;
	result["ok"] = false;
	String report;
	int entries = 0;
	Ref<ContentGroups> groups = read_addressables(report, entries);
	result["report"] = report;
	if (groups.is_null()) {
		return result;
	}
	result["groups"] = groups->get_groups().size();
	result["entries"] = entries;
	const String path = p_save_path.is_empty() ? ContentGroups::get_default_path() : p_save_path;
	if (FileAccess::exists(path) && !p_overwrite) {
		result["report"] = vformat(TTR("%s exists already and was not changed."), path) + "\n" + report;
		return result;
	}
	if (ResourceSaver::save(groups, path) != OK) {
		result["report"] = vformat(TTR("Could not save %s."), path) + "\n" + report;
		return result;
	}
	result["saved_path"] = path;
	result["ok"] = true;
	return result;
}

void ContentUnityImport::_bind_methods() {
	ClassDB::bind_static_method("ContentUnityImport", D_METHOD("has_addressables"), &ContentUnityImport::has_addressables);
	ClassDB::bind_static_method("ContentUnityImport", D_METHOD("import_addressables", "save_path", "overwrite"), &ContentUnityImport::import_addressables, DEFVAL(String()), DEFVAL(false));
}
