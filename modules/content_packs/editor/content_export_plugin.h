/**************************************************************************/
/*  content_export_plugin.h                                               */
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

#include "../content_catalog.h"
#include "content_analyzer.h"

#include "editor/export/editor_export_plugin.h"

// Godot-Noa: writes the packs of the content groups next to the exported game, and the signed catalog that lists them.
class ContentExportPlugin : public EditorExportPlugin {
	GDSOFTCLASS(ContentExportPlugin, EditorExportPlugin);

	bool active = false;
	bool blocked = false; // The setup has errors: nothing is exported.
	Ref<ContentGroups> groups;
	ContentAnalyzer::Result plan;
	String groups_path;
	String private_key; // The key the catalog is signed with.
	String public_key;
	String backup_public_key;
	String base_url;
	String key_note;
	int64_t created = 0;
	String build_id;

	String _make_key_path(const Ref<EditorExportPreset> &p_preset) const;
	String _make_backup_key_path(const Ref<EditorExportPreset> &p_preset, const String &p_main_path) const;
	// Reads a key file, or makes a key and saves it there when p_create. Returns false (with a message) on trouble.
	bool _read_or_make_key(const String &p_path, bool p_create, const Ref<EditorExportPlatform> &p_platform, String &r_pem, bool &r_created);
	bool _load_or_create_key(const Ref<EditorExportPreset> &p_preset, const Ref<EditorExportPlatform> &p_platform);
	ContentCatalog _make_catalog() const;
	void _message(const Ref<EditorExportPlatform> &p_platform, EditorExportPlatform::ExportMessageType p_type, const String &p_text) const;

public:
	// Where the editor wants to hear about new keys (so that it can offer to save a copy). Argument: the key folder.
	static Callable keys_created_callback;
	// The folder of the signing keys of the open project when no file was chosen in the export options.
	static String get_default_key_dir();

	static constexpr const char *OPTION_BACKUP_KEY = "godot_noa/content_packs/backup_key_file";
	static constexpr const char *OPTION_SIGN_WITH = "godot_noa/content_packs/sign_with";
	static constexpr const char *OPTION_WITHDRAWN = "godot_noa/content_packs/withdrawn_keys";
	static constexpr const char *OPTION_BASE_URL = "godot_noa/content_packs/base_url";
	static constexpr const char *OPTION_ALLOW_CODE = "godot_noa/content_packs/allow_code_in_packs";
	static constexpr const char *OPTION_KEY = "godot_noa/content_packs/signing_key_file";
	static constexpr const char *CONFIG_PACK_PATH = "res://.godot/content_packs/config.json";
	static constexpr const char *CATALOG_PACK_PATH = "res://.godot/content_packs/catalog.json";

protected:
	// Runs before the GDScript plugin (plugins run in the order of their names), so that a file that goes into
	// another pack is skipped before anything is done with it.
	String get_name() const override { return "AA_ContentPacks"; }

	void _get_export_options(const Ref<EditorExportPlatform> &p_platform, List<EditorExportPlatform::ExportOption> *r_options) const override;
	void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
	void _export_extra_packs(const Ref<EditorExportPlatform> &p_platform, bool p_debug, const String &p_path) override;
	void _export_end() override;
};
