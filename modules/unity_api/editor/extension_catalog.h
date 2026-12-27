/**************************************************************************/
/*  extension_catalog.h                                                   */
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

#pragma once

#ifdef TOOLS_ENABLED

#include "core/object/object.h"
#include "core/variant/dictionary.h"

// Downloadable extensions (for example platform SDK bindings) that are not part of the editor.
// A catalog is a folder on a web server with an index.json ({"entries": ["steam.json", ...]}) and one
// JSON file per extension. An entry needs: id, name, install_to (res://addons/<folder> or
// res://packages/<folder>), download_url (https only), sha256 (of the zip file) and, if the extension
// needs the developer's agreement (license, terms of a service), requires_user_consent {title, text}.
//
// An archive is only installed when its SHA-256 matches the catalog and, where the entry asks for it,
// the developer agreed. Files can only be written below install_to. Installed plugins are never
// enabled by this class: the developer does that in Project Settings > Plugins.
//
// The state is kept in the "extensions" section of res://packages.json.
//
// Tools: an entry with "kind": "tool" is a program the editor uses (for example the compiler zig for
// `@native` functions), not a part of the project. It has no install_to and no download_url. Instead
// "downloads" maps "<os>.<arch>" (for example "linuxbsd.x86_64", "windows.x86_64") to
// {"url", "sha256", "strip", "executables"}; the file for the computer the editor runs on is used.
// "strip" is the folder inside the zip whose content is unpacked (everything else is ignored),
// "executables" are files in it that get the execute permission. A tool is installed once per editor
// into <editor data folder>/tools/<id>/<version>/, shared by all projects, and is never exported.
// Entries without "kind" (all existing ones) work as before.
class ExtensionCatalog : public Object {
	GDCLASS(ExtensionCatalog, Object);

	static Dictionary _result(Error p_error, const String &p_message, const String &p_id = String());
	static Dictionary _parse_tool_entry(const Dictionary &p_src, Dictionary p_entry, Dictionary p_result);

protected:
	static void _bind_methods();

public:
	static bool is_allowed_download_url(const String &p_url);
	static bool is_valid_install_dir(const String &p_dir);
	static bool is_valid_sha256(const String &p_hash);
	// A file name in index.json: letters, digits, . _ - and ending in .json.
	static bool is_valid_entry_file(const String &p_file);

	// Returns the validated file names of an index.json text; empty if the text is not a valid index.
	static PackedStringArray parse_index(const String &p_json);
	// Returns {"error", "message", "entry"}; entry is the checked Dictionary.
	static Dictionary parse_entry(const String &p_json);

	// Checks the hash of the zip file and unpacks it. p_consent must be true if the entry asks for consent.
	static Dictionary install_archive(const Dictionary &p_entry, const String &p_zip_path, bool p_consent);
	static Dictionary remove_extension(const String &p_id);
	// Builds a catalog entry from the record in packages.json (so a project can be restored without the
	// catalog). Checks everything again; returns an empty Dictionary if the record is not valid.
	static Dictionary entry_from_record(const String &p_id, const Dictionary &p_record);
	// Entries: id, name, version, install_to.
	static Array list_extensions();

	// The per-computer store of downloaded archives, <editor data folder>/package_store/<sha256>.zip. Every
	// archive that passed the hash check is kept there, so the next project (or the same one without a network)
	// does not download it again. A stored file is checked again before it is used; a damaged one is deleted.
	// set_store_dir() replaces the folder (for tests); an empty path goes back to the default.
	static String get_store_dir();
	static void set_store_dir(const String &p_dir);
	// Copies the archive into the store if its hash is p_sha256. Returns true if it is in the store afterwards.
	static bool store_put(const String &p_zip_path, const String &p_sha256);
	// The path of the stored archive for p_sha256, or an empty string.
	static String store_find(const String &p_sha256);

	// Groups: "category" of an entry, one of the names below; anything else is shown under "Other". Entries also
	// have tags (search words), depends (ids that are installed with it), renderers (forward_plus, mobile,
	// gl_compatibility; empty = all) and size_bytes (-1 if not known). An entry with "kind": "bundle" has no files of its
	// own, only includes (ids): installing it installs those entries.
	static PackedStringArray get_categories();
	static String get_group(const Dictionary &p_entry);
	// True if every word of p_query (case ignored) is in the name, id, description, category or a tag.
	static bool matches_query(const Dictionary &p_entry, const String &p_query);
	// What installing p_entry means: {"entries": Array in install order (dependencies first, bundle members
	// expanded, installed ones and tools left out, no duplicates), "unknown": ids the catalog does not list,
	// "tools": names of tools (installed one by one), "bytes", "unknown_sizes"}.
	static Dictionary resolve_install(const Dictionary &p_entry, const Array &p_catalog, const PackedStringArray &p_installed_ids);

	static bool is_tool(const Dictionary &p_entry);
	// "<os>.<arch>" of the computer the editor runs on, for example "linuxbsd.x86_64".
	static String get_host_key();
	// <editor data folder>/tools
	static String get_tools_dir();
	// The download of a tool entry for a computer, {url, sha256, strip, executables}; empty if there is none.
	static Dictionary get_tool_download(const Dictionary &p_entry, const String &p_host_key);
	// Checks the hash of the downloaded file and unpacks the tool (a .zip or a .tar.gz; links in a tar.gz become copies). p_consent must be true if the entry asks for consent.
	static Dictionary install_tool_archive(const Dictionary &p_entry, const String &p_zip_path, bool p_consent, const String &p_host_key, const String &p_tools_dir);
	static Dictionary remove_tool(const String &p_id, const String &p_tools_dir);
	// The file p_relative_path inside the newest installed version of tool p_id, or an empty string.
	static String find_tool_file(const String &p_id, const String &p_relative_path, const String &p_tools_dir);
	// Installed tools: id, version, path (the folder).
	static Array list_tools(const String &p_tools_dir);
};

#endif // TOOLS_ENABLED
