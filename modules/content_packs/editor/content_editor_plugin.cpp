/**************************************************************************/
/*  content_editor_plugin.cpp                                             */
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

#include "content_editor_plugin.h"

#include "content_analyzer.h"
#include "content_unity_import.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/dialogs.h"
#include "scene/gui/text_edit.h"

void ContentPacksEditorPlugin::_edit_groups() {
	const String path = ContentGroups::get_default_path();
	Ref<ContentGroups> groups;
	if (FileAccess::exists(path)) {
		groups = ResourceLoader::load(path, "ContentGroups");
	}
	if (groups.is_null()) {
		// A first group to start from: drag folders into its entries.
		groups.instantiate();
		Ref<ContentGroup> group;
		group.instantiate();
		group->set_group_name("levels");
		group->set_delivery(ContentGroup::DELIVERY_REMOTE_PACK);
		TypedArray<ContentGroup> list;
		list.push_back(group);
		groups->set_groups(list);
		if (ResourceSaver::save(groups, path) != OK) {
			EditorNode::get_singleton()->show_warning(vformat(TTR("Could not save %s."), path));
			return;
		}
		if (EditorFileSystem::get_singleton()) {
			EditorFileSystem::get_singleton()->update_file(path);
		}
		groups = ResourceLoader::load(path, "ContentGroups", ResourceFormatLoader::CACHE_MODE_REPLACE);
	}
	EditorInterface::get_singleton()->edit_resource(groups);
}

void ContentPacksEditorPlugin::_import_unity() {
	if (!ContentUnityImport::has_addressables()) {
		report_text->set_text(TTR("This project has no Unity Addressables setup (Assets/AddressableAssetsData/AssetGroups is missing). Open a Unity project in this editor first."));
		report_dialog->popup_centered(Size2(700, 450) * EDSCALE);
		return;
	}
	// Never overwrite groups the developer already made: the import goes next to them then.
	String path = ContentGroups::get_default_path();
	if (FileAccess::exists(path)) {
		path = path.get_basename() + "_from_unity.tres";
	}
	const Dictionary result = ContentUnityImport::import_addressables(path, true);
	String text = String(result["report"]);
	if (bool(result["ok"])) {
		text = vformat(TTR("Saved %s with %d groups and %d entries."), String(result["saved_path"]), int(result["groups"]), int(result["entries"])) + "\n\n" + text;
		if (EditorFileSystem::get_singleton()) {
			EditorFileSystem::get_singleton()->update_file(path);
		}
	}
	report_dialog->set_title(TTR("Content Packs: Import Unity Addressables"));
	report_text->set_text(text);
	report_dialog->popup_centered(Size2(700, 450) * EDSCALE);
}

void ContentPacksEditorPlugin::_analyze() {
	report_dialog->set_title(TTR("Content Packs: Analyze"));
	Ref<ContentGroups> groups = ContentGroups::load_default();
	if (groups.is_null()) {
		report_text->set_text(vformat(TTR("There is no content groups file yet. Use \"Content Packs: Edit Groups\" to make %s."), ContentGroups::get_default_path()));
		report_dialog->popup_centered(Size2(700, 450) * EDSCALE);
		return;
	}
	ContentAnalyzer::Options options;
	options.platform_name = "Windows";
	options.local_supported = true;
	const ContentAnalyzer::Result result = ContentAnalyzer::analyze(groups, options);
	report_text->set_text(ContentAnalyzer::make_report(result));
	report_dialog->popup_centered(Size2(700, 450) * EDSCALE);
}

// Called (after the export that made new keys): says where they are and offers a copy.
void ContentPacksEditorPlugin::_keys_created(const String &p_dir) {
	keys_dir = p_dir;
	keys_dialog->set_text(vformat(TTR("New signing keys for Content Packs were made in:\n%s\n\nGames you publish with these keys only accept content that is signed by them. If the files are lost, you cannot update those games any more.\n\nSave a copy now? Keep the backup key (the file ending in _backup.pem) in a different place than the main key."), p_dir));
	keys_dialog->popup_centered();
}

void ContentPacksEditorPlugin::_save_key_copy() {
	keys_dir = ContentExportPlugin::get_default_key_dir();
	if (!DirAccess::dir_exists_absolute(keys_dir)) {
		EditorNode::get_singleton()->show_warning(TTR("There are no signing keys for this project yet. They are made at the first export that has Remote or Local Pack groups."));
		return;
	}
	_choose_key_copy_target();
}

void ContentPacksEditorPlugin::_choose_key_copy_target() {
	keys_target_dialog->popup_file_dialog();
}

void ContentPacksEditorPlugin::_key_copy_target_selected(const String &p_dir) {
	Ref<DirAccess> src = DirAccess::open(keys_dir);
	if (src.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Could not read %s."), keys_dir));
		return;
	}
	int copied = 0;
	for (const String &f : src->get_files()) {
		if (f.get_extension() == "pem") {
			if (DirAccess::copy_absolute(keys_dir.path_join(f), p_dir.path_join(f)) == OK) {
				copied++;
			}
		}
	}
	if (copied == 0) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("No key could be copied to %s."), p_dir));
	} else {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Copied %d key file(s) to %s. Keep them private."), copied, p_dir));
	}
}

ContentPacksEditorPlugin::ContentPacksEditorPlugin() {
	export_plugin.instantiate();
	add_export_plugin(export_plugin);

	keys_dialog = memnew(ConfirmationDialog);
	keys_dialog->set_title(TTR("Content Packs: Signing Keys"));
	keys_dialog->set_ok_button_text(TTR("Save a Copy..."));
	keys_dialog->set_cancel_button_text(TTR("Later"));
	keys_dialog->connect(SceneStringName(confirmed), callable_mp(this, &ContentPacksEditorPlugin::_choose_key_copy_target));
	EditorNode::get_singleton()->get_gui_base()->add_child(keys_dialog);

	keys_target_dialog = memnew(EditorFileDialog);
	keys_target_dialog->set_title(TTR("Save the key copy in this folder"));
	keys_target_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_DIR);
	keys_target_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	keys_target_dialog->connect("dir_selected", callable_mp(this, &ContentPacksEditorPlugin::_key_copy_target_selected));
	EditorNode::get_singleton()->get_gui_base()->add_child(keys_target_dialog);

	ContentExportPlugin::keys_created_callback = callable_mp(this, &ContentPacksEditorPlugin::_keys_created);

	report_dialog = memnew(AcceptDialog);
	report_dialog->set_title(TTR("Content Packs: Analyze"));
	report_text = memnew(TextEdit);
	report_text->set_editable(false);
	report_text->set_custom_minimum_size(Size2(640, 380) * EDSCALE);
	report_dialog->add_child(report_text);
	EditorNode::get_singleton()->get_gui_base()->add_child(report_dialog);

	add_tool_menu_item(TTRC("Content Packs: Edit Groups"), callable_mp(this, &ContentPacksEditorPlugin::_edit_groups));
	add_tool_menu_item(TTRC("Content Packs: Analyze"), callable_mp(this, &ContentPacksEditorPlugin::_analyze));
	add_tool_menu_item(TTRC("Content Packs: Import Unity Addressables"), callable_mp(this, &ContentPacksEditorPlugin::_import_unity));
	add_tool_menu_item(TTRC("Content Packs: Save Key Copy"), callable_mp(this, &ContentPacksEditorPlugin::_save_key_copy));
}

ContentPacksEditorPlugin::~ContentPacksEditorPlugin() {
	ContentExportPlugin::keys_created_callback = Callable();
	remove_export_plugin(export_plugin);
	remove_tool_menu_item(TTRC("Content Packs: Import Unity Addressables"));
	remove_tool_menu_item(TTRC("Content Packs: Save Key Copy"));
	remove_tool_menu_item(TTRC("Content Packs: Edit Groups"));
	remove_tool_menu_item(TTRC("Content Packs: Analyze"));
}
