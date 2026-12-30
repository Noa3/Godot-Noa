/**************************************************************************/
/*  build_profiles.cpp                                                    */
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

#include "build_profiles.h"

#include "extension_catalog_dialog.h"
#include "itch_export.h"
#include "itch_upload_dialog.h"
#include "steam_export.h"

#include "core/config/project_settings.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_uid.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/export/editor_export_preset.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/separator.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tree.h"

const char *BuildProfiles::SETTING_SCENES = "godot_noa/build/scenes_in_build";

void BuildProfiles::register_settings() {
	SteamExport::register_settings();
	ItchExport::register_settings();
	GLOBAL_DEF(PropertyInfo(Variant::ARRAY, SETTING_SCENES, PROPERTY_HINT_ARRAY_TYPE, "Dictionary"), Array());
}

Vector<BuildProfiles::SceneEntry> BuildProfiles::get_scenes() {
	Vector<SceneEntry> result;
	Array arr = GLOBAL_GET(SETTING_SCENES);
	for (int i = 0; i < arr.size(); i++) {
		Dictionary d = arr[i];
		SceneEntry e;
		e.path = d.get("path", "");
		e.enabled = d.get("enabled", true);
		if (!e.path.is_empty()) {
			result.push_back(e);
		}
	}
	return result;
}

void BuildProfiles::set_scenes(const Vector<SceneEntry> &p_scenes) {
	Array arr;
	for (const SceneEntry &e : p_scenes) {
		Dictionary d;
		d["path"] = e.path;
		d["enabled"] = e.enabled;
		arr.push_back(d);
	}
	ProjectSettings::get_singleton()->set_setting(SETTING_SCENES, arr);
	ProjectSettings::get_singleton()->save();
}

static void _collect(const String &p_path, HashSet<String> &r_set) {
	if (p_path.is_empty() || r_set.has(p_path)) {
		return;
	}
	r_set.insert(p_path);
	List<String> deps;
	ResourceLoader::get_dependencies(p_path, &deps);
	for (const String &dep : deps) {
		// Format: "uid://...::type::path" or just a path.
		Vector<String> parts = dep.split("::");
		String path = parts[parts.size() - 1];
		if (path.begins_with("uid://")) {
			ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(path);
			if (!ResourceUID::get_singleton()->has_id(id)) {
				continue;
			}
			path = ResourceUID::get_singleton()->get_id_path(id);
		}
		_collect(path, r_set);
	}
}

HashSet<String> BuildProfiles::compute_included_files() {
	HashSet<String> result;
	for (const SceneEntry &e : get_scenes()) {
		if (e.enabled) {
			_collect(e.path, result);
		}
	}
	String main_scene = GLOBAL_GET("application/run/main_scene");
	if (!main_scene.is_empty()) {
		if (main_scene.begins_with("uid://")) {
			ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(main_scene);
			if (ResourceUID::get_singleton()->has_id(id)) {
				main_scene = ResourceUID::get_singleton()->get_id_path(id);
			}
		}
		_collect(main_scene, result);
	}
	return result;
}

void BuildProfilesExportPlugin::_export_end() {
	if (export_path.is_empty()) {
		return;
	}
	Ref<EditorExportPlatform> platform = get_export_platform();
	const String os = platform.is_valid() ? platform->get_os_name() : String();
	// Remember where the build went, so "Upload to itch.io" in the build profiles knows what to send.
	ItchExport::record_export(os, export_path, export_debug);
	if (bool(GLOBAL_GET(SteamExport::SETTING_ENABLED)) && (os == "Windows" || os == "Linux" || os == "macOS")) {
		Dictionary r = SteamExport::write_files(export_path, export_debug);
		if (int(r["error"]) != OK) {
			WARN_PRINT("Steam build scripts: " + String(r["message"]));
		}
	}
	export_path = String();
}

void BuildProfilesExportPlugin::_export_begin(const HashSet<String> &p_features, bool p_debug, const String &p_path, int p_flags) {
	export_path = p_path;
	export_debug = p_debug;
	included.clear();
	bool any = false;
	for (const BuildProfiles::SceneEntry &e : BuildProfiles::get_scenes()) {
		any = any || e.enabled;
	}
	active = any;
	if (active) {
		included = BuildProfiles::compute_included_files();
	}
}

void BuildProfilesExportPlugin::_export_file(const String &p_path, const String &p_type, const HashSet<String> &p_features) {
	if (p_path == "res://steam_appid.txt") {
		// Only the build adds this file, next to the executable, and only for debug exports.
		skip();
		return;
	}
	if (p_path == "res://asset_labels.json") {
		// Editor-only data (asset labels), never part of a game.
		skip();
		return;
	}
	if (active && p_type == "PackedScene" && !included.has(p_path)) {
		skip();
	}
}

void BuildProfilesDialog::_notification(int p_what) {
}

void BuildProfilesDialog::_bind_methods() {
	ClassDB::bind_method(D_METHOD("popup_dialog"), &BuildProfilesDialog::popup_dialog);
}

void BuildProfilesDialog::_refresh_tree() {
	scene_tree->clear();
	TreeItem *root = scene_tree->create_item();
	for (int i = 0; i < entries.size(); i++) {
		TreeItem *item = scene_tree->create_item(root);
		item->set_cell_mode(0, TreeItem::CELL_MODE_CHECK);
		item->set_editable(0, true);
		item->set_checked(0, entries[i].enabled);
		item->set_text(1, entries[i].path);
		item->set_text(2, itos(i));
		item->set_text_alignment(2, HORIZONTAL_ALIGNMENT_RIGHT);
	}
}

void BuildProfilesDialog::_sync_from_tree() {
	TreeItem *root = scene_tree->get_root();
	if (!root) {
		return;
	}
	int i = 0;
	for (TreeItem *item = root->get_first_child(); item && i < entries.size(); item = item->get_next(), i++) {
		entries.write[i].enabled = item->is_checked(0);
	}
}

void BuildProfilesDialog::_add_open_scenes() {
	_sync_from_tree();
	EditorData &data = EditorNode::get_editor_data();
	for (int i = 0; i < data.get_edited_scene_count(); i++) {
		String path = data.get_scene_path(i);
		if (path.is_empty()) {
			continue;
		}
		bool exists = false;
		for (const BuildProfiles::SceneEntry &e : entries) {
			exists = exists || e.path == path;
		}
		if (!exists) {
			BuildProfiles::SceneEntry e;
			e.path = path;
			entries.push_back(e);
		}
	}
	_refresh_tree();
}

void BuildProfilesDialog::_remove_selected() {
	_sync_from_tree();
	TreeItem *sel = scene_tree->get_selected();
	if (!sel) {
		return;
	}
	entries.remove_at(sel->get_index());
	_refresh_tree();
}

void BuildProfilesDialog::_move_selected(int p_dir) {
	_sync_from_tree();
	TreeItem *sel = scene_tree->get_selected();
	if (!sel) {
		return;
	}
	int from = sel->get_index();
	int to = from + p_dir;
	if (to < 0 || to >= entries.size()) {
		return;
	}
	SWAP(entries.write[from], entries.write[to]);
	_refresh_tree();
	scene_tree->get_root()->get_child(to)->select(1);
}

void BuildProfilesDialog::_refresh_itch() {
	butler_path = ItchExport::find_butler();
	const bool has_butler = !butler_path.is_empty();
	String status;
	if (!has_butler) {
		status = TTR("butler (itch.io's upload program) was not found. Install it with the button below.");
	} else {
		status = TTR("butler found:") + " " + ItchExport::get_butler_version(butler_path) + ", ";
		status += ItchExport::has_butler_login() ? TTR("logged in.") : TTR("not logged in yet (use \"Log in...\").");
	}
	itch_status->set_text(status);
	itch_install_button->set_visible(!has_butler);
	itch_login_button->set_disabled(!has_butler);

	for (int i = itch_exports->get_child_count() - 1; i >= 0; i--) {
		Node *c = itch_exports->get_child(i);
		itch_exports->remove_child(c);
		memdelete(c);
	}
	const Array recorded = ItchExport::get_recorded_exports();
	itch_usable_exports = 0;
	for (const Variant &v : recorded) {
		Dictionary e = v;
		const String os = e["os"];
		Dictionary check = ItchExport::check_export(e["path"], os, e["debug"]);
		CheckBox *cb = memnew(CheckBox);
		cb->set_text(os + " (" + ItchExport::get_channel(os) + "): " + (int(check["error"]) == OK ? String(e["path"]).get_base_dir() : String(check["message"])));
		cb->set_meta("itch_export", e);
		cb->set_disabled(int(check["error"]) != OK);
		cb->set_pressed(int(check["error"]) == OK);
		itch_exports->add_child(cb);
		itch_usable_exports += int(check["error"]) == OK ? 1 : 0;
	}
	if (recorded.is_empty()) {
		Label *none = memnew(Label);
		none->set_text(TTR("No export yet. Export the game with a release preset first (Open Export Dialog...)."));
		itch_exports->add_child(none);
	}
	_update_itch_buttons();
}

void BuildProfilesDialog::_update_itch_buttons() {
	const bool valid_target = ItchExport::is_valid_target(itch_target->get_text().strip_edges().to_lower());
	itch_upload_button->set_disabled(butler_path.is_empty() || !valid_target || itch_usable_exports == 0);
	itch_hint->set_text(valid_target ? String() : TTR("Page: enter your itch.io user name and game name as \"user/game\", the way they appear in the page address (user.itch.io/game)."));
}

void BuildProfilesDialog::_itch_install() {
	PackedStringArray ids;
	ids.push_back(ItchExport::TOOL_ID);
	catalog_dialog->open_for_wanted(ids);
}

void BuildProfilesDialog::_itch_login() {
	if (!butler_path.is_empty()) {
		itch_dialog->popup_login(butler_path);
	}
}

void BuildProfilesDialog::_itch_upload() {
	const String target = itch_target->get_text().strip_edges().to_lower();
	const String version = itch_version->get_text().strip_edges();
	if (butler_path.is_empty() || !ItchExport::is_valid_target(target)) {
		return;
	}
	if (!ItchExport::is_valid_version(version)) {
		itch_hint->set_text(TTR("The version text may not start with \"-\" and has to be short, on one line."));
		return;
	}
	Array selected;
	for (int i = 0; i < itch_exports->get_child_count(); i++) {
		CheckBox *cb = Object::cast_to<CheckBox>(itch_exports->get_child(i));
		if (cb && cb->is_pressed() && !cb->is_disabled() && cb->has_meta("itch_export")) {
			selected.push_back(cb->get_meta("itch_export"));
		}
	}
	if (selected.is_empty()) {
		return;
	}
	// Remember the page and version, the dialog below shows them again before anything is sent.
	_confirmed();
	itch_dialog->popup_upload(butler_path, target, version, selected);
}

void BuildProfilesDialog::_open_export() {
	_confirmed();
	hide();
	EditorNode::get_singleton()->trigger_menu_option(EditorNode::PROJECT_EXPORT, true);
}

void BuildProfilesDialog::_confirmed() {
	_sync_from_tree();
	BuildProfiles::set_scenes(entries);
	ProjectSettings *ps = ProjectSettings::get_singleton();
	ps->set_setting(SteamExport::SETTING_ENABLED, steam_enabled->is_pressed());
	ps->set_setting(SteamExport::SETTING_APP_ID, steam_app_id->get_text().strip_edges());
	ps->set_setting(SteamExport::SETTING_DEPOT_ID, steam_depot_id->get_text().strip_edges());
	ps->set_setting(ItchExport::SETTING_TARGET, itch_target->get_text().strip_edges().to_lower());
	ps->set_setting(ItchExport::SETTING_VERSION, itch_version->get_text().strip_edges());
	ps->save();
}

void BuildProfilesDialog::popup_dialog() {
	entries = BuildProfiles::get_scenes();
	_refresh_tree();
	steam_enabled->set_pressed(GLOBAL_GET(SteamExport::SETTING_ENABLED));
	steam_app_id->set_text(GLOBAL_GET(SteamExport::SETTING_APP_ID));
	steam_depot_id->set_text(GLOBAL_GET(SteamExport::SETTING_DEPOT_ID));
	itch_target->set_text(GLOBAL_GET(ItchExport::SETTING_TARGET));
	itch_version->set_text(GLOBAL_GET(ItchExport::SETTING_VERSION));
	_refresh_itch();

	platform_list->clear();
	EditorExport *ee = EditorExport::get_singleton();
	for (int i = 0; i < ee->get_export_preset_count(); i++) {
		Ref<EditorExportPreset> preset = ee->get_export_preset(i);
		platform_list->add_item(preset->get_name() + " (" + preset->get_platform()->get_name() + ")");
	}
	if (platform_list->get_item_count() == 0) {
		platform_list->add_item(TTR("No export presets yet. Use \"Open Export Dialog\" to add one."), Ref<Texture2D>(), false);
	}
	popup_centered_clamped(Size2(900, 760) * EDSCALE);
}

BuildProfilesDialog::BuildProfilesDialog() {
	set_title(TTR("Build Profiles"));
	set_ok_button_text(TTR("Save"));
	connect(SceneStringName(confirmed), callable_mp(this, &BuildProfilesDialog::_confirmed));

	HSplitContainer *split = memnew(HSplitContainer);
	add_child(split);

	VBoxContainer *left = memnew(VBoxContainer);
	left->set_custom_minimum_size(Size2(220, 0) * EDSCALE);
	split->add_child(left);
	Label *plat_label = memnew(Label);
	plat_label->set_text(TTR("Platforms (export presets)"));
	left->add_child(plat_label);
	platform_list = memnew(ItemList);
	platform_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	left->add_child(platform_list);
	Button *export_button = memnew(Button);
	export_button->set_text(TTR("Open Export Dialog..."));
	export_button->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_open_export));
	left->add_child(export_button);

	VBoxContainer *right = memnew(VBoxContainer);
	right->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	split->add_child(right);
	Label *scene_label = memnew(Label);
	scene_label->set_text(TTR("Scenes In Build"));
	right->add_child(scene_label);
	Label *hint = memnew(Label);
	hint->set_text(TTR("Empty list: all scenes are exported. Otherwise only enabled scenes, their dependencies and the main scene are."));
	hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	right->add_child(hint);

	scene_tree = memnew(Tree);
	scene_tree->set_columns(3);
	scene_tree->set_hide_root(true);
	scene_tree->set_column_titles_visible(true);
	scene_tree->set_column_title(0, "");
	scene_tree->set_column_title(1, TTR("Scene"));
	scene_tree->set_column_title(2, TTR("Index"));
	scene_tree->set_column_expand(0, false);
	scene_tree->set_column_expand(2, false);
	scene_tree->set_column_custom_minimum_width(2, 60 * EDSCALE);
	scene_tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	right->add_child(scene_tree);

	HBoxContainer *buttons = memnew(HBoxContainer);
	right->add_child(buttons);
	Button *add = memnew(Button);
	add->set_text(TTR("Add Open Scenes"));
	add->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_add_open_scenes));
	buttons->add_child(add);
	Button *remove = memnew(Button);
	remove->set_text(TTR("Remove"));
	remove->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_remove_selected));
	buttons->add_child(remove);
	Button *up = memnew(Button);
	up->set_text(TTR("Up"));
	up->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_move_selected).bind(-1));
	buttons->add_child(up);
	Button *down = memnew(Button);
	down->set_text(TTR("Down"));
	down->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_move_selected).bind(1));
	buttons->add_child(down);

	right->add_child(memnew(HSeparator));
	Label *steam_label = memnew(Label);
	steam_label->set_text(TTR("Steam"));
	right->add_child(steam_label);
	steam_enabled = memnew(CheckBox);
	steam_enabled->set_text(TTR("Create Steam build scripts after desktop exports"));
	steam_enabled->set_tooltip_text(TTR("Writes a SteamCMD script into a steam_build folder next to the export folder. Debug exports also get steam_appid.txt next to the executable."));
	right->add_child(steam_enabled);
	HBoxContainer *steam_ids = memnew(HBoxContainer);
	right->add_child(steam_ids);
	steam_ids->add_child(memnew(Label(TTR("App ID"))));
	steam_app_id = memnew(LineEdit);
	steam_app_id->set_placeholder(TTR("Number from Steamworks"));
	steam_app_id->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	steam_ids->add_child(steam_app_id);
	steam_ids->add_child(memnew(Label(TTR("Depot ID"))));
	steam_depot_id = memnew(LineEdit);
	steam_depot_id->set_placeholder(TTR("Empty: App ID + 1"));
	steam_depot_id->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	steam_ids->add_child(steam_depot_id);
	Label *steam_hint = memnew(Label);
	steam_hint->set_text(TTR("No account name or password is stored here or written to the scripts. SteamCMD asks for them when you upload."));
	steam_hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	right->add_child(steam_hint);
	right->add_child(memnew(HSeparator));
	Label *itch_label = memnew(Label);
	itch_label->set_text(TTR("itch.io"));
	right->add_child(itch_label);
	HBoxContainer *itch_ids = memnew(HBoxContainer);
	right->add_child(itch_ids);
	itch_ids->add_child(memnew(Label(TTR("Page"))));
	itch_target = memnew(LineEdit);
	itch_target->set_placeholder(TTR("user/game, as in user.itch.io/game"));
	itch_target->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	itch_target->connect(SceneStringName(text_changed), callable_mp(this, &BuildProfilesDialog::_update_itch_buttons).unbind(1));
	itch_ids->add_child(itch_target);
	itch_ids->add_child(memnew(Label(TTR("Version"))));
	itch_version = memnew(LineEdit);
	itch_version->set_placeholder(TTR("Empty: itch.io counts up"));
	itch_version->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	itch_ids->add_child(itch_version);
	itch_hint = memnew(Label);
	itch_hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	right->add_child(itch_hint);
	itch_status = memnew(Label);
	itch_status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	right->add_child(itch_status);
	itch_exports = memnew(VBoxContainer);
	right->add_child(itch_exports);
	HBoxContainer *itch_buttons = memnew(HBoxContainer);
	right->add_child(itch_buttons);
	itch_install_button = memnew(Button);
	itch_install_button->set_text(TTR("Install butler..."));
	itch_install_button->set_tooltip_text(TTR("Downloads itch.io's own upload program once for the editor (MIT license, checked against a fixed hash). It is never part of a game."));
	itch_install_button->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_itch_install));
	itch_buttons->add_child(itch_install_button);
	itch_login_button = memnew(Button);
	itch_login_button->set_text(TTR("Log in..."));
	itch_login_button->set_tooltip_text(TTR("Runs \"butler login\": the browser opens, you allow butler there. The login stays in butler's own file; the editor never sees it."));
	itch_login_button->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_itch_login));
	itch_buttons->add_child(itch_login_button);
	itch_upload_button = memnew(Button);
	itch_upload_button->set_text(TTR("Upload to itch.io..."));
	itch_upload_button->set_tooltip_text(TTR("Shows the page, channel, version and size of every build and only uploads after you confirm."));
	itch_upload_button->connect(SceneStringName(pressed), callable_mp(this, &BuildProfilesDialog::_itch_upload));
	itch_buttons->add_child(itch_upload_button);

	catalog_dialog = memnew(ExtensionCatalogDialog);
	catalog_dialog->connect("visibility_changed", callable_mp(this, &BuildProfilesDialog::_refresh_itch));
	add_child(catalog_dialog);
	itch_dialog = memnew(ItchUploadDialog);
	add_child(itch_dialog);
}

void BuildProfilesPlugin::_open() {
	dialog->popup_dialog();
}

BuildProfilesPlugin::BuildProfilesPlugin() {
	EDITOR_DEF("export/godot_noa/butler_path", "");
	EditorSettings::get_singleton()->add_property_hint(PropertyInfo(Variant::STRING, "export/godot_noa/butler_path", PROPERTY_HINT_GLOBAL_FILE, "*"));
	dialog = memnew(BuildProfilesDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	add_tool_menu_item(TTRC("Build Profiles..."), callable_mp(this, &BuildProfilesPlugin::_open));

	export_plugin.instantiate();
	add_export_plugin(export_plugin);
}

BuildProfilesPlugin::~BuildProfilesPlugin() {
	remove_export_plugin(export_plugin);
	remove_tool_menu_item(TTRC("Build Profiles..."));
}

#endif // TOOLS_ENABLED
