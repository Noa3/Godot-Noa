/**************************************************************************/
/*  build_profiles.h                                                      */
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

#include "editor/export/editor_export_plugin.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/gui/dialogs.h"

class Button;
class CheckBox;
class ExtensionCatalogDialog;
class ItchUploadDialog;
class ItemList;
class Label;
class LineEdit;
class Tree;
class VBoxContainer;

// Scene list of the project, stored in the project settings. When the list
// has at least one enabled scene, exports only contain those scenes plus
// everything they depend on (and the main scene).
class BuildProfiles {
public:
	static const char *SETTING_SCENES;

	struct SceneEntry {
		String path;
		bool enabled = true;
	};

	static void register_settings();
	static Vector<SceneEntry> get_scenes();
	static void set_scenes(const Vector<SceneEntry> &p_scenes);
	// Returns the enabled scenes and all of their dependencies.
	static HashSet<String> compute_included_files();
};

class BuildProfilesExportPlugin : public EditorExportPlugin {
	GDCLASS(BuildProfilesExportPlugin, EditorExportPlugin);

	HashSet<String> included;
	bool active = false;
	String export_path;
	bool export_debug = false;

public:
	virtual String get_name() const override { return "GodotNoaBuildProfiles"; }
	virtual void _export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) override;
	virtual void _export_end() override;
	virtual void _export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) override;
};

class BuildProfilesDialog : public ConfirmationDialog {
	GDCLASS(BuildProfilesDialog, ConfirmationDialog);

	Tree *scene_tree = nullptr;
	ItemList *platform_list = nullptr;
	CheckBox *steam_enabled = nullptr;
	LineEdit *steam_app_id = nullptr;
	LineEdit *steam_depot_id = nullptr;
	LineEdit *itch_target = nullptr;
	LineEdit *itch_version = nullptr;
	Label *itch_status = nullptr;
	Label *itch_hint = nullptr;
	VBoxContainer *itch_exports = nullptr;
	Button *itch_install_button = nullptr;
	Button *itch_login_button = nullptr;
	Button *itch_upload_button = nullptr;
	ExtensionCatalogDialog *catalog_dialog = nullptr;
	ItchUploadDialog *itch_dialog = nullptr;
	String butler_path;
	int itch_usable_exports = 0;
	Vector<BuildProfiles::SceneEntry> entries;

	void _refresh_tree();
	void _sync_from_tree();
	void _add_open_scenes();
	void _remove_selected();
	void _move_selected(int p_dir);
	void _open_export();
	void _confirmed();
	void _refresh_itch();
	void _update_itch_buttons();
	void _itch_install();
	void _itch_login();
	void _itch_upload();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void popup_dialog();
	BuildProfilesDialog();
};

class BuildProfilesPlugin : public EditorPlugin {
	GDCLASS(BuildProfilesPlugin, EditorPlugin);

	BuildProfilesDialog *dialog = nullptr;
	Ref<BuildProfilesExportPlugin> export_plugin;

	void _open();

public:
	virtual String get_plugin_name() const override { return "GodotNoaBuildProfiles"; }
	BuildProfilesPlugin();
	~BuildProfilesPlugin();
};

#endif // TOOLS_ENABLED
