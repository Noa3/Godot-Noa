/**************************************************************************/
/*  package_manager_dialog.cpp                                            */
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

#include "package_manager_dialog.h"

#include "extension_catalog_dialog.h"
#include "package_lock.h"
#include "package_manager.h"
#include "package_restorer.h"
#include "project_share.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/version.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/tree.h"
#include "scene/main/scene_tree.h"
#include "servers/display/display_server.h"

String PackageManagerPlugin::_selected_name() const {
	TreeItem *item = tree->get_selected();
	return item ? String(item->get_metadata(0)) : String();
}

void PackageManagerPlugin::_refresh() {
	tree->clear();
	TreeItem *root = tree->create_item();
	const Array packages = PackageManager::list_installed();
	const PackedStringArray modified = PackageManager::get_modified();
	for (int i = 0; i < packages.size(); i++) {
		const Dictionary p = packages[i];
		TreeItem *item = tree->create_item(root);
		item->set_text(0, p["display_name"]);
		item->set_metadata(0, p["name"]);
		item->set_tooltip_text(0, String(p["path"]));
		item->set_text(1, p["version"]);
		const String source = p["source"];
		const bool managed = p.get("managed", false);
		item->set_text(2, source == "git" ? TTR("Git") : (source == "folder" ? TTR("Folder") : (source == "extension" ? TTR("Extension") : TTR("Addon (not managed)"))));
		item->set_metadata(1, managed);
		if (!managed) {
			item->set_custom_color(0, Color(0.7, 0.7, 0.7));
			item->set_tooltip_text(0, TTR("Not installed by the package manager. It can not be removed or updated here."));
		}
		item->set_tooltip_text(2, String(p["url"]));
		item->set_text(3, bool(p["installed"]) ? TTR("Installed") : TTR("Missing"));
		if (!bool(p["installed"])) {
			item->set_custom_color(3, Color(1, 0.6, 0.3));
		} else if (modified.has(String(p["name"]))) {
			item->set_text(3, TTR("Modified"));
			item->set_custom_color(3, Color(1, 0.6, 0.3));
			item->set_tooltip_text(3, TTR("This package was changed after it was installed. Git does not see the change. Use Take Over to commit it like your own code."));
		}
	}
}

void PackageManagerPlugin::_show_result(const Dictionary &p_result) {
	const bool ok = int(p_result["error"]) == OK;
	status->set_text(String(p_result["message"]));
	status->add_theme_color_override(SceneStringName(font_color), ok ? Color(0.6, 1, 0.6) : Color(1, 0.5, 0.5));
	_refresh();
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->scan();
	}
}

void PackageManagerPlugin::_open() {
	status->set_text("");
	_refresh();
	dialog->popup_centered(Size2(760, 460) * EDSCALE);
}

void PackageManagerPlugin::_add_git_pressed() {
	git_url->clear();
	git_ref->clear();
	git_dialog->popup_centered();
	git_url->grab_focus();
}

void PackageManagerPlugin::_git_confirmed() {
	status->set_text(TTR("Cloning..."));
	_show_result(PackageManager::add_from_git(git_url->get_text(), git_ref->get_text().strip_edges()));
}

void PackageManagerPlugin::_add_folder_pressed() {
	folder_dialog->popup_file_dialog();
}

void PackageManagerPlugin::_folder_selected(const String &p_dir) {
	_show_result(PackageManager::add_from_folder(p_dir));
}

void PackageManagerPlugin::_update_pressed() {
	const String name = _selected_name();
	if (name.is_empty()) {
		status->set_text(TTR("Select a package first."));
		return;
	}
	_show_result(PackageManager::update(name));
}

void PackageManagerPlugin::_update_all_pressed() {
	String log;
	const Array packages = PackageManager::list_installed();
	for (int i = 0; i < packages.size(); i++) {
		const Dictionary p = packages[i];
		if (String(p["source"]) == "addon") {
			continue;
		}
		const Dictionary r = PackageManager::update(p["name"]);
		log += String(r["message"]) + "\n";
	}
	Dictionary result;
	result["error"] = OK;
	result["message"] = log.is_empty() ? TTR("No packages to update.") : log.strip_edges();
	_show_result(result);
}

void PackageManagerPlugin::_remove_pressed() {
	remove_name = _selected_name();
	if (remove_name.is_empty()) {
		status->set_text(TTR("Select a package first."));
		return;
	}
	TreeItem *sel = tree->get_selected();
	if (sel && !bool(sel->get_metadata(1))) {
		status->set_text(TTR("This addon was not installed by the package manager. Delete its folder yourself if you want it gone."));
		return;
	}
	remove_dialog->set_text(vformat(TTR("Remove package \"%s\" and delete its files?"), remove_name));
	remove_dialog->popup_centered();
}

void PackageManagerPlugin::_remove_confirmed() {
	_show_result(PackageManager::remove(remove_name));
}

void PackageManagerPlugin::_extensions_pressed() {
	extensions_dialog->open();
}

void PackageManagerPlugin::_take_over_pressed() {
	const String name = _selected_name();
	if (name.is_empty()) {
		status->set_text(TTR("Select a package first."));
		return;
	}
	_show_result(PackageManager::adopt(name));
}

// Tools > Share Project...
void PackageManagerPlugin::_share_open() {
	_share_update_summary();
	share_dialog->popup_centered(Size2(520, 0) * EDSCALE);
}

void PackageManagerPlugin::_share_update_summary() {
	const Dictionary plan = ProjectShare::plan(share_packages->is_pressed());
	String text = vformat(TTR("%d files, %s."), Array(plan["files"]).size(), String::humanize_size(int64_t(plan["bytes"])));
	text += "\n" + TTR("Left out: .godot (caches, imported files, export credentials), version control folders, signing keys and certificates, .env files, passwords and keys in export_presets.cfg.");
	const Array skipped = plan["packages_skipped"];
	if (skipped.size() > 0) {
		text += "\n" + vformat(TTR("Packages not packed (%d): the other person is asked once to load them."), skipped.size());
	}
	share_summary->set_text(text);
}

void PackageManagerPlugin::_share_confirmed() {
	share_file_dialog->set_current_file(ProjectSettings::get_singleton()->get_resource_path().get_file() + ".zip");
	share_file_dialog->popup_file_dialog();
}

void PackageManagerPlugin::_share_file_selected(const String &p_path) {
	const Dictionary r = ProjectShare::share(p_path, share_packages->is_pressed());
	_show_result(r);
	dialog->popup_centered_ratio(0.5);
}

// The project remembers the editor version that saved it. A newer one may have changed files in ways this editor does not know.
static bool _newer_than_running(const String &p_recorded) {
	const Vector<String> parts = p_recorded.split(".");
	if (parts.size() < 3) {
		return false;
	}
	const int rec[3] = { static_cast<int>(parts[0].to_int()), static_cast<int>(parts[1].to_int()), static_cast<int>(parts[2].to_int()) };
	const int cur[3] = { GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_PATCH };
	for (int i = 0; i < 3; i++) {
		if (rec[i] != cur[i]) {
			return rec[i] > cur[i];
		}
	}
	return false;
}

void PackageManagerPlugin::_version_check() {
	const String recorded = ProjectSettings::get_singleton()->get_setting("godot_noa/project/editor_version", "");
	if (!recorded.is_empty() && _newer_than_running(recorded)) {
		version_dialog->set_text(vformat(TTR("This project was last saved with GodotN %s. This editor is %s, which is older. Saving here can change files in ways the newer version does not understand.\n\nOpen it anyway?"), recorded, vformat("%d.%d.%d", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_PATCH)));
		version_dialog->popup_centered(Size2(520, 0) * EDSCALE);
		return; // The version is not overwritten while the question is open.
	}
	// Remembered in the settings (saved with the next normal save, nothing is written now).
	ProjectSettings::get_singleton()->set_setting("godot_noa/project/editor_version", String(vformat("%d.%d.%d", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_PATCH)));
}

void PackageManagerPlugin::_version_confirmed() {
	// The decision is made: from now on the version of this editor is the one saved.
	ProjectSettings::get_singleton()->set_setting("godot_noa/project/editor_version", String(vformat("%d.%d.%d", GODOT_VERSION_MAJOR, GODOT_VERSION_MINOR, GODOT_VERSION_PATCH)));
}

void PackageManagerPlugin::_version_quit() {
	get_tree()->quit(1);
}

void PackageManagerPlugin::_restore_pressed() {
	_ask_restore();
}

// One question for everything the project lists and this computer does not have yet.
void PackageManagerPlugin::_ask_restore() {
	const Array missing = PackageLock::get_missing();
	if (missing.is_empty()) {
		status->set_text(TTR("Nothing is missing."));
		return;
	}
	restore_dialog->set_text(PackageLock::describe(missing));
	restore_dialog->popup_centered(Size2(560, 0) * EDSCALE);
}

void PackageManagerPlugin::_restore_confirmed() {
	if (!restorer->is_running()) {
		restorer->start();
	}
}

void PackageManagerPlugin::_restore_finished(const Dictionary &p_result) {
	_show_result(p_result);
	EditorFileSystem::get_singleton()->scan();
}

// A project with missing packages opens as usual; the question comes once, and nothing is loaded before the answer.
// For build servers: godot --headless --editor --path <project> -- --restore-packages loads everything without
// a question (the person who starts the command agrees by starting it) and quits.
void PackageManagerPlugin::_startup_check() {
	const bool restore_and_quit = OS::get_singleton()->get_cmdline_user_args().find("--restore-packages") != nullptr;
	if (PackageLock::get_missing().is_empty()) {
		if (restore_and_quit) {
			print_line("Nothing is missing.");
			get_tree()->quit(0);
			return;
		}
		// The project asks for catalog packages (packages.wanted.json): one question, after the catalog has loaded.
		const PackedStringArray wanted = PackageLock::get_wanted();
		if (!wanted.is_empty() && DisplayServer::get_singleton()->get_name() != "headless") {
			extensions_dialog->open_for_wanted(wanted);
		}
		return;
	}
	if (restore_and_quit) {
		restorer->connect("finished", callable_mp(this, &PackageManagerPlugin::_headless_finished));
		restorer->start();
		return;
	}
	if (DisplayServer::get_singleton()->get_name() != "headless") {
		_ask_restore();
	}
}

void PackageManagerPlugin::_headless_finished(const Dictionary &p_result) {
	print_line(String(p_result["message"]));
	get_tree()->quit(int(p_result["error"]) == OK ? 0 : 1);
}

PackageManagerPlugin::PackageManagerPlugin() {
	dialog = memnew(AcceptDialog);
	dialog->set_title(TTR("Package Manager"));
	dialog->set_ok_button_text(TTR("Close"));

	VBoxContainer *vb = memnew(VBoxContainer);
	dialog->add_child(vb);

	HBoxContainer *buttons = memnew(HBoxContainer);
	vb->add_child(buttons);
	const struct {
		const char *text;
		const char *tooltip;
		void (PackageManagerPlugin::*method)();
	} entries[] = {
		{ TTRC("Add from Git URL..."), TTRC("Installs a package from a Git repository."), &PackageManagerPlugin::_add_git_pressed },
		{ TTRC("Add from Folder..."), TTRC("Installs a package from a folder on this computer."), &PackageManagerPlugin::_add_folder_pressed },
		{ TTRC("Update"), TTRC("Fetches the selected package again."), &PackageManagerPlugin::_update_pressed },
		{ TTRC("Update All"), TTRC("Fetches all Git and folder packages again."), &PackageManagerPlugin::_update_all_pressed },
		{ TTRC("Take Over"), TTRC("Commits the selected package like your own code (removes its .gitignore). Use it when you changed the package."), &PackageManagerPlugin::_take_over_pressed },
		{ TTRC("Remove"), TTRC("Deletes the selected package."), &PackageManagerPlugin::_remove_pressed },
		{ TTRC("Extensions..."), TTRC("Downloadable extensions, such as platform SDK bindings."), &PackageManagerPlugin::_extensions_pressed },
		{ TTRC("Restore Missing"), TTRC("Installs the packages of packages.json that are not in the project yet."), &PackageManagerPlugin::_restore_pressed },
	};
	for (const auto &e : entries) {
		Button *b = memnew(Button);
		b->set_text(TTR(e.text));
		b->set_tooltip_text(TTR(e.tooltip));
		b->connect(SceneStringName(pressed), callable_mp(this, e.method));
		buttons->add_child(b);
	}

	tree = memnew(Tree);
	tree->set_columns(4);
	tree->set_column_titles_visible(true);
	tree->set_column_title(0, TTR("Package"));
	tree->set_column_title(1, TTR("Version"));
	tree->set_column_title(2, TTR("Source"));
	tree->set_column_title(3, TTR("Status"));
	tree->set_column_expand(0, true);
	tree->set_column_expand(1, false);
	tree->set_column_expand(2, false);
	tree->set_column_expand(3, false);
	tree->set_column_custom_minimum_width(1, 90 * EDSCALE);
	tree->set_column_custom_minimum_width(2, 80 * EDSCALE);
	tree->set_column_custom_minimum_width(3, 90 * EDSCALE);
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(tree);

	status = memnew(Label);
	status->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	status->set_custom_minimum_size(Size2(0, 40) * EDSCALE);
	vb->add_child(status);

	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);

	git_dialog = memnew(ConfirmationDialog);
	git_dialog->set_title(TTR("Add Package from Git URL"));
	git_dialog->set_ok_button_text(TTR("Install"));
	VBoxContainer *gvb = memnew(VBoxContainer);
	git_dialog->add_child(gvb);
	gvb->add_child(memnew(Label(TTR("Git address (https://..., git@..., or a local path):"))));
	git_url = memnew(LineEdit);
	git_url->set_custom_minimum_size(Size2(420, 0) * EDSCALE);
	gvb->add_child(git_url);
	gvb->add_child(memnew(Label(TTR("Branch or tag (optional):"))));
	git_ref = memnew(LineEdit);
	gvb->add_child(git_ref);
	git_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_git_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(git_dialog);

	folder_dialog = memnew(EditorFileDialog);
	folder_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	folder_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	folder_dialog->set_title(TTR("Select Package Folder"));
	folder_dialog->connect("dir_selected", callable_mp(this, &PackageManagerPlugin::_folder_selected));
	EditorNode::get_singleton()->get_gui_base()->add_child(folder_dialog);

	remove_dialog = memnew(ConfirmationDialog);
	remove_dialog->set_title(TTR("Remove Package"));
	remove_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_remove_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(remove_dialog);

	extensions_dialog = memnew(ExtensionCatalogDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(extensions_dialog);

	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "godot_noa/packages/keep_in_git"), false);
	GLOBAL_DEF(PropertyInfo(Variant::STRING, "godot_noa/project/editor_version"), "");

	share_dialog = memnew(ConfirmationDialog);
	share_dialog->set_title(TTR("Share Project"));
	share_dialog->set_ok_button_text(TTR("Choose File..."));
	VBoxContainer *svb = memnew(VBoxContainer);
	share_dialog->add_child(svb);
	share_summary = memnew(Label);
	share_summary->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	share_summary->set_custom_minimum_size(Size2(480, 0) * EDSCALE);
	svb->add_child(share_summary);
	share_packages = memnew(CheckBox);
	share_packages->set_text(TTR("Include packages (works without internet)"));
	share_packages->set_tooltip_text(TTR("Packs the packages the package manager installed. Packages whose license does not allow passing them on are never packed."));
	share_packages->connect(SceneStringName(toggled), callable_mp(this, &PackageManagerPlugin::_share_update_summary).unbind(1));
	svb->add_child(share_packages);
	share_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_share_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(share_dialog);

	share_file_dialog = memnew(EditorFileDialog);
	share_file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	share_file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	share_file_dialog->add_filter("*.zip", TTR("ZIP archive"));
	share_file_dialog->connect("file_selected", callable_mp(this, &PackageManagerPlugin::_share_file_selected));
	EditorNode::get_singleton()->get_gui_base()->add_child(share_file_dialog);

	version_dialog = memnew(ConfirmationDialog);
	version_dialog->set_title(TTR("Project from a newer version"));
	version_dialog->set_ok_button_text(TTR("Open anyway"));
	version_dialog->set_cancel_button_text(TTR("Close editor"));
	version_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_version_confirmed));
	version_dialog->connect("canceled", callable_mp(this, &PackageManagerPlugin::_version_quit));
	EditorNode::get_singleton()->get_gui_base()->add_child(version_dialog);

	restore_dialog = memnew(ConfirmationDialog);
	restore_dialog->set_title(TTR("Load missing packages?"));
	restore_dialog->set_ok_button_text(TTR("Load all"));
	restore_dialog->set_cancel_button_text(TTR("Not now"));
	restore_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_restore_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(restore_dialog);

	restorer = memnew(PackageRestorer);
	restorer->connect("finished", callable_mp(this, &PackageManagerPlugin::_restore_finished));
	add_child(restorer);

	callable_mp(this, &PackageManagerPlugin::_version_check).call_deferred();
	callable_mp(this, &PackageManagerPlugin::_startup_check).call_deferred();

	add_tool_menu_item(TTRC("Share Project..."), callable_mp(this, &PackageManagerPlugin::_share_open));
	add_tool_menu_item(TTRC("Package Manager..."), callable_mp(this, &PackageManagerPlugin::_open));
}

PackageManagerPlugin::~PackageManagerPlugin() {
	remove_tool_menu_item(TTRC("Package Manager..."));
}

#endif // TOOLS_ENABLED
