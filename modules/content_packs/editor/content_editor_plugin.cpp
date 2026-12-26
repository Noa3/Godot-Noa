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

#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "core/object/callable_mp.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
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

void ContentPacksEditorPlugin::_analyze() {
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

ContentPacksEditorPlugin::ContentPacksEditorPlugin() {
	export_plugin.instantiate();
	add_export_plugin(export_plugin);

	report_dialog = memnew(AcceptDialog);
	report_dialog->set_title(TTR("Content Packs: Analyze"));
	report_text = memnew(TextEdit);
	report_text->set_editable(false);
	report_text->set_custom_minimum_size(Size2(640, 380) * EDSCALE);
	report_dialog->add_child(report_text);
	EditorNode::get_singleton()->get_gui_base()->add_child(report_dialog);

	add_tool_menu_item(TTRC("Content Packs: Edit Groups"), callable_mp(this, &ContentPacksEditorPlugin::_edit_groups));
	add_tool_menu_item(TTRC("Content Packs: Analyze"), callable_mp(this, &ContentPacksEditorPlugin::_analyze));
}

ContentPacksEditorPlugin::~ContentPacksEditorPlugin() {
	remove_export_plugin(export_plugin);
	remove_tool_menu_item(TTRC("Content Packs: Edit Groups"));
	remove_tool_menu_item(TTRC("Content Packs: Analyze"));
}
