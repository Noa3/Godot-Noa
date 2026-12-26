/**************************************************************************/
/*  node_header_plugin.cpp                                                */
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

#include "node_header_plugin.h"

#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/node.h"
#include "scene/main/timer.h"

class NodeHeader : public HBoxContainer {
	GDCLASS(NodeHeader, HBoxContainer);

	Node *node = nullptr;
	LineEdit *name_edit = nullptr;
	MenuButton *tag_button = nullptr;
	Vector<StringName> tag_names;

	void _name_submitted(const String &p_text) {
		const String new_name = p_text.validate_node_name();
		if (new_name.is_empty() || StringName(new_name) == node->get_name()) {
			name_edit->set_text(node->get_name());
			return;
		}
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(TTR("Rename Node"), UndoRedo::MERGE_DISABLE, node);
		ur->add_do_property(node, "name", new_name);
		ur->add_undo_property(node, "name", node->get_name());
		ur->commit_action();
	}

	void _refresh_deferred() {
		callable_mp(this, &NodeHeader::_refresh).call_deferred();
	}

	void _refresh() {
		if (!node || !name_edit) {
			return;
		}
		if (!name_edit->has_focus() && name_edit->get_text() != String(node->get_name())) {
			name_edit->set_text(node->get_name());
		}
		_update_tag_text();
	}

	void _name_focus_exited() {
		_name_submitted(name_edit->get_text());
	}

	void _update_tag_text() {
		List<Node::GroupInfo> groups;
		node->get_groups(&groups);
		String text;
		for (const Node::GroupInfo &g : groups) {
			if (!g.persistent || String(g.name).begins_with("_")) {
				continue;
			}
			text += (text.is_empty() ? "" : ", ") + String(g.name);
		}
		tag_button->set_text(text.is_empty() ? TTR("Untagged") : text);
	}

	void _tag_about_to_popup() {
		PopupMenu *popup = tag_button->get_popup();
		popup->clear();
		tag_names.clear();
		HashSet<StringName> seen;
		for (const KeyValue<StringName, String> &kv : ProjectSettings::get_singleton()->get_global_groups_list()) {
			seen.insert(kv.key);
		}
		List<Node::GroupInfo> groups;
		node->get_groups(&groups);
		for (const Node::GroupInfo &g : groups) {
			if (g.persistent && !String(g.name).begins_with("_")) {
				seen.insert(g.name);
			}
		}
		for (const StringName &n : seen) {
			tag_names.push_back(n);
		}
		tag_names.sort_custom<StringName::AlphCompare>();
		for (int i = 0; i < tag_names.size(); i++) {
			popup->add_check_item(tag_names[i], i);
			popup->set_item_checked(i, node->is_in_group(tag_names[i]));
		}
		if (tag_names.is_empty()) {
			popup->add_item(TTR("No tags yet. Create groups in the Node dock."), 0);
			popup->set_item_disabled(0, true);
		}
	}

	void _tag_selected(int p_id) {
		if (p_id < 0 || p_id >= tag_names.size()) {
			return;
		}
		const StringName tag = tag_names[p_id];
		const bool in_group = node->is_in_group(tag);
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(in_group ? TTR("Remove Tag") : TTR("Add Tag"), UndoRedo::MERGE_DISABLE, node);
		if (in_group) {
			ur->add_do_method(node, "remove_from_group", tag);
			ur->add_undo_method(node, "add_to_group", tag, true);
		} else {
			ur->add_do_method(node, "add_to_group", tag, true);
			ur->add_undo_method(node, "remove_from_group", tag);
		}
		ur->add_do_method(this, "_update_tag_text");
		ur->add_undo_method(this, "_update_tag_text");
		ur->commit_action();
	}

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("_update_tag_text"), &NodeHeader::_update_tag_text);
	}

public:
	NodeHeader(Node *p_node) {
		node = p_node;
		Label *name_label = memnew(Label(TTR("Name")));
		add_child(name_label);

		name_edit = memnew(LineEdit);
		name_edit->set_h_size_flags(SIZE_EXPAND_FILL);
		name_edit->set_text(node->get_name());
		name_edit->connect("text_submitted", callable_mp(this, &NodeHeader::_name_submitted));
		name_edit->connect("focus_exited", callable_mp(this, &NodeHeader::_name_focus_exited));
		add_child(name_edit);

		Label *tag_label = memnew(Label(TTR("Tag")));
		add_child(tag_label);

		tag_button = memnew(MenuButton);
		tag_button->set_flat(false);
		tag_button->set_custom_minimum_size(Size2(90, 0) * EDSCALE);
		tag_button->set_tooltip_text(TTR("Tags are the persistent groups of this node."));
		tag_button->connect("about_to_popup", callable_mp(this, &NodeHeader::_tag_about_to_popup));
		tag_button->get_popup()->connect("id_pressed", callable_mp(this, &NodeHeader::_tag_selected));
		add_child(tag_button);
		_update_tag_text();

		// Follow renames and group changes that happen elsewhere (Hierarchy, Groups dock, undo and redo).
		node->connect("renamed", callable_mp(this, &NodeHeader::_refresh));
		// Groups have no change signal and not every change goes through the undo manager (scripts, the Groups
		// dock, plugins), so also look again from time to time while the header is shown.
		Timer *poll = memnew(Timer);
		poll->set_wait_time(0.3);
		poll->set_autostart(true);
		poll->connect("timeout", callable_mp(this, &NodeHeader::_refresh));
		add_child(poll);
		// version_changed arrives before the methods of the action have run, so look again afterwards.
		EditorUndoRedoManager::get_singleton()->connect("version_changed", callable_mp(this, &NodeHeader::_refresh_deferred));
		EditorUndoRedoManager::get_singleton()->connect("history_changed", callable_mp(this, &NodeHeader::_refresh_deferred));
	}
};

void NodeHeaderInspectorPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(NodeHeader);
}

bool NodeHeaderInspectorPlugin::can_handle(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	return node && (node->get_owner() != nullptr || node == EditorNode::get_singleton()->get_edited_scene());
}

void NodeHeaderInspectorPlugin::parse_begin(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	if (node) {
		add_custom_control(memnew(NodeHeader(node)));
	}
}
