/**************************************************************************/
/*  content_analyzer.cpp                                                  */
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

#include "content_analyzer.h"

#include "core/io/file_access.h"
#include "editor/file_system/editor_file_system.h"

static bool _is_path_char_end(char32_t c) {
	return c == '"' || c == '\'' || c == '\n' || c == '\r' || c == ' ' || c == '\t' || c == ')' || c == ']' || c == ',' || c == ';' || c == '\\' || c == '{' || c == '}' || c == '<' || c == '>';
}

// Every "res://..." in a text.
static void _scan_paths(const String &p_text, Vector<String> &r_paths) {
	int from = 0;
	while (true) {
		const int at = p_text.find("res://", from);
		if (at < 0) {
			break;
		}
		int end = at + 6;
		while (end < p_text.length() && !_is_path_char_end(p_text[end])) {
			end++;
		}
		r_paths.push_back(p_text.substr(at, end - at));
		from = end;
	}
}

static void _collect_files(EditorFileSystemDirectory *p_dir, Vector<String> &r_files, HashMap<String, Vector<String>> &r_deps) {
	for (int i = 0; i < p_dir->get_file_count(); i++) {
		const String path = p_dir->get_file_path(i);
		r_files.push_back(path);
		Vector<String> deps = p_dir->get_file_deps(i);
		if (!deps.is_empty()) {
			r_deps[path] = deps;
		}
	}
	for (int i = 0; i < p_dir->get_subdir_count(); i++) {
		_collect_files(p_dir->get_subdir(i), r_files, r_deps);
	}
}

static int64_t _file_size(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	return f.is_valid() ? int64_t(f->get_length()) : 0;
}

bool ContentAnalyzer::is_code_file(const String &p_path) {
	const String ext = p_path.get_extension().to_lower();
	return ext == "gd" || ext == "gdc" || ext == "cs" || ext == "gdextension" || ext == "so" || ext == "dll" || ext == "dylib" || ext == "jar" || ext == "dex" || ext == "wasm";
}

ContentAnalyzer::Result ContentAnalyzer::analyze(const Ref<ContentGroups> &p_groups, const Options &p_options) {
	Result result;
	ERR_FAIL_COND_V(p_groups.is_null(), result);

	Vector<String> problems;
	result.items = p_groups->collect_items(&problems);
	for (const String &p : problems) {
		result.errors.push_back(p);
	}

	// Delivery per group, with what the platform can do.
	TypedArray<ContentGroup> groups = p_groups->get_groups();
	Vector<String> pack_group_names;
	for (int i = 0; i < groups.size(); i++) {
		Ref<ContentGroup> g = groups[i];
		if (g.is_null() || !ContentGroups::is_valid_group_name(g->get_group_name()) || result.delivery.has(g->get_group_name())) {
			continue;
		}
		int d = int(g->get_delivery());
		if (d == ContentGroup::DELIVERY_LOCAL_PACK && !p_options.local_supported) {
			result.warnings.push_back(vformat("Group \"%s\" is a Local Pack, which %s cannot ship next to the game. Its files stay in the main pack.", g->get_group_name(), p_options.platform_name));
			d = ContentGroup::DELIVERY_BUNDLED;
		}
		result.delivery[g->get_group_name()] = d;
		if (d != ContentGroup::DELIVERY_BUNDLED) {
			pack_group_names.push_back(g->get_group_name());
		}
	}
	if (pack_group_names.is_empty()) {
		return result;
	}

	// The project: all files, what they refer to.
	ERR_FAIL_NULL_V(EditorFileSystem::get_singleton(), result);
	Vector<String> all_files;
	HashMap<String, Vector<String>> deps;
	_collect_files(EditorFileSystem::get_singleton()->get_filesystem(), all_files, deps);
	HashSet<String> file_set;
	for (const String &f : all_files) {
		file_set.insert(f);
	}
	// Scripts name files in their text (preload, load with a plain string); the file system cache does not see those.
	for (const String &f : all_files) {
		if (f.ends_with(".gd")) {
			Vector<String> found;
			_scan_paths(FileAccess::get_file_as_string(f), found);
			for (const String &p : found) {
				if (file_set.has(p) && p != f) {
					deps[f].push_back(p);
				}
			}
		}
	}

	// What the main game refers to by itself: the project settings and the files that must stay.
	HashSet<String> main_refs;
	{
		Vector<String> found;
		_scan_paths(FileAccess::get_file_as_string("res://project.godot"), found);
		for (const String &p : found) {
			main_refs.insert(p);
		}
		for (const String &keep : p_groups->get_keep_in_main_pack()) {
			String k = keep.strip_edges();
			if (k.is_empty()) {
				continue;
			}
			if (!k.begins_with("res://")) {
				k = "res://" + k;
			}
			for (const String &f : all_files) {
				if (f == k || f.begins_with(k.trim_suffix("/") + "/") || f.matchn(k)) {
					main_refs.insert(f);
				}
			}
		}
	}

	// Files named in groups.
	HashMap<String, Vector<String>> pinned; // File -> groups.
	for (const ContentGroups::Item &item : result.items) {
		Vector<String> &v = pinned[item.path];
		if (!v.has(item.group)) {
			v.push_back(item.group);
		}
	}
	HashMap<String, HashSet<String>> roots; // Pack group -> its files.
	for (const KeyValue<String, Vector<String>> &kv : pinned) {
		for (const String &g : kv.value) {
			if (result.delivery.has(g) && result.delivery[g] != ContentGroup::DELIVERY_BUNDLED) {
				roots[g].insert(kv.key);
			}
		}
		int pack_count = 0;
		for (const String &g : kv.value) {
			if (result.delivery.has(g) && result.delivery[g] != ContentGroup::DELIVERY_BUNDLED) {
				pack_count++;
			}
		}
		if (pack_count > 1) {
			result.warnings.push_back(vformat("\"%s\" is in more than one pack group; every pack gets a copy.", kv.key));
		}
	}

	if (!p_options.allow_code) {
		for (const KeyValue<String, HashSet<String>> &kv : roots) {
			for (const String &f : kv.value) {
				if (is_code_file(f)) {
					result.errors.push_back(vformat("\"%s\" is code and is in the pack group \"%s\". Game stores do not allow downloaded code, so packs hold no scripts or native libraries by default. Move it out of the group (it stays in the game), or allow code in packs in the export options.", f, kv.key));
				}
			}
		}
	}

	const auto is_pinned_to_pack = [&](const String &p_file) {
		HashMap<String, Vector<String>>::ConstIterator it = pinned.find(p_file);
		if (!it) {
			return false;
		}
		for (const String &g : it->value) {
			if (result.delivery.has(g) && result.delivery[g] != ContentGroup::DELIVERY_BUNDLED) {
				return true;
			}
		}
		return false;
	};

	// Step 1: everything a pack group could pull in (candidates).
	HashMap<String, HashSet<String>> reach; // Pack group -> candidate files (without its own roots).
	for (const String &g : pack_group_names) {
		HashSet<String> seen;
		Vector<String> stack;
		for (const String &r : roots[g]) {
			stack.push_back(r);
		}
		while (!stack.is_empty()) {
			const String cur = stack[stack.size() - 1];
			stack.resize(stack.size() - 1);
			HashMap<String, Vector<String>>::ConstIterator it = deps.find(cur);
			if (!it) {
				continue;
			}
			for (const String &d : it->value) {
				if (!file_set.has(d) || seen.has(d) || pinned.has(d)) {
					continue; // Pinned files travel with their own groups.
				}
				seen.insert(d);
				stack.push_back(d);
			}
		}
		reach[g] = seen;
	}

	HashSet<String> candidates;
	for (const KeyValue<String, HashSet<String>> &kv : reach) {
		for (const String &f : kv.value) {
			// Code is never pulled into a pack on its own: it stays in the game, and what only it needs stays too.
			if (p_options.allow_code || !is_code_file(f)) {
				candidates.insert(f);
			}
		}
	}

	// Step 2: a candidate that something outside the packs refers to stays in the main pack, and so does what only it needs.
	HashMap<String, Vector<String>> referrers;
	for (const KeyValue<String, Vector<String>> &kv : deps) {
		for (const String &d : kv.value) {
			if (candidates.has(d)) {
				referrers[d].push_back(kv.key);
			}
		}
	}
	bool changed = true;
	while (changed) {
		changed = false;
		Vector<String> drop;
		for (const String &c : candidates) {
			if (main_refs.has(c)) {
				drop.push_back(c);
				continue;
			}
			HashMap<String, Vector<String>>::ConstIterator it = referrers.find(c);
			if (!it) {
				continue;
			}
			for (const String &x : it->value) {
				if (!candidates.has(x) && !is_pinned_to_pack(x)) {
					drop.push_back(c);
					break;
				}
			}
		}
		for (const String &c : drop) {
			candidates.erase(c);
			changed = true;
		}
	}

	// Step 3: who holds what. A pack takes the candidates it reaches without going through the main pack.
	HashMap<String, HashSet<String>> pack_files;
	HashMap<String, HashSet<String>> pack_requires;
	for (const String &g : pack_group_names) {
		HashSet<String> mine;
		for (const String &r : roots[g]) {
			mine.insert(r);
		}
		HashSet<String> seen;
		Vector<String> stack;
		for (const String &r : roots[g]) {
			stack.push_back(r);
		}
		while (!stack.is_empty()) {
			const String cur = stack[stack.size() - 1];
			stack.resize(stack.size() - 1);
			HashMap<String, Vector<String>>::ConstIterator it = deps.find(cur);
			if (!it) {
				continue;
			}
			for (const String &d : it->value) {
				if (!file_set.has(d)) {
					continue;
				}
				if (pinned.has(d)) {
					if (!roots[g].has(d)) {
						for (const String &og : pinned[d]) {
							if (og != g && result.delivery.has(og) && result.delivery[og] != ContentGroup::DELIVERY_BUNDLED) {
								pack_requires[g].insert(og);
							}
						}
					}
					continue;
				}
				if (candidates.has(d) && !seen.has(d)) {
					seen.insert(d);
					mine.insert(d);
					stack.push_back(d);
				}
			}
		}
		pack_files[g] = mine;
	}

	for (const String &g : pack_group_names) {
		PackInfo info;
		info.name = g;
		info.delivery = result.delivery[g];
		info.files = pack_files[g];
		info.requires_groups = pack_requires[g];
		for (const String &f : info.files) {
			info.bytes += _file_size(f);
			result.owners[f].push_back(g);
		}
		result.packs.push_back(info);
	}

	for (const KeyValue<String, Vector<String>> &kv : result.owners) {
		if (kv.value.size() > 1) {
			Duplicate dup;
			dup.path = kv.key;
			dup.packs = kv.value;
			dup.packs.sort();
			dup.size = _file_size(kv.key);
			result.duplicate_bytes += dup.size * (kv.value.size() - 1);
			result.duplicates.push_back(dup);
		}
	}
	struct BySize {
		bool operator()(const Duplicate &a, const Duplicate &b) const { return a.size > b.size; }
	};
	result.duplicates.sort_custom<BySize>();

	// What the main game uses from a pack: this cannot work before the pack is there.
	for (const String &f : all_files) {
		if (result.owners.has(f) || is_pinned_to_pack(f)) {
			continue;
		}
		HashMap<String, Vector<String>>::ConstIterator it = deps.find(f);
		if (!it) {
			continue;
		}
		for (const String &d : it->value) {
			if (is_pinned_to_pack(d) && !result.owners.has(f)) {
				result.warnings.push_back(vformat("\"%s\" stays in the main pack but needs \"%s\" from the pack group \"%s\". Load it through ContentPacks, or move it into a group.", f, d, pinned[d][0]));
				break;
			}
		}
	}
	for (const String &p : main_refs) {
		if (is_pinned_to_pack(p) && p != "res://project.godot") {
			result.warnings.push_back(vformat("The project settings name \"%s\", which is in the pack group \"%s\". It is not there when the game starts.", p, pinned[p][0]));
		}
	}
	return result;
}

String ContentAnalyzer::make_report(const Result &p_result) {
	String s;
	static const char *delivery_names[] = { "Bundled", "Local Pack", "Remote Pack" };
	s += vformat("Content groups: %d with their own pack, %d addresses.\n", p_result.packs.size(), p_result.items.size());
	for (const PackInfo &p : p_result.packs) {
		s += vformat("  %s (%s): %d files, about %s of source files", p.name, delivery_names[CLAMP(p.delivery, 0, 2)], p.files.size(), String::humanize_size(p.bytes));
		if (!p.requires_groups.is_empty()) {
			Vector<String> req;
			for (const String &r : p.requires_groups) {
				req.push_back(r);
			}
			req.sort();
			s += ", needs " + String(", ").join(req);
		}
		s += "\n";
	}
	if (!p_result.duplicates.is_empty()) {
		s += vformat("\nFiles that two or more packs need and therefore exist in each of them (%s extra in total, source size):\n", String::humanize_size(p_result.duplicate_bytes));
		int shown = 0;
		for (const Duplicate &d : p_result.duplicates) {
			s += vformat("  %s (%s) in %s\n", d.path, String::humanize_size(d.size), String(", ").join(d.packs));
			if (++shown >= 40) {
				s += vformat("  ... and %d more\n", p_result.duplicates.size() - shown);
				break;
			}
		}
		s += "To keep one copy, put such a file into a group of its own; the packs that need it then load that group first.\n";
	}
	for (const String &w : p_result.warnings) {
		s += "\nWarning: " + w;
	}
	for (const String &e : p_result.errors) {
		s += "\nError: " + e;
	}
	return s;
}
