/**************************************************************************/
/*  unity_import_report.cpp                                               */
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

#include "unity_import_report.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/os/mutex.h"
#include "core/os/os.h"

namespace {

Mutex mutex;
// file -> (key -> count). Small: only keys that actually occurred.
HashMap<String, HashMap<String, int>> per_file;
HashMap<String, String> sections;
bool loaded = false;
bool dirty = false;
uint64_t last_flush_msec = 0;

String current_file;
HashMap<String, int> current_counts;
bool in_file = false;
bool test_mode = false; // No files are written (unit tests).

String stats_path_res() {
	return "res://.godot/unity_import_stats.jsonl";
}

void load_if_needed() {
	if (loaded) {
		return;
	}
	loaded = true;
	Ref<FileAccess> f = FileAccess::open(stats_path_res(), FileAccess::READ);
	if (f.is_null()) {
		return;
	}
	while (!f->eof_reached()) {
		const String line = f->get_line();
		if (line.is_empty()) {
			continue;
		}
		Variant v = JSON::parse_string(line);
		if (v.get_type() != Variant::DICTIONARY) {
			continue;
		}
		Dictionary d = v;
		if (String(d.get("t", "")) == "section") {
			sections[String(d.get("name", ""))] = String(d.get("text", ""));
		} else if (String(d.get("t", "")) == "file") {
			HashMap<String, int> counts;
			Dictionary c = d.get("counts", Dictionary());
			for (const Variant &k : c.get_key_list()) {
				counts[String(k)] = (int)(int64_t)c[k];
			}
			per_file[String(d.get("file", ""))] = counts; // Later lines replace earlier ones.
		}
	}
}

void append_line(const Dictionary &p_record) {
	if (test_mode || !UnityImportReport::is_active()) {
		return;
	}
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_RESOURCES);
	da->make_dir_recursive("res://.godot");
	Ref<FileAccess> f = FileAccess::open(stats_path_res(), FileAccess::READ_WRITE);
	if (f.is_null()) {
		f = FileAccess::open(stats_path_res(), FileAccess::WRITE);
	}
	if (f.is_null()) {
		return;
	}
	f->seek_end();
	f->store_line(JSON::stringify(p_record));
}

} // namespace

void UnityImportReport::begin_file(const String &p_file) {
	MutexLock lock(mutex);
	current_file = p_file.trim_prefix("res://");
	current_counts.clear();
	in_file = true;
}

void UnityImportReport::count(const String &p_key, int p_amount) {
	MutexLock lock(mutex);
	if (!in_file) {
		return;
	}
	current_counts[p_key] += p_amount;
}

void UnityImportReport::end_file() {
	{
		MutexLock lock(mutex);
		if (!in_file) {
			return;
		}
		in_file = false;
		load_if_needed();
		if (current_counts.is_empty()) {
			per_file.erase(current_file);
		} else {
			per_file[current_file] = current_counts;
			Dictionary counts;
			for (const KeyValue<String, int> &kv : current_counts) {
				counts[kv.key] = kv.value;
			}
			Dictionary rec;
			rec["t"] = "file";
			rec["file"] = current_file;
			rec["counts"] = counts;
			append_line(rec);
		}
		dirty = true;
	}
	flush(false);
}

String UnityImportReport::normalize_message(const String &p_message) {
	String m = p_message;
	// Cut paths and quoted names: "Texture could not be loaded: res://a/b.png" -> "Texture could not be loaded".
	const int res = m.find("res://");
	if (res > 0) {
		m = m.substr(0, res).strip_edges().trim_suffix(":");
	}
	String out;
	bool in_quote = false;
	for (int i = 0; i < m.length(); i++) {
		if (m[i] == '\'') {
			if (!in_quote) {
				out += "'...'";
			}
			in_quote = !in_quote;
		} else if (!in_quote) {
			out += m[i];
		}
	}
	// GUIDs (32 hex characters) are asset identifiers too.
	return out.strip_edges();
}

void UnityImportReport::add_section(const String &p_project_dir, const String &p_name, const String &p_text) {
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	da->make_dir_recursive(p_project_dir.path_join(".godot"));
	Ref<FileAccess> f = FileAccess::open(p_project_dir.path_join(".godot/unity_import_stats.jsonl"), FileAccess::READ_WRITE);
	if (f.is_null()) {
		f = FileAccess::open(p_project_dir.path_join(".godot/unity_import_stats.jsonl"), FileAccess::WRITE);
	}
	if (f.is_null()) {
		return;
	}
	f->seek_end();
	Dictionary rec;
	rec["t"] = "section";
	rec["name"] = p_name;
	rec["text"] = p_text;
	f->store_line(JSON::stringify(rec));
}

bool UnityImportReport::is_summary_only() {
	return ProjectSettings::get_singleton() && ProjectSettings::get_singleton()->has_setting("unity_import/report/summary_only") && bool(GLOBAL_GET("unity_import/report/summary_only"));
}

// Summary mode lists no file names: words that look like a file name become <file>, sizes like 2048x1024 become <size>, so lines
// that differ only in the file merge into one.
static String _unmark(const String &p_text, bool p_summary_only) {
	String out;
	bool inside = false;
	for (int i = 0; i < p_text.length(); i++) {
		const char32_t c = p_text[i];
		if (c == 0x2063) {
			inside = true;
			if (p_summary_only) {
				out += "<name>";
			}
		} else if (c == 0x2064) {
			inside = false;
		} else if (!inside || !p_summary_only) {
			out += c;
		}
	}
	return out;
}

String UnityImportReport::unmark(const String &p_text) {
	return _unmark(p_text, false);
}

static String _scrub_names(const String &p_key) {
	static const char *extensions[] = { "png", "jpg", "jpeg", "tga", "psd", "bmp", "exr", "hdr", "tif", "tiff", "gif", "prefab", "unity", "mat", "asset", "anim", "controller", "overridecontroller", "cs", "shader", "cginc", "fbx", "obj", "blend", "ogg", "wav", "mp3", "ttf", "otf", "meta", "mask", "physicmaterial2d", "physicmaterial", "flare", "cubemap", "spriteatlas", "playable", "signal", "uxml", "uss", "tss", "json", "txt", "xml" };
	Vector<String> words = p_key.split(" ");
	for (int i = 0; i < words.size(); i++) {
		String w = words[i];
		String tail;
		while (w.length() > 1 && (w.ends_with(":") || w.ends_with(",") || w.ends_with(";") || w.ends_with(")") || w.ends_with("'") || w.ends_with("\""))) {
			tail = w.right(1) + tail;
			w = w.left(w.length() - 1);
		}
		const int dot = w.rfind(".");
		if (dot > 0 && dot < w.length() - 1) {
			const String ext = w.substr(dot + 1).to_lower();
			for (const char *e : extensions) {
				if (ext == e) {
					words.write[i] = "<file>" + tail;
					break;
				}
			}
			continue;
		}
		if (w.length() >= 6 && w.is_valid_int()) {
			words.write[i] = "<id>" + tail;
			continue;
		}
		const int x = w.find("x");
		if (x > 0 && x < w.length() - 1 && w.substr(0, x).is_valid_int() && w.substr(x + 1).is_valid_int()) {
			words.write[i] = "<size>" + tail;
		}
	}
	return String(" ").join(words);
}

String UnityImportReport::build_markdown(bool p_summary_only) {
	MutexLock lock(mutex);
	load_if_needed();

	// Totals per key: how often, in how many files.
	struct Total {
		int64_t count = 0;
		int files = 0;
		Vector<String> examples;
	};
	HashMap<String, Total> totals;
	for (const KeyValue<String, HashMap<String, int>> &f : per_file) {
		for (const KeyValue<String, int> &kv : f.value) {
			Total &t = totals[p_summary_only ? _scrub_names(_unmark(kv.key, true)) : _unmark(kv.key, false)];
			t.count += kv.value;
			t.files++;
			if (t.examples.size() < 5) {
				t.examples.push_back(f.key);
			}
		}
	}
	Vector<String> keys;
	for (const KeyValue<String, Total> &kv : totals) {
		keys.push_back(kv.key);
	}
	struct ByCount {
		const HashMap<String, Total> *t;
		bool operator()(const String &a, const String &b) const {
			const int64_t ca = t->get(a).count;
			const int64_t cb = t->get(b).count;
			return ca != cb ? ca > cb : a < b;
		}
	};
	ByCount cmp;
	cmp.t = &totals;
	keys.sort_custom<ByCount>(cmp);

	String out = "# Unity import report\n\n";
	out += p_summary_only ? "Summary mode: no file or asset names are listed.\n\n" : "";
	int files_with_losses = 0;
	for (const KeyValue<String, HashMap<String, int>> &f : per_file) {
		for (const KeyValue<String, int> &kv : f.value) {
			if (!kv.key.begins_with("converted:")) {
				files_with_losses++;
				break;
			}
		}
	}
	out += vformat("%d files had something that was not taken over.\n\n", files_with_losses);

	const char *categories[] = { "converted", "component", "shader", "setting", "package", "script", "warning" };
	const char *titles[] = { "Unity components and the Godot node class they became", "Components without a counterpart", "Shaders replaced by a standard material", "Importer settings not applied", "Packages", "Scripts", "Other" };
	for (int c = 0; c < 7; c++) {
		const String prefix = String(categories[c]) + ":";
		String block;
		for (const String &k : keys) {
			if (!k.begins_with(prefix)) {
				continue;
			}
			const Total &t = totals[k];
			block += vformat("| %d | %d | %s |", (int)t.count, t.files, k.trim_prefix(prefix));
			if (!p_summary_only) {
				block += " " + String(", ").join(t.examples).replace("|", "/") + " |";
			} else {
				block += " |";
			}
			block += "\n";
		}
		if (!block.is_empty()) {
			out += "## " + String(titles[c]) + "\n\n| uses | files | what | " + String(p_summary_only ? "" : "examples") + " |\n|---|---|---|---|\n" + block + "\n";
		}
	}
	// Counts with another prefix (ui:, tilemap:, prefab instance:, animation:, ...) are listed too, so nothing counted is hidden.
	{
		String block;
		for (const String &k : keys) {
			bool known = false;
			for (int c = 0; c < 7; c++) {
				known = known || k.begins_with(String(categories[c]) + ":");
			}
			if (known || !k.contains(":")) {
				continue;
			}
			const Total &t = totals[k];
			block += vformat("| %d | %d | %s |", (int)t.count, t.files, k.replace("|", "/"));
			block += p_summary_only ? " |\n" : " " + String(", ").join(t.examples).replace("|", "/") + " |\n";
		}
		if (!block.is_empty()) {
			out += "## More details\n\n| uses | files | what | " + String(p_summary_only ? "" : "examples") + " |\n|---|---|---|---|\n" + block + "\n";
		}
	}
	for (const KeyValue<String, String> &kv : sections) {
		out += kv.value + "\n";
	}
	return out;
}

void UnityImportReport::flush(bool p_force) {
	{
		MutexLock lock(mutex);
		if (test_mode || (!dirty && !p_force) || !is_active()) {
			return;
		}
		const uint64_t now = OS::get_singleton()->get_ticks_msec();
		if (!p_force && now - last_flush_msec < 5000) {
			return;
		}
		last_flush_msec = now;
		dirty = false;
	}
	const String md = build_markdown(is_summary_only());
	write_if_changed("res://unity_import_report.md", md);
}

bool UnityImportReport::is_active() {
	ProjectSettings *ps = ProjectSettings::get_singleton();
	return ps && ps->has_setting("unity_import/source_unity_version");
}

bool UnityImportReport::write_if_changed(const String &p_path, const String &p_text) {
	if (FileAccess::exists(p_path) && FileAccess::get_file_as_string(p_path) == p_text) {
		return false;
	}
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	if (f.is_null()) {
		return false;
	}
	f->store_string(p_text);
	return true;
}

void UnityImportReport::reset_for_tests() {
	MutexLock lock(mutex);
	per_file.clear();
	sections.clear();
	loaded = true; // Do not read the file of a real project.
	test_mode = true;
	dirty = false;
	in_file = false;
	current_counts.clear();
}
