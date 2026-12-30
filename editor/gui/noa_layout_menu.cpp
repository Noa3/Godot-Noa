/**************************************************************************/
/*  noa_layout_menu.cpp                                                   */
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

#include "noa_layout_menu.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/object/callable_mp.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/gui/editor_toaster.h"
#include "editor/settings/editor_settings.h"
#include "editor/settings/unity_layout_presets.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/popup_menu.h"

static String _preset_display_name(int p_preset) {
	return String(UnityLayoutPresets::get_preset_name(p_preset)).trim_prefix("Unity: ");
}

void NoaLayoutMenu::set_layout_name(const String &p_name) {
	layout_name = p_name;
	set_text(layout_name == "Default" ? TTR("Default") : layout_name);
	EditorSettings::get_singleton()->set_project_metadata("noa_ui", "layout_name", layout_name);
}

void NoaLayoutMenu::_rebuild_menu() {
	PopupMenu *pm = get_popup();
	pm->clear();
	user_layouts.clear();

	pm->add_radio_check_item(TTR("Default"), ID_DEFAULT);
	pm->set_item_checked(-1, layout_name == "Default");
	pm->add_separator();
	for (int i = 0; i < UnityLayoutPresets::PRESET_MAX; i++) {
		pm->add_radio_check_item(_preset_display_name(i), ID_PRESET_FIRST + i);
		pm->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_DISABLED);
		pm->set_item_checked(-1, layout_name == _preset_display_name(i));
	}

	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(EditorSettings::get_singleton()->get_editor_layouts_config()) == OK) {
		for (const String &section : config->get_sections()) {
			if (section != "Default" && !section.contains_char('/')) {
				user_layouts.push_back(section);
			}
		}
	}
	if (!user_layouts.is_empty()) {
		pm->add_separator();
		for (int i = 0; i < user_layouts.size(); i++) {
			pm->add_radio_check_item(user_layouts[i], ID_USER_FIRST + i);
			pm->set_item_auto_translate_mode(-1, AUTO_TRANSLATE_MODE_DISABLED);
			pm->set_item_checked(-1, layout_name == user_layouts[i]);
		}
	}

	pm->add_separator();
	pm->add_item(TTR("Save Layout..."), ID_SAVE);
	pm->add_item(TTR("Delete Layout..."), ID_DELETE);
	pm->add_separator();
	pm->add_item(TTR("Load Layout from File..."), ID_LOAD_FILE);
	pm->add_item(TTR("Save Layout to File..."), ID_SAVE_FILE);
	pm->add_separator();
	pm->add_item(TTR("Reset All Layouts"), ID_RESET);
}

void NoaLayoutMenu::_id_pressed(int p_id) {
	switch (p_id) {
		case ID_DEFAULT: {
			editor->_layout_menu_option(EditorNode::LAYOUT_DEFAULT);
		} break;
		case ID_SAVE: {
			editor->_layout_menu_option(EditorNode::LAYOUT_SAVE);
		} break;
		case ID_DELETE: {
			editor->_layout_menu_option(EditorNode::LAYOUT_DELETE);
		} break;
		case ID_LOAD_FILE:
		case ID_SAVE_FILE: {
			file_dialog_saves = p_id == ID_SAVE_FILE;
			file_dialog->set_file_mode(file_dialog_saves ? EditorFileDialog::FILE_MODE_SAVE_FILE : EditorFileDialog::FILE_MODE_OPEN_FILE);
			file_dialog->set_title(file_dialog_saves ? TTR("Save Layout to File") : TTR("Load Layout from File"));
			file_dialog->set_current_file(file_dialog_saves ? layout_name + ".cfg" : String());
			file_dialog->popup_file_dialog();
		} break;
		case ID_RESET: {
			reset_dialog->popup_centered();
		} break;
		default: {
			if (p_id >= ID_PRESET_FIRST && p_id < ID_PRESET_FIRST + UnityLayoutPresets::PRESET_MAX) {
				editor->_layout_menu_option(EditorNode::LAYOUT_UNITY_PRESET_FIRST + (p_id - ID_PRESET_FIRST));
			} else if (p_id >= ID_USER_FIRST && p_id - ID_USER_FIRST < user_layouts.size()) {
				editor->_load_named_layout(user_layouts[p_id - ID_USER_FIRST]);
			}
		}
	}
}

void NoaLayoutMenu::_file_selected(const String &p_path) {
	if (file_dialog_saves) {
		Ref<ConfigFile> config;
		config.instantiate();
		EditorDockManager::get_singleton()->save_docks_to_config(config, "docks");
		if (config->save(p_path) != OK) {
			editor->show_warning(vformat(TTR("Could not write the layout file '%s'."), p_path));
			return;
		}
		EditorToaster::get_singleton()->popup_str(vformat(TTR("Layout saved to '%s'."), p_path), EditorToaster::SEVERITY_INFO);
		return;
	}
	Ref<ConfigFile> config;
	config.instantiate();
	if (config->load(p_path) != OK || !config->has_section("docks")) {
		editor->show_warning(vformat(TTR("'%s' is not a layout file."), p_path));
		return;
	}
	EditorDockManager::get_singleton()->load_docks_from_config(config, "docks");
	editor->_save_editor_layout();
	set_layout_name(p_path.get_file().get_basename());
}

void NoaLayoutMenu::_reset_confirmed() {
	DirAccess::remove_absolute(EditorSettings::get_singleton()->get_editor_layouts_config());
	editor->_update_layouts_menu();
	editor->_layout_menu_option(EditorNode::LAYOUT_DEFAULT);
}

void NoaLayoutMenu::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_THEME_CHANGED: {
			set_button_icon(get_editor_theme_icon(SNAME("GuiOptionArrow")));
			set_icon_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
		} break;
	}
}

NoaLayoutMenu::NoaLayoutMenu(EditorNode *p_editor) {
	editor = p_editor;
	set_flat(true);
	set_theme_type_variation("FlatMenuButton");
	set_tooltip_text(TTR("Layout: arrange the editor windows, save and load layouts."));
	set_accessibility_name(TTR("Layout"));
	set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	get_popup()->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);

	layout_name = EditorSettings::get_singleton()->get_project_metadata("noa_ui", "layout_name", "Default");
	set_text(layout_name == "Default" ? TTR("Default") : layout_name);

	get_popup()->connect("about_to_popup", callable_mp(this, &NoaLayoutMenu::_rebuild_menu));
	get_popup()->connect(SceneStringName(id_pressed), callable_mp(this, &NoaLayoutMenu::_id_pressed));

	file_dialog = memnew(EditorFileDialog);
	file_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	file_dialog->add_filter("*.cfg", TTR("Editor Layout"));
	file_dialog->connect("file_selected", callable_mp(this, &NoaLayoutMenu::_file_selected));
	add_child(file_dialog);

	reset_dialog = memnew(ConfirmationDialog);
	reset_dialog->set_title(TTR("Reset All Layouts"));
	reset_dialog->set_text(TTR("Delete all of your saved layouts and go back to the Default layout?\nThis cannot be undone."));
	reset_dialog->get_ok_button()->set_text(TTR("Reset"));
	reset_dialog->connect(SceneStringName(confirmed), callable_mp(this, &NoaLayoutMenu::_reset_confirmed));
	add_child(reset_dialog);
}
