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
class ExtensionCatalog : public Object {
	GDCLASS(ExtensionCatalog, Object);

	static Dictionary _result(Error p_error, const String &p_message, const String &p_id = String());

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
	// Entries: id, name, version, install_to.
	static Array list_extensions();
};

#endif // TOOLS_ENABLED
