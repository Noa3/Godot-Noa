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

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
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

	restore_dialog = memnew(ConfirmationDialog);
	restore_dialog->set_title(TTR("Load missing packages?"));
	restore_dialog->set_ok_button_text(TTR("Load all"));
	restore_dialog->set_cancel_button_text(TTR("Not now"));
	restore_dialog->connect(SceneStringName(confirmed), callable_mp(this, &PackageManagerPlugin::_restore_confirmed));
	EditorNode::get_singleton()->get_gui_base()->add_child(restore_dialog);

	restorer = memnew(PackageRestorer);
	restorer->connect("finished", callable_mp(this, &PackageManagerPlugin::_restore_finished));
	add_child(restorer);

	callable_mp(this, &PackageManagerPlugin::_startup_check).call_deferred();

	add_tool_menu_item(TTRC("Package Manager..."), callable_mp(this, &PackageManagerPlugin::_open));
}

PackageManagerPlugin::~PackageManagerPlugin() {
	remove_tool_menu_item(TTRC("Package Manager..."));
}

#endif // TOOLS_ENABLED
