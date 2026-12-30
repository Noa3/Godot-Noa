/**************************************************************************/
/*  extension_catalog.cpp                                                 */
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

#ifdef TOOLS_ENABLED

#include "extension_catalog.h"

#include "package_manager.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/zip_io.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/pair.h"
#include "editor/file_system/editor_paths.h"

static Variant _parse(const String &p_json) {
	Ref<JSON> json;
	json.instantiate();
	return json->parse(p_json) == OK ? json->get_data() : Variant();
}

Dictionary ExtensionCatalog::_result(Error p_error, const String &p_message, const String &p_id) {
	Dictionary d;
	d["error"] = p_error;
	d["message"] = p_message;
	d["id"] = p_id;
	return d;
}

bool ExtensionCatalog::is_allowed_download_url(const String &p_url) {
	if (!p_url.begins_with("https://") || p_url.length() > 2048) {
		return false;
	}
	for (int i = 0; i < p_url.length(); i++) {
		const char32_t c = p_url[i];
		if (c <= 32 || c >= 127) {
			return false;
		}
	}
	// No credentials in the address.
	const String rest = p_url.substr(8);
	const String host = rest.get_slice("/", 0);
	return !host.is_empty() && !host.contains("@");
}

bool ExtensionCatalog::is_valid_install_dir(const String &p_dir) {
	String rest;
	if (p_dir.begins_with("res://addons/")) {
		rest = p_dir.trim_prefix("res://addons/");
	} else if (p_dir.begins_with("res://packages/")) {
		rest = p_dir.trim_prefix("res://packages/");
	} else {
		return false;
	}
	rest = rest.trim_suffix("/");
	// One folder below addons or packages, with a plain name.
	return !rest.contains("/") && PackageManager::is_valid_name(rest);
}

bool ExtensionCatalog::is_valid_sha256(const String &p_hash) {
	if (p_hash.length() != 64) {
		return false;
	}
	for (int i = 0; i < 64; i++) {
		const char32_t c = p_hash[i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

bool ExtensionCatalog::is_valid_entry_file(const String &p_file) {
	return p_file.ends_with(".json") && p_file.length() > 5 && PackageManager::is_valid_name(p_file);
}

PackedStringArray ExtensionCatalog::parse_index(const String &p_json) {
	PackedStringArray files;
	const Variant parsed = _parse(p_json);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return files;
	}
	const Variant entries = Dictionary(parsed).get("entries", Variant());
	if (entries.get_type() != Variant::ARRAY) {
		return files;
	}
	for (const Variant &v : Array(entries)) {
		if (v.get_type() == Variant::STRING && is_valid_entry_file(v)) {
			files.push_back(v);
		}
	}
	return files;
}

static bool _is_valid_host_key(const String &p_key) {
	const PackedStringArray parts = p_key.split(".");
	if (parts.size() != 2) {
		return false;
	}
	for (const String &part : parts) {
		if (part.is_empty()) {
			return false;
		}
		for (int i = 0; i < part.length(); i++) {
			const char32_t c = part[i];
			if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
				return false;
			}
		}
	}
	return true;
}

// A path inside a zip or a file name given by the catalog: plain, no way out of the folder.
static bool _is_safe_relative_path(const String &p_path) {
	if (p_path.is_empty() || p_path.begins_with("/") || p_path.contains("\\") || p_path.contains(":") || p_path.contains("//")) {
		return false;
	}
	for (const String &part : p_path.split("/", false)) {
		if (part == ".." || part == ".") {
			return false;
		}
	}
	return true;
}

Dictionary ExtensionCatalog::_parse_tool_entry(const Dictionary &p_src, Dictionary p_entry, Dictionary p_result) {
	if (!PackageManager::is_valid_name(p_entry["version"])) {
		p_result["message"] = "A tool needs a version that is a plain name, like 0.17.1.";
		return p_result;
	}
	const Variant dl = p_src.get("downloads", Variant());
	if (dl.get_type() != Variant::DICTIONARY || Dictionary(dl).is_empty()) {
		p_result["message"] = "A tool needs downloads for at least one computer type.";
		return p_result;
	}
	Dictionary downloads;
	for (const Variant &key : Dictionary(dl).keys()) {
		const Variant item = Dictionary(dl)[key];
		if (key.get_type() != Variant::STRING || !_is_valid_host_key(key) || item.get_type() != Variant::DICTIONARY) {
			p_result["message"] = "The downloads of a tool are named like linuxbsd.x86_64 and hold an object.";
			return p_result;
		}
		const Dictionary src = item;
		const String url = String(src.get("url", String()));
		if (!is_allowed_download_url(url)) {
			p_result["message"] = "The download of " + String(key) + " must be an https:// address.";
			return p_result;
		}
		const String sha = String(src.get("sha256", String())).to_lower();
		if (!is_valid_sha256(sha)) {
			p_result["message"] = "The download of " + String(key) + " has no valid sha256, so it cannot be installed.";
			return p_result;
		}
		String strip = String(src.get("strip", String()));
		if (!strip.is_empty() && !_is_safe_relative_path(strip)) {
			p_result["message"] = "The strip folder of " + String(key) + " is not valid.";
			return p_result;
		}
		if (!strip.is_empty() && !strip.ends_with("/")) {
			strip += "/";
		}
		Array executables;
		const Variant ex = src.get("executables", Variant());
		if (ex.get_type() == Variant::ARRAY) {
			for (const Variant &name : Array(ex)) {
				if (name.get_type() != Variant::STRING || !_is_safe_relative_path(name)) {
					p_result["message"] = "An executable name of " + String(key) + " is not valid.";
					return p_result;
				}
				executables.push_back(name);
			}
		}
		Dictionary d;
		d["url"] = url;
		d["sha256"] = sha;
		d["strip"] = strip;
		d["executables"] = executables;
		downloads[key] = d;
	}
	p_entry["downloads"] = downloads;
	const Variant consent = p_src.get("requires_user_consent", Variant());
	if (consent.get_type() == Variant::DICTIONARY) {
		Dictionary c;
		c["title"] = String(Dictionary(consent).get("title", String()));
		c["text"] = String(Dictionary(consent).get("text", String()));
		p_entry["requires_user_consent"] = c;
	}
	p_result["error"] = OK;
	p_result["message"] = "";
	p_result["id"] = p_entry["id"];
	p_result["entry"] = p_entry;
	return p_result;
}

static const char *CATEGORIES[] = { "Graphics", "Physics", "World", "Services", "Tools" };

// category, tags, depends, renderers and size_bytes: all optional, anything unusable is dropped (an old entry shows under "Other").
static void _parse_group_fields(const Dictionary &p_src, Dictionary &r_entry) {
	String category = String(p_src.get("category", String())).strip_edges();
	r_entry["category"] = category.length() <= 40 ? category : String();
	PackedStringArray tags, depends, renderers;
	const Variant t = p_src.get("tags", Variant());
	if (t.get_type() == Variant::ARRAY) {
		for (const Variant &v : Array(t)) {
			if (v.get_type() == Variant::STRING && !String(v).is_empty() && String(v).length() <= 30 && tags.size() < 10) {
				tags.push_back(String(v).strip_edges());
			}
		}
	}
	const Variant d = p_src.get("depends", Variant());
	if (d.get_type() == Variant::ARRAY) {
		for (const Variant &v : Array(d)) {
			if (v.get_type() == Variant::STRING && PackageManager::is_valid_name(v) && depends.size() < 20) {
				depends.push_back(v);
			}
		}
	}
	const Variant r = p_src.get("renderers", Variant());
	if (r.get_type() == Variant::ARRAY) {
		for (const Variant &v : Array(r)) {
			if (v.get_type() == Variant::STRING && (v == "forward_plus" || v == "mobile" || v == "gl_compatibility")) {
				renderers.push_back(v);
			}
		}
	}
	r_entry["tags"] = tags;
	r_entry["depends"] = depends;
	r_entry["renderers"] = renderers;
	const Variant size = p_src.get("size_bytes", Variant());
	r_entry["size_bytes"] = (size.get_type() == Variant::INT || size.get_type() == Variant::FLOAT) && double(size) >= 0 ? int64_t(size) : int64_t(-1);
}

PackedStringArray ExtensionCatalog::get_categories() {
	PackedStringArray out;
	for (const char *c : CATEGORIES) {
		out.push_back(c);
	}
	return out;
}

String ExtensionCatalog::get_group(const Dictionary &p_entry) {
	const String cat = p_entry.get("category", String());
	for (const char *c : CATEGORIES) {
		if (cat.nocasecmp_to(c) == 0) {
			return c;
		}
	}
	return "Other";
}

bool ExtensionCatalog::matches_query(const Dictionary &p_entry, const String &p_query) {
	String hay = String(p_entry.get("name", String())) + " " + String(p_entry.get("id", String())) + " " + String(p_entry.get("description", String())) + " " + get_group(p_entry);
	for (const String &t : PackedStringArray(p_entry.get("tags", PackedStringArray()))) {
		hay += " " + t;
	}
	hay = hay.to_lower();
	for (const String &w : p_query.to_lower().split(" ", false)) {
		if (!hay.contains(w)) {
			return false;
		}
	}
	return true;
}

Dictionary ExtensionCatalog::resolve_install(const Dictionary &p_entry, const Array &p_catalog, const PackedStringArray &p_installed_ids) {
	Dictionary by_id;
	for (const Variant &v : p_catalog) {
		by_id[Dictionary(v).get("id", String())] = v;
	}
	Array out;
	PackedStringArray seen, unknown, tools;
	int64_t bytes = 0;
	int unknown_sizes = 0;
	// Depth first: dependencies before the entry that needs them; "seen" also stops cycles.
	struct Walker {
		static void visit(const String &p_id, const Dictionary &p_by_id, const PackedStringArray &p_installed, Array &r_out, PackedStringArray &r_seen, PackedStringArray &r_unknown, PackedStringArray &r_tools, int64_t &r_bytes, int &r_unknown_sizes, int p_depth) {
			if (r_seen.has(p_id) || p_depth > 10) {
				return;
			}
			r_seen.push_back(p_id);
			if (!p_by_id.has(p_id)) {
				if (!p_installed.has(p_id)) {
					r_unknown.push_back(p_id);
				}
				return;
			}
			const Dictionary e = p_by_id[p_id];
			for (const String &d : PackedStringArray(e.get("depends", PackedStringArray()))) {
				visit(d, p_by_id, p_installed, r_out, r_seen, r_unknown, r_tools, r_bytes, r_unknown_sizes, p_depth + 1);
			}
			if (String(e.get("kind", String())) == "bundle") {
				for (const String &m : PackedStringArray(e.get("includes", PackedStringArray()))) {
					visit(m, p_by_id, p_installed, r_out, r_seen, r_unknown, r_tools, r_bytes, r_unknown_sizes, p_depth + 1);
				}
				return;
			}
			if (ExtensionCatalog::is_tool(e)) {
				r_tools.push_back(String(e.get("name", p_id)));
				return;
			}
			if (p_installed.has(p_id)) {
				return;
			}
			r_out.push_back(e);
			const int64_t s = e.get("size_bytes", int64_t(-1));
			if (s < 0) {
				r_unknown_sizes++;
			} else {
				r_bytes += s;
			}
		}
	};
	Dictionary start = p_entry;
	if (!by_id.has(start.get("id", String()))) {
		by_id[start.get("id", String())] = start;
	}
	Walker::visit(start.get("id", String()), by_id, p_installed_ids, out, seen, unknown, tools, bytes, unknown_sizes, 0);
	Dictionary r;
	r["entries"] = out;
	r["unknown"] = unknown;
	r["tools"] = tools;
	r["bytes"] = bytes;
	r["unknown_sizes"] = unknown_sizes;
	return r;
}

Dictionary ExtensionCatalog::parse_entry(const String &p_json) {
	Dictionary result = _result(ERR_INVALID_DATA, "The catalog entry is not valid JSON.");
	const Variant parsed = _parse(p_json);
	if (parsed.get_type() != Variant::DICTIONARY) {
		return result;
	}
	const Dictionary src = parsed;
	Dictionary entry;
	for (const String key : { "id", "name", "kind", "version", "description" }) {
		const Variant v = src.get(key, String());
		entry[key] = v.get_type() == Variant::STRING ? String(v) : String();
	}
	if (!PackageManager::is_valid_name(entry["id"])) {
		result["message"] = "The entry has no valid id.";
		return result;
	}
	if (String(entry["name"]).is_empty()) {
		entry["name"] = entry["id"];
	}
	_parse_group_fields(src, entry);
	if (entry["kind"] == "bundle") {
		PackedStringArray includes;
		const Variant inc = src.get("includes", Variant());
		if (inc.get_type() == Variant::ARRAY) {
			for (const Variant &v : Array(inc)) {
				if (v.get_type() == Variant::STRING && PackageManager::is_valid_name(v) && includes.size() < 50) {
					includes.push_back(v);
				}
			}
		}
		if (includes.is_empty()) {
			result["message"] = "A bundle needs a list of ids in includes.";
			return result;
		}
		entry["includes"] = includes;
		result["error"] = OK;
		result["message"] = "";
		result["id"] = entry["id"];
		result["entry"] = entry;
		return result;
	}
	if (entry["kind"] == "tool") {
		return _parse_tool_entry(src, entry, result);
	}
	const String install_to = String(src.get("install_to", String()));
	if (!is_valid_install_dir(install_to)) {
		result["message"] = "install_to must be one folder below res://addons/ or res://packages/.";
		return result;
	}
	entry["install_to"] = install_to.trim_suffix("/");
	const String url = String(src.get("download_url", String()));
	if (!is_allowed_download_url(url)) {
		result["message"] = "download_url must be an https:// address.";
		return result;
	}
	entry["download_url"] = url;
	// Without a hash nothing is installed: the file could have been replaced on the server.
	const String sha = String(src.get("sha256", String())).to_lower();
	if (!is_valid_sha256(sha)) {
		result["message"] = "The entry has no valid sha256, so it cannot be installed.";
		return result;
	}
	entry["sha256"] = sha;
	entry["license"] = String(src.get("license", String()));
	entry["no_redistribute"] = bool(src.get("no_redistribute", false));
	const Variant size = src.get("size_bytes", Variant());
	entry["size_bytes"] = (size.get_type() == Variant::INT || size.get_type() == Variant::FLOAT) && double(size) >= 0 ? int64_t(size) : int64_t(-1);
	const Variant consent = src.get("requires_user_consent", Variant());
	if (consent.get_type() == Variant::DICTIONARY) {
		Dictionary c;
		c["title"] = String(Dictionary(consent).get("title", String()));
		c["text"] = String(Dictionary(consent).get("text", String()));
		entry["requires_user_consent"] = c;
	}
	result["error"] = OK;
	result["message"] = "";
	result["id"] = entry["id"];
	result["entry"] = entry;
	return result;
}

static bool _is_safe_zip_path(const String &p_path) {
	if (p_path.is_empty() || p_path.begins_with("/") || p_path.contains("\\") || p_path.contains(":") || p_path.contains("//")) {
		return false;
	}
	for (const String &part : p_path.split("/", false)) {
		if (part == ".." || part == ".") {
			return false;
		}
	}
	return true;
}

static bool _is_gzip_file(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	return f.is_valid() && f->get_8() == 0x1f && f->get_8() == 0x8b;
}

namespace {

// Reads a .tar.gz as a stream: gunzip, then a ustar reader (with the GNU long name and the pax path/size records) that
// writes regular files and directories below a stage folder. It accepts nothing it cannot place safely: a name with
// "..", a drive or an absolute path is an error, as is a hard link, a device or an archive that grows past the limit.
// A symbolic link is only accepted if it points to a file in the same folder (like libfoo.so -> libfoo.so.1); it is
// then unpacked as a copy of that file, so the install never contains a link.
class TarGzUnpacker {
	enum State {
		STATE_HEADER,
		STATE_FILE,
		STATE_SKIP,
		STATE_META,
		STATE_PADDING,
	};
	enum MetaKind {
		META_LONG_NAME,
		META_LONG_LINK,
		META_PAX,
		META_IGNORE,
	};

	String stage;
	String strip;
	uint64_t max_total = 0;
	uint64_t total = 0;
	int written = 0;
	String error;

	State state = STATE_HEADER;
	uint8_t header[512];
	int header_fill = 0;
	uint64_t remaining = 0;
	uint64_t padding = 0;
	Ref<FileAccess> out;
	String out_path;
	bool out_executable = false;
	MetaKind meta_kind = META_IGNORE;
	Vector<uint8_t> meta;
	String next_name;
	String next_link;
	bool has_next_size = false;
	uint64_t next_size = 0;
	bool ended = false;
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);

	HashSet<String> files;
	HashSet<String> executable_files;
	Vector<Pair<String, String>> links; // name -> target, both below the stage folder

	bool _fail(const String &p_message) {
		if (error.is_empty()) {
			error = p_message;
		}
		out.unref();
		return false;
	}

	static bool _parse_octal(const uint8_t *p_data, int p_len, uint64_t &r_value) {
		uint64_t v = 0;
		int i = 0;
		while (i < p_len && (p_data[i] == ' ' || p_data[i] == 0)) {
			i++;
		}
		bool any = false;
		for (; i < p_len && p_data[i] >= '0' && p_data[i] <= '7'; i++) {
			if (v > (UINT64_MAX >> 3)) {
				return false;
			}
			v = (v << 3) | (p_data[i] - '0');
			any = true;
		}
		for (; i < p_len; i++) {
			if (p_data[i] != ' ' && p_data[i] != 0) {
				return false;
			}
		}
		r_value = v;
		return any || v == 0;
	}

	static String _c_string(const uint8_t *p_data, int p_len) {
		int n = 0;
		while (n < p_len && p_data[n] != 0) {
			n++;
		}
		return String::utf8((const char *)p_data, n);
	}

	// "./a/b/" -> "a/b"; returns false for anything that is not a safe relative name.
	static bool _clean_name(String p_name, String &r_name) {
		while (p_name.begins_with("./")) {
			p_name = p_name.substr(2);
		}
		while (p_name.ends_with("/")) {
			p_name = p_name.left(-1);
		}
		if (!_is_safe_zip_path(p_name)) {
			return false;
		}
		r_name = p_name;
		return true;
	}

	bool _parse_pax() {
		// Records are "<length> <key>=<value>\n", the length counts the whole record.
		const uint8_t *d = meta.ptr();
		const int size = meta.size();
		int pos = 0;
		while (pos < size) {
			int len = 0;
			int i = pos;
			while (i < size && d[i] >= '0' && d[i] <= '9' && len < 100000000) {
				len = len * 10 + (d[i] - '0');
				i++;
			}
			if (i >= size || d[i] != ' ' || len <= (i - pos) + 1 || pos + len > size || d[pos + len - 1] != '\n') {
				return _fail("The archive has a damaged extended header.");
			}
			const String record = String::utf8((const char *)d + i + 1, pos + len - 1 - (i + 1));
			const int eq = record.find_char('=');
			if (eq > 0) {
				const String key = record.left(eq);
				const String value = record.substr(eq + 1);
				if (key == "path") {
					next_name = value;
				} else if (key == "linkpath") {
					next_link = value;
				} else if (key == "size") {
					if (!value.is_valid_int() || value.to_int() < 0) {
						return _fail("The archive has an invalid size.");
					}
					has_next_size = true;
					next_size = value.to_int();
				}
			}
			pos += len;
		}
		return true;
	}

	bool _start_meta(MetaKind p_kind, uint64_t p_size) {
		if (p_size > 1024 * 1024) {
			return _fail("The archive has an oversized header record.");
		}
		meta_kind = p_kind;
		meta.clear();
		remaining = p_size;
		padding = (512 - (p_size % 512)) % 512;
		if (remaining == 0) {
			state = STATE_HEADER;
			return _finish_meta();
		}
		state = STATE_META;
		return true;
	}

	bool _finish_meta() {
		switch (meta_kind) {
			case META_LONG_NAME:
				next_name = _c_string(meta.ptr(), meta.size());
				break;
			case META_LONG_LINK:
				next_link = _c_string(meta.ptr(), meta.size());
				break;
			case META_PAX:
				if (!_parse_pax()) {
					return false;
				}
				break;
			default:
				break;
		}
		meta.clear();
		return true;
	}

	bool _process_header() {
		bool all_zero = true;
		for (int i = 0; i < 512; i++) {
			if (header[i] != 0) {
				all_zero = false;
				break;
			}
		}
		if (all_zero) {
			ended = true;
			return true;
		}
		uint64_t stored_sum = 0;
		if (!_parse_octal(header + 148, 8, stored_sum)) {
			return _fail("The archive has a damaged header.");
		}
		uint64_t sum = 0;
		for (int i = 0; i < 512; i++) {
			sum += (i >= 148 && i < 156) ? ' ' : header[i];
		}
		if (sum != stored_sum) {
			return _fail("The archive has a header with a wrong checksum.");
		}

		uint64_t size = 0;
		if (header[124] & 0x80) {
			// GNU base-256 number.
			if (header[124] != 0x80) {
				return _fail("The archive has an invalid size.");
			}
			for (int i = 125; i < 136; i++) {
				if (size > (UINT64_MAX >> 8)) {
					return _fail("The archive has an invalid size.");
				}
				size = (size << 8) | header[i];
			}
		} else if (!_parse_octal(header + 124, 12, size)) {
			return _fail("The archive has an invalid size.");
		}
		if (has_next_size) {
			size = next_size;
			has_next_size = false;
		}
		uint64_t mode = 0;
		_parse_octal(header + 100, 8, mode);
		const char type = header[156] == 0 ? '0' : (char)header[156];

		switch (type) {
			case 'L':
				return _start_meta(META_LONG_NAME, size);
			case 'K':
				return _start_meta(META_LONG_LINK, size);
			case 'x':
				return _start_meta(META_PAX, size);
			case 'g':
				return _start_meta(META_IGNORE, size);
			default:
				break;
		}

		String name = next_name;
		const String link = next_link.is_empty() ? _c_string(header + 157, 100) : next_link;
		next_name = String();
		next_link = String();
		if (name.is_empty()) {
			name = _c_string(header, 100);
			if (header[257] == 'u' && header[258] == 's' && header[259] == 't' && header[260] == 'a' && header[261] == 'r' && header[262] == 0) {
				const String prefix = _c_string(header + 345, 155);
				if (!prefix.is_empty()) {
					name = prefix + "/" + name;
				}
			}
		}
		String clean;
		if (!_clean_name(name, clean)) {
			return _fail("The archive contains an unsafe path: " + name);
		}

		const bool is_dir = type == '5';
		const bool is_link = type == '2';
		const bool is_file = type == '0' || type == '7';
		if (!is_dir && !is_link && !is_file) {
			return _fail(vformat("The archive contains an entry that is not a file or folder (%s): %s", String::chr(type), clean));
		}
		if (is_dir || is_link) {
			size = 0;
		}

		String relative = clean;
		bool take = true;
		if (!strip.is_empty()) {
			// The strip prefix ends with "/"; the folder entry itself ("name") is left out as well.
			if (relative.begins_with(strip)) {
				relative = relative.substr(strip.length());
			} else {
				take = false;
			}
		}
		if (relative.is_empty()) {
			take = false;
		}

		total += size;
		if (total > max_total) {
			return _fail("The archive is too large.");
		}

		if (is_dir) {
			if (take) {
				da->make_dir_recursive(stage.path_join(relative));
			}
			state = STATE_HEADER;
			return true;
		}
		if (is_link) {
			String target;
			if (!_clean_name(link, target) || target.contains("/")) {
				return _fail(vformat("The archive contains a link that points outside its own folder: %s -> %s", clean, link));
			}
			if (take) {
				links.push_back(Pair<String, String>(relative, relative.get_base_dir().is_empty() ? target : relative.get_base_dir().path_join(target)));
			}
			state = STATE_HEADER;
			return true;
		}

		padding = (512 - (size % 512)) % 512;
		remaining = size;
		if (!take) {
			state = size > 0 ? STATE_SKIP : STATE_HEADER;
			return true;
		}
		const String target_path = stage.path_join(relative);
		da->make_dir_recursive(target_path.get_base_dir());
		out = FileAccess::open(target_path, FileAccess::WRITE);
		if (out.is_null()) {
			return _fail("Could not write " + relative);
		}
		out_path = target_path;
		out_executable = (mode & 0100) != 0;
		files.insert(relative);
		if (out_executable) {
			executable_files.insert(relative);
		}
		written++;
		if (size == 0) {
			_close_file();
			state = STATE_HEADER;
		} else {
			state = STATE_FILE;
		}
		return true;
	}

	static void _set_executable(const String &p_path) {
		FileAccess::set_unix_permissions(p_path, FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER | FileAccess::UNIX_EXECUTE_OWNER | FileAccess::UNIX_READ_GROUP | FileAccess::UNIX_EXECUTE_GROUP | FileAccess::UNIX_READ_OTHER | FileAccess::UNIX_EXECUTE_OTHER);
	}

	void _close_file() {
		out.unref();
		if (out_executable) {
			_set_executable(out_path);
		}
	}

	bool _feed(const uint8_t *p_data, size_t p_len) {
		while (p_len > 0 && !ended) {
			switch (state) {
				case STATE_HEADER: {
					const size_t take = MIN((size_t)(512 - header_fill), p_len);
					memcpy(header + header_fill, p_data, take);
					header_fill += take;
					p_data += take;
					p_len -= take;
					if (header_fill == 512) {
						header_fill = 0;
						if (!_process_header()) {
							return false;
						}
					}
				} break;
				case STATE_FILE:
				case STATE_SKIP:
				case STATE_META: {
					const size_t take = (size_t)MIN((uint64_t)p_len, remaining);
					if (state == STATE_FILE) {
						out->store_buffer(p_data, take);
					} else if (state == STATE_META) {
						const int old = meta.size();
						meta.resize(old + take);
						memcpy(meta.ptrw() + old, p_data, take);
					}
					p_data += take;
					p_len -= take;
					remaining -= take;
					if (remaining == 0) {
						if (state == STATE_FILE) {
							_close_file();
						} else if (state == STATE_META && !_finish_meta()) {
							return false;
						}
						state = padding > 0 ? STATE_PADDING : STATE_HEADER;
					}
				} break;
				case STATE_PADDING: {
					const size_t take = (size_t)MIN((uint64_t)p_len, padding);
					p_data += take;
					p_len -= take;
					padding -= take;
					if (padding == 0) {
						state = STATE_HEADER;
					}
				} break;
			}
		}
		return true;
	}

	// Replaces every link by a copy of the file it points to (links may point to links; a few hops are followed).
	bool _resolve_links() {
		HashMap<String, String> link_map;
		for (const Pair<String, String> &l : links) {
			link_map[l.first] = l.second;
		}
		for (const Pair<String, String> &l : links) {
			String target = l.second;
			int hops = 0;
			while (!files.has(target) && link_map.has(target) && hops < 8) {
				target = link_map[target];
				hops++;
			}
			if (!files.has(target)) {
				continue; // Points at something that was not unpacked (for example outside the strip folder).
			}
			const String to = stage.path_join(l.first);
			da->make_dir_recursive(to.get_base_dir());
			if (da->copy(stage.path_join(target), to) != OK) {
				return _fail("Could not unpack " + l.first);
			}
			files.insert(l.first);
			if (executable_files.has(target)) {
				executable_files.insert(l.first);
				_set_executable(to);
			}
			written++;
		}
		return true;
	}

public:
	TarGzUnpacker(const String &p_stage, const String &p_strip, uint64_t p_max_total) {
		stage = p_stage;
		strip = p_strip;
		max_total = p_max_total;
	}

	bool unpack(const String &p_path, int &r_written, String &r_error) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
		if (f.is_null()) {
			r_error = "The downloaded file is missing.";
			return false;
		}
		z_stream strm = {};
		if (inflateInit2(&strm, 16 + MAX_WBITS) != Z_OK) {
			r_error = "Could not start unpacking.";
			return false;
		}
		Vector<uint8_t> in;
		in.resize(256 * 1024);
		Vector<uint8_t> outbuf;
		outbuf.resize(256 * 1024);
		uint64_t produced = 0;
		bool ok = true;
		bool output_full = false;
		int ret = Z_OK;
		while (ok && ret != Z_STREAM_END && !ended) {
			if (strm.avail_in == 0 && !output_full) {
				const uint64_t n = f->get_buffer(in.ptrw(), in.size());
				if (n == 0) {
					ok = _fail("The archive ends too early.");
					break;
				}
				strm.next_in = in.ptrw();
				strm.avail_in = (uInt)n;
			}
			strm.next_out = outbuf.ptrw();
			strm.avail_out = outbuf.size();
			ret = inflate(&strm, Z_NO_FLUSH);
			if (ret != Z_OK && ret != Z_STREAM_END && ret != Z_BUF_ERROR) {
				ok = _fail("The archive is damaged (gzip).");
				break;
			}
			const size_t have = outbuf.size() - strm.avail_out;
			output_full = strm.avail_out == 0;
			produced += have;
			// The unpacked data may be a little larger than the sum of the files (headers, padding).
			if (produced > max_total + max_total / 8 + 1024 * 1024) {
				ok = _fail("The archive is too large.");
				break;
			}
			if (have > 0 && !_feed(outbuf.ptr(), have)) {
				ok = false;
			}
		}
		inflateEnd(&strm);
		out.unref();
		if (ok && !ended && (state != STATE_HEADER || header_fill != 0)) {
			ok = _fail("The archive ends too early.");
		}
		if (ok) {
			ok = _resolve_links();
		}
		r_written = written;
		r_error = error;
		return ok;
	}
};

} // namespace

static bool _unpack_tar_gz(const String &p_path, const String &p_stage, const String &p_strip, uint64_t p_max_total, int &r_written, String &r_error) {
	TarGzUnpacker unpacker(p_stage, p_strip, p_max_total);
	return unpacker.unpack(p_path, r_written, r_error);
}

// The name of the current ZIP entry. The buffer has one byte more than minizip may write and starts zeroed, so the
// name is always terminated; a name that does not fit (or an entry that cannot be read) is reported as false.
static bool _read_zip_entry(unzFile p_pkg, unz_file_info64 &r_info, String &r_name) {
	const uLong max_name = 16384;
	char fname[max_name + 1] = {};
	if (unzGetCurrentFileInfo64(p_pkg, &r_info, fname, max_name, nullptr, 0, nullptr, 0) != UNZ_OK || r_info.size_filename > max_name) {
		return false;
	}
	r_name = String::utf8(fname);
	return true;
}

Dictionary ExtensionCatalog::install_archive(const Dictionary &p_entry, const String &p_zip_path, bool p_consent) {
	const String id = p_entry.get("id", String());
	const String install_to = p_entry.get("install_to", String());
	const String sha = String(p_entry.get("sha256", String())).to_lower();
	if (!PackageManager::is_valid_name(id) || !is_valid_install_dir(install_to) || !is_valid_sha256(sha)) {
		return _result(ERR_INVALID_PARAMETER, "The catalog entry is not valid.", id);
	}
	if (p_entry.has("requires_user_consent") && !p_consent) {
		return _result(ERR_UNAUTHORIZED, "The developer has not agreed yet.", id);
	}
	if (!FileAccess::exists(p_zip_path)) {
		return _result(ERR_FILE_NOT_FOUND, "The downloaded file is missing.", id);
	}
	if (FileAccess::get_sha256(p_zip_path).to_lower() != sha) {
		return _result(ERR_FILE_CORRUPT, "The SHA-256 of the download does not match the catalog. Nothing was installed.", id);
	}

	Ref<FileAccess> io_fa;
	zlib_filefunc64_def io = zipio_create_io(&io_fa);
	unzFile pkg = unzOpen2_64(p_zip_path.utf8().get_data(), &io);
	if (!pkg) {
		return _result(ERR_FILE_UNRECOGNIZED, "The download is not a ZIP file.", id);
	}

	// First pass: collect and check the names.
	struct Item {
		String name;
		bool is_dir = false;
	};
	Vector<Item> items;
	uint64_t total = 0;
	const uint64_t max_total = 2ULL * 1024 * 1024 * 1024;
	int ret = unzGoToFirstFile(pkg);
	while (ret == UNZ_OK) {
		unz_file_info64 info;
		Item item;
		if (!_read_zip_entry(pkg, info, item.name)) {
			unzClose(pkg);
			return _result(ERR_FILE_CORRUPT, "The archive has an entry that cannot be read.", id);
		}
		item.is_dir = item.name.ends_with("/");
		if (!_is_safe_zip_path(item.name)) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive contains an unsafe path: " + item.name, id);
		}
		// Links are not unpacked, they could point out of the folder.
		if ((info.version >> 8) == 3 && ((info.external_fa >> 16) & 0170000) == 0120000) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive contains a symbolic link: " + item.name, id);
		}
		total += info.uncompressed_size;
		if (total > max_total) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive is too large.", id);
		}
		items.push_back(item);
		ret = unzGoToNextFile(pkg);
	}

	// A single common top-level folder is removed, like GitHub release archives have.
	String root;
	bool strip = !items.is_empty();
	for (const Item &item : items) {
		const String first = item.name.get_slice("/", 0);
		const bool has_more = item.name.find("/") != -1 && !(item.is_dir && item.name == first + "/");
		if (!has_more && !item.is_dir) {
			strip = false;
			break;
		}
		if (root.is_empty()) {
			root = first;
		} else if (root != first) {
			strip = false;
			break;
		}
	}

	// Archives laid out like a project (addons/<folder>/...) are common: the files of the folder that
	// install_to names are unpacked into install_to. Anything else in such an archive is refused, so the
	// catalog entry decides where files can go.
	String skip_prefix = strip ? root + "/" : String();
	if (strip && root == "addons") {
		if (!install_to.begins_with("res://addons/")) {
			unzClose(pkg);
			return _result(ERR_INVALID_DATA, "The archive is laid out as addons/<folder>, but install_to is not below res://addons/.", id);
		}
		const String inner = "addons/" + install_to.trim_suffix("/").get_file() + "/";
		for (const Item &item : items) {
			if (item.name != "addons/" && !item.name.begins_with(inner)) {
				unzClose(pkg);
				return _result(ERR_INVALID_DATA, "The archive contains files outside " + inner + ": " + item.name, id);
			}
		}
		skip_prefix = inner;
	}

	const String stage = OS::get_singleton()->get_cache_path().path_join("godot_noa_ext_" + itos(Time::get_singleton()->get_ticks_usec()));
	DirAccess::make_dir_recursive_absolute(stage);
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	int written = 0;
	ret = unzGoToFirstFile(pkg);
	while (ret == UNZ_OK) {
		unz_file_info64 info;
		String name;
		if (!_read_zip_entry(pkg, info, name)) {
			unzClose(pkg);
			da->change_dir(stage);
			da->erase_contents_recursive();
			return _result(ERR_FILE_CORRUPT, "The archive has an entry that cannot be read.", id);
		}
		if (!skip_prefix.is_empty()) {
			name = name.begins_with(skip_prefix) ? name.substr(skip_prefix.length()) : String();
		}
		if (!name.is_empty()) {
			const String target = stage.path_join(name);
			if (name.ends_with("/")) {
				da->make_dir_recursive(target);
			} else {
				Vector<uint8_t> data;
				data.resize(info.uncompressed_size);
				bool ok = unzOpenCurrentFile(pkg) == UNZ_OK;
				if (ok) {
					const int n = unzReadCurrentFile(pkg, data.ptrw(), data.size());
					ok = n == data.size();
					unzCloseCurrentFile(pkg);
				}
				if (!ok) {
					unzClose(pkg);
					da->change_dir(stage);
					da->erase_contents_recursive();
					return _result(ERR_FILE_CORRUPT, "Could not unpack " + name, id);
				}
				da->make_dir_recursive(target.get_base_dir());
				Ref<FileAccess> f = FileAccess::open(target, FileAccess::WRITE);
				if (f.is_null()) {
					unzClose(pkg);
					return _result(ERR_CANT_CREATE, "Could not write " + name, id);
				}
				f->store_buffer(data.ptr(), data.size());
				written++;
			}
		}
		ret = unzGoToNextFile(pkg);
	}
	unzClose(pkg);
	if (written == 0) {
		return _result(ERR_INVALID_DATA, "The archive has no files.", id);
	}

	const String target_abs = ProjectSettings::get_singleton()->globalize_path(install_to);
	const bool existed = DirAccess::dir_exists_absolute(target_abs);
	const bool had_ignore = existed && FileAccess::exists(install_to.path_join(".gitignore"));
	Dictionary manifest = PackageManager::_read_manifest();
	Dictionary exts = manifest.get("extensions", Dictionary());
	const Dictionary old_rec = exts.get(id, Dictionary());
	String backup_note;
	if (existed) {
		// An existing folder (an update, or a folder the package manager never installed) is replaced as a whole:
		// the new files are copied next to it first and checked, and only then are the two folders swapped. The old
		// folder is deleted only if it still is what the package manager installed; otherwise it is kept in
		// .godot/package_backups/.
		const String work_dir = ProjectSettings::get_singleton()->globalize_path(ProjectSettings::get_singleton()->get_project_data_path()).path_join("package_tmp");
		const String ticks = itos(Time::get_singleton()->get_ticks_usec());
		const String fresh_dir = work_dir.path_join(id + "-" + ticks + "-new");
		const String old_dir = work_dir.path_join(id + "-" + ticks + "-old");
		DirAccess::make_dir_recursive_absolute(fresh_dir);
		Error swap_err = da->copy_dir(stage, fresh_dir);
		if (swap_err == OK && PackageManager::tree_hash(stage) != PackageManager::tree_hash(fresh_dir)) {
			swap_err = ERR_FILE_CORRUPT;
		}
		if (swap_err == OK) {
			swap_err = da->rename(target_abs, old_dir);
			if (swap_err == OK) {
				swap_err = da->rename(fresh_dir, target_abs);
				if (swap_err != OK) {
					da->rename(old_dir, target_abs);
				}
			}
		}
		Ref<DirAccess> stage_da = DirAccess::open(stage);
		if (stage_da.is_valid()) {
			stage_da->erase_contents_recursive();
		}
		if (swap_err != OK) {
			Ref<DirAccess> fresh_da = DirAccess::open(fresh_dir);
			if (fresh_da.is_valid()) {
				fresh_da->erase_contents_recursive();
				DirAccess::remove_absolute(fresh_dir);
			}
			return _result(swap_err, "Could not replace " + install_to + ". The existing folder was left as it was.", id);
		}
		const String recorded_hash = old_rec.get("tree_hash", String());
		const bool untouched = !recorded_hash.is_empty() && !bool(old_rec.get("adopted", false)) && String(old_rec.get("install_to", String())).trim_suffix("/") == install_to.trim_suffix("/") && PackageManager::tree_hash(old_dir) == recorded_hash;
		if (!untouched) {
			String version = String(old_rec.get("version", String())).strip_edges();
			if (version.is_empty()) {
				version = "unmanaged";
			}
			for (int i = 0; i < version.length(); i++) {
				const char32_t c = version[i];
				if (!(is_ascii_alphanumeric_char(c) || c == '.' || c == '-' || c == '_')) {
					version[i] = '_';
				}
			}
			const String backups = ProjectSettings::get_singleton()->globalize_path(ProjectSettings::get_singleton()->get_project_data_path()).path_join("package_backups");
			String backup_name = id + "-" + version;
			if (DirAccess::dir_exists_absolute(backups.path_join(backup_name))) {
				backup_name += "-" + ticks;
			}
			DirAccess::make_dir_recursive_absolute(backups);
			if (da->rename(old_dir, backups.path_join(backup_name)) == OK) {
				backup_note = " The previous folder had local changes (or was not installed by the package manager); it was moved to .godot/package_backups/" + backup_name + ".";
			} else {
				backup_note = " The previous folder had local changes (or was not installed by the package manager); it could not be moved to .godot/package_backups/ and was left in " + old_dir + ".";
			}
		} else {
			Ref<DirAccess> old_da = DirAccess::open(old_dir);
			if (old_da.is_valid()) {
				old_da->erase_contents_recursive();
				DirAccess::remove_absolute(old_dir);
			}
		}
	} else {
		DirAccess::make_dir_recursive_absolute(target_abs);
		const Error err = da->copy_dir(stage, target_abs);
		Ref<DirAccess> stage_da = DirAccess::open(stage);
		if (stage_da.is_valid()) {
			stage_da->erase_contents_recursive();
		}
		if (err != OK) {
			// The folder did not exist before: do not leave a half-copied one behind.
			Ref<DirAccess> partial_da = DirAccess::open(target_abs);
			if (partial_da.is_valid()) {
				partial_da->erase_contents_recursive();
				DirAccess::remove_absolute(target_abs);
			}
			return _result(err, "Could not copy the files into " + install_to, id);
		}
	}

	Dictionary rec;
	rec["name"] = p_entry.get("name", id);
	rec["version"] = p_entry.get("version", String());
	rec["install_to"] = install_to;
	rec["sha256"] = sha;
	rec["consent_given"] = p_entry.has("requires_user_consent");
	// Enough to install it again on another computer without the catalog.
	store_put(p_zip_path, sha);
	// Git skips the unchanged package. A folder that existed keeps its state; a package that must not be passed on
	// (its license) is ignored in any case.
	const bool no_redistribute = bool(p_entry.get("no_redistribute", false));
	if (!existed || had_ignore || no_redistribute) {
		PackageManager::protect_from_git(install_to, no_redistribute || had_ignore);
	}
	rec["no_redistribute"] = no_redistribute;
	if (bool(Dictionary(exts.get(id, Dictionary())).get("adopted", false))) {
		rec["adopted"] = true;
	}
	rec["tree_hash"] = PackageManager::tree_hash(install_to);
	rec["download_url"] = p_entry.get("download_url", String());
	rec["size_bytes"] = p_entry.get("size_bytes", int64_t(-1));
	rec["license"] = p_entry.get("license", String());
	exts[id] = rec;
	manifest["extensions"] = exts;
	PackageManager::_write_manifest(manifest);
	return _result(OK, (old_rec.is_empty() ? "Installed " : "Updated ") + String(p_entry.get("name", id)) + ". Enable it in Project Settings > Plugins if it is a plugin." + backup_note, id);
}

Dictionary ExtensionCatalog::remove_extension(const String &p_id) {
	if (!PackageManager::is_valid_name(p_id)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid extension id.", p_id);
	}
	Dictionary manifest = PackageManager::_read_manifest();
	Dictionary exts = manifest.get("extensions", Dictionary());
	if (!exts.has(p_id)) {
		return _result(ERR_DOES_NOT_EXIST, "This extension is not listed in packages.json.", p_id);
	}
	const String dir = String(Dictionary(exts[p_id]).get("install_to", String()));
	// The path comes from a file in the project: check it again before deleting anything.
	if (!is_valid_install_dir(dir)) {
		return _result(ERR_INVALID_DATA, "The install folder in packages.json is not valid.", p_id);
	}
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_valid()) {
		da->erase_contents_recursive();
		DirAccess::remove_absolute(ProjectSettings::get_singleton()->globalize_path(dir));
	}
	exts.erase(p_id);
	manifest["extensions"] = exts;
	PackageManager::_write_manifest(manifest);
	return _result(OK, "Removed " + p_id + ".", p_id);
}

Dictionary ExtensionCatalog::entry_from_record(const String &p_id, const Dictionary &p_record) {
	const String install_to = String(p_record.get("install_to", String())).trim_suffix("/");
	const String url = p_record.get("download_url", String());
	const String sha = String(p_record.get("sha256", String())).to_lower();
	if (!PackageManager::is_valid_name(p_id) || !is_valid_install_dir(install_to) || !is_allowed_download_url(url) || !is_valid_sha256(sha)) {
		return Dictionary();
	}
	Dictionary e;
	e["id"] = p_id;
	e["name"] = String(p_record.get("name", p_id));
	e["version"] = String(p_record.get("version", String()));
	e["install_to"] = install_to;
	e["download_url"] = url;
	e["sha256"] = sha;
	e["license"] = String(p_record.get("license", String()));
	e["no_redistribute"] = bool(p_record.get("no_redistribute", false));
	const Variant size = p_record.get("size_bytes", Variant());
	e["size_bytes"] = (size.get_type() == Variant::INT || size.get_type() == Variant::FLOAT) && double(size) >= 0 ? int64_t(size) : int64_t(-1);
	if (bool(p_record.get("consent_given", false))) {
		// The one question of the restore replaces the single consent dialogs.
		Dictionary c;
		c["title"] = e["name"];
		c["text"] = String();
		e["requires_user_consent"] = c;
	}
	return e;
}

Array ExtensionCatalog::list_extensions() {
	Array out;
	Dictionary exts = PackageManager::_read_manifest().get("extensions", Dictionary());
	for (const Variant &k : exts.keys()) {
		Dictionary rec = exts[k];
		Dictionary e;
		e["id"] = k;
		e["name"] = rec.get("name", k);
		e["version"] = rec.get("version", String());
		e["install_to"] = rec.get("install_to", String());
		out.push_back(e);
	}
	return out;
}

bool ExtensionCatalog::is_tool(const Dictionary &p_entry) {
	return String(p_entry.get("kind", String())) == "tool";
}

String ExtensionCatalog::get_host_key() {
	String os = "other";
	if (OS::get_singleton()->has_feature("windows")) {
		os = "windows";
	} else if (OS::get_singleton()->has_feature("macos")) {
		os = "macos";
	} else if (OS::get_singleton()->has_feature("linuxbsd")) {
		os = "linuxbsd";
	}
	return os + "." + Engine::get_singleton()->get_architecture_name();
}

static String store_dir_override;

String ExtensionCatalog::get_store_dir() {
	if (!store_dir_override.is_empty()) {
		return store_dir_override;
	}
	if (EditorPaths::get_singleton()) {
		return EditorPaths::get_singleton()->get_data_dir().path_join("package_store");
	}
	return OS::get_singleton()->get_data_path().path_join("package_store");
}

void ExtensionCatalog::set_store_dir(const String &p_dir) {
	store_dir_override = p_dir;
}

bool ExtensionCatalog::store_put(const String &p_zip_path, const String &p_sha256) {
	const String sha = p_sha256.to_lower();
	if (!is_valid_sha256(sha) || FileAccess::get_sha256(p_zip_path).to_lower() != sha) {
		return false;
	}
	const String target = get_store_dir().path_join(sha + ".zip");
	if (FileAccess::exists(target)) {
		return true;
	}
	DirAccess::make_dir_recursive_absolute(get_store_dir());
	// Copy to a temporary name first: a half-written file must never be taken for an archive.
	const String tmp = target + ".part";
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	if (da->copy(p_zip_path, tmp) != OK) {
		return false;
	}
	if (da->rename(tmp, target) != OK) {
		DirAccess::remove_absolute(tmp);
		return false;
	}
	return true;
}

String ExtensionCatalog::store_find(const String &p_sha256) {
	const String sha = p_sha256.to_lower();
	if (!is_valid_sha256(sha)) {
		return String();
	}
	const String path = get_store_dir().path_join(sha + ".zip");
	if (!FileAccess::exists(path)) {
		return String();
	}
	if (FileAccess::get_sha256(path).to_lower() != sha) {
		DirAccess::remove_absolute(path);
		return String();
	}
	return path;
}

String ExtensionCatalog::get_tools_dir() {
	if (EditorPaths::get_singleton()) {
		return EditorPaths::get_singleton()->get_data_dir().path_join("tools");
	}
	return OS::get_singleton()->get_data_path().path_join("tools");
}

Dictionary ExtensionCatalog::get_tool_download(const Dictionary &p_entry, const String &p_host_key) {
	const Variant dl = p_entry.get("downloads", Variant());
	if (dl.get_type() != Variant::DICTIONARY || !Dictionary(dl).has(p_host_key)) {
		return Dictionary();
	}
	return Dictionary(dl)[p_host_key];
}

Dictionary ExtensionCatalog::install_tool_archive(const Dictionary &p_entry, const String &p_zip_path, bool p_consent, const String &p_host_key, const String &p_tools_dir) {
	const String id = p_entry.get("id", String());
	const String version = p_entry.get("version", String());
	if (!is_tool(p_entry) || !PackageManager::is_valid_name(id) || !PackageManager::is_valid_name(version)) {
		return _result(ERR_INVALID_PARAMETER, "The catalog entry is not a valid tool.", id);
	}
	const Dictionary download = get_tool_download(p_entry, p_host_key);
	if (download.is_empty()) {
		return _result(ERR_UNAVAILABLE, vformat("%s has no download for this computer (%s).", String(p_entry.get("name", id)), p_host_key), id);
	}
	const String sha = String(download.get("sha256", String())).to_lower();
	if (!is_valid_sha256(sha)) {
		return _result(ERR_INVALID_PARAMETER, "The catalog entry is not valid.", id);
	}
	if (p_entry.has("requires_user_consent") && !p_consent) {
		return _result(ERR_UNAUTHORIZED, "The developer has not agreed yet.", id);
	}
	if (!FileAccess::exists(p_zip_path)) {
		return _result(ERR_FILE_NOT_FOUND, "The downloaded file is missing.", id);
	}
	if (FileAccess::get_sha256(p_zip_path).to_lower() != sha) {
		return _result(ERR_FILE_CORRUPT, "The SHA-256 of the download does not match the catalog. Nothing was installed.", id);
	}

	const String strip = download.get("strip", String());
	const uint64_t max_total = 4ULL * 1024 * 1024 * 1024;
	const String tools_dir = p_tools_dir;
	const String stage = tools_dir.path_join(".stage_" + itos(Time::get_singleton()->get_ticks_usec()));
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	int written = 0;

	if (_is_gzip_file(p_zip_path)) {
		// A .tar.gz, the format the OIDN project publishes for Linux and macOS.
		DirAccess::make_dir_recursive_absolute(stage);
		String error;
		if (!_unpack_tar_gz(p_zip_path, stage, strip, max_total, written, error)) {
			da->change_dir(stage);
			da->erase_contents_recursive();
			DirAccess::remove_absolute(stage);
			return _result(ERR_FILE_CORRUPT, error, id);
		}
	} else {
		Ref<FileAccess> io_fa;
		zlib_filefunc64_def io = zipio_create_io(&io_fa);
		unzFile pkg = unzOpen2_64(p_zip_path.utf8().get_data(), &io);
		if (!pkg) {
			return _result(ERR_FILE_UNRECOGNIZED, "The download is not a ZIP file.", id);
		}

		// First pass: check all names before anything is written.
		uint64_t total = 0;
		int ret = unzGoToFirstFile(pkg);
		while (ret == UNZ_OK) {
			unz_file_info64 info;
			String name;
			if (!_read_zip_entry(pkg, info, name)) {
				unzClose(pkg);
				return _result(ERR_FILE_CORRUPT, "The archive has an entry that cannot be read.", id);
			}
			if (!_is_safe_zip_path(name)) {
				unzClose(pkg);
				return _result(ERR_INVALID_DATA, "The archive contains an unsafe path: " + name, id);
			}
			if ((info.version >> 8) == 3 && ((info.external_fa >> 16) & 0170000) == 0120000) {
				unzClose(pkg);
				return _result(ERR_INVALID_DATA, "The archive contains a symbolic link: " + name, id);
			}
			total += info.uncompressed_size;
			if (total > max_total) {
				unzClose(pkg);
				return _result(ERR_INVALID_DATA, "The archive is too large.", id);
			}
			ret = unzGoToNextFile(pkg);
		}

		DirAccess::make_dir_recursive_absolute(stage);
		ret = unzGoToFirstFile(pkg);
		while (ret == UNZ_OK) {
			unz_file_info64 info;
			String name;
			if (!_read_zip_entry(pkg, info, name)) {
				unzClose(pkg);
				da->change_dir(stage);
				da->erase_contents_recursive();
				DirAccess::remove_absolute(stage);
				return _result(ERR_FILE_CORRUPT, "The archive has an entry that cannot be read.", id);
			}
			if (!strip.is_empty()) {
				name = name.begins_with(strip) ? name.substr(strip.length()) : String();
			}
			if (!name.is_empty()) {
				const String target = stage.path_join(name);
				if (name.ends_with("/")) {
					da->make_dir_recursive(target);
				} else {
					da->make_dir_recursive(target.get_base_dir());
					Ref<FileAccess> f = FileAccess::open(target, FileAccess::WRITE);
					bool ok = f.is_valid() && unzOpenCurrentFile(pkg) == UNZ_OK;
					if (ok) {
						// Large files are copied in pieces.
						Vector<uint8_t> buffer;
						buffer.resize(1024 * 1024);
						while (true) {
							const int n = unzReadCurrentFile(pkg, buffer.ptrw(), buffer.size());
							if (n < 0) {
								ok = false;
								break;
							}
							if (n == 0) {
								break;
							}
							f->store_buffer(buffer.ptr(), n);
						}
						unzCloseCurrentFile(pkg);
					}
					if (!ok) {
						unzClose(pkg);
						da->change_dir(stage);
						da->erase_contents_recursive();
						DirAccess::remove_absolute(stage);
						return _result(ERR_FILE_CORRUPT, "Could not unpack " + name, id);
					}
					written++;
				}
			}
			ret = unzGoToNextFile(pkg);
		}
		unzClose(pkg);
	}

	bool missing_executable = false;
	for (const Variant &exe : Array(download.get("executables", Array()))) {
		const String path = stage.path_join(String(exe));
		if (!FileAccess::exists(path)) {
			missing_executable = true;
			continue;
		}
		FileAccess::set_unix_permissions(path, FileAccess::UNIX_READ_OWNER | FileAccess::UNIX_WRITE_OWNER | FileAccess::UNIX_EXECUTE_OWNER | FileAccess::UNIX_READ_GROUP | FileAccess::UNIX_EXECUTE_GROUP | FileAccess::UNIX_READ_OTHER | FileAccess::UNIX_EXECUTE_OTHER);
	}
	if (written == 0 || missing_executable) {
		da->change_dir(stage);
		da->erase_contents_recursive();
		DirAccess::remove_absolute(stage);
		return _result(ERR_INVALID_DATA, written == 0 ? "The archive has no files." : "The archive does not contain the program the catalog names.", id);
	}

	Dictionary marker;
	marker["id"] = id;
	marker["version"] = version;
	marker["sha256"] = sha;
	marker["host"] = p_host_key;
	{
		Ref<FileAccess> f = FileAccess::open(stage.path_join(".installed.json"), FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(JSON::stringify(marker, "\t"));
		}
	}

	// Replace an older install of the same version in one step at the end.
	const String final_dir = tools_dir.path_join(id).path_join(version);
	DirAccess::make_dir_recursive_absolute(final_dir.get_base_dir());
	Ref<DirAccess> old_da = DirAccess::open(final_dir);
	if (old_da.is_valid()) {
		old_da->erase_contents_recursive();
		DirAccess::remove_absolute(final_dir);
	}
	const Error err = da->rename(stage, final_dir);
	if (err != OK) {
		da->change_dir(stage);
		da->erase_contents_recursive();
		DirAccess::remove_absolute(stage);
		return _result(err, "Could not move the tool into " + final_dir, id);
	}
	return _result(OK, vformat("Installed %s %s in %s.", String(p_entry.get("name", id)), version, final_dir), id);
}

Dictionary ExtensionCatalog::remove_tool(const String &p_id, const String &p_tools_dir) {
	if (!PackageManager::is_valid_name(p_id)) {
		return _result(ERR_INVALID_PARAMETER, "Invalid tool id.", p_id);
	}
	const String dir = p_tools_dir.path_join(p_id);
	Ref<DirAccess> da = DirAccess::open(dir);
	if (da.is_null()) {
		return _result(ERR_DOES_NOT_EXIST, "This tool is not installed.", p_id);
	}
	da->erase_contents_recursive();
	DirAccess::remove_absolute(dir);
	return _result(OK, "Removed " + p_id + ".", p_id);
}

String ExtensionCatalog::find_tool_file(const String &p_id, const String &p_relative_path, const String &p_tools_dir) {
	if (!PackageManager::is_valid_name(p_id) || !_is_safe_zip_path(p_relative_path)) {
		return String();
	}
	const String base = p_tools_dir.path_join(p_id);
	Ref<DirAccess> da = DirAccess::open(base);
	if (da.is_null()) {
		return String();
	}
	String best_version;
	String best_path;
	for (const String &version : da->get_directories()) {
		const String path = base.path_join(version).path_join(p_relative_path);
		if (FileAccess::exists(path) && (best_path.is_empty() || version.naturalnocasecmp_to(best_version) > 0)) {
			best_version = version;
			best_path = path;
		}
	}
	return best_path;
}

Array ExtensionCatalog::list_tools(const String &p_tools_dir) {
	Array out;
	Ref<DirAccess> da = DirAccess::open(p_tools_dir);
	if (da.is_null()) {
		return out;
	}
	Vector<String> ids;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (da->current_is_dir() && !name.begins_with(".") && PackageManager::is_valid_name(name)) {
			ids.push_back(name);
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &id : ids) {
		Ref<DirAccess> sub = DirAccess::open(p_tools_dir.path_join(id));
		if (sub.is_null()) {
			continue;
		}
		Vector<String> versions;
		sub->list_dir_begin();
		String v = sub->get_next();
		while (!v.is_empty()) {
			if (sub->current_is_dir() && !v.begins_with(".") && PackageManager::is_valid_name(v)) {
				versions.push_back(v);
			}
			v = sub->get_next();
		}
		sub->list_dir_end();
		for (const String &version : versions) {
			const String path = p_tools_dir.path_join(id).path_join(version);
			if (!FileAccess::exists(path.path_join(".installed.json"))) {
				continue; // Not finished or not made by this class.
			}
			Dictionary e;
			e["id"] = id;
			e["version"] = version;
			e["path"] = path;
			out.push_back(e);
		}
	}
	return out;
}

void ExtensionCatalog::_bind_methods() {
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("is_allowed_download_url", "url"), &ExtensionCatalog::is_allowed_download_url);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("is_valid_install_dir", "dir"), &ExtensionCatalog::is_valid_install_dir);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("parse_index", "json"), &ExtensionCatalog::parse_index);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("parse_entry", "json"), &ExtensionCatalog::parse_entry);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("install_archive", "entry", "zip_path", "consent"), &ExtensionCatalog::install_archive);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("remove_extension", "id"), &ExtensionCatalog::remove_extension);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("get_categories"), &ExtensionCatalog::get_categories);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("get_group", "entry"), &ExtensionCatalog::get_group);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("matches_query", "entry", "query"), &ExtensionCatalog::matches_query);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("resolve_install", "entry", "catalog", "installed_ids"), &ExtensionCatalog::resolve_install);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("set_store_dir", "dir"), &ExtensionCatalog::set_store_dir);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("store_find", "sha256"), &ExtensionCatalog::store_find);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("list_extensions"), &ExtensionCatalog::list_extensions);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("entry_from_record", "id", "record"), &ExtensionCatalog::entry_from_record);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("get_host_key"), &ExtensionCatalog::get_host_key);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("get_tools_dir"), &ExtensionCatalog::get_tools_dir);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("install_tool_archive", "entry", "zip_path", "consent", "host_key", "tools_dir"), &ExtensionCatalog::install_tool_archive);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("remove_tool", "id", "tools_dir"), &ExtensionCatalog::remove_tool);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("list_tools", "tools_dir"), &ExtensionCatalog::list_tools);
	ClassDB::bind_static_method("ExtensionCatalog", D_METHOD("find_tool_file", "id", "relative_path", "tools_dir"), &ExtensionCatalog::find_tool_file);
}

#endif // TOOLS_ENABLED
