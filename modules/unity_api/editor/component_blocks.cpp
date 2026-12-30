/**************************************************************************/
/*  component_blocks.cpp                                                  */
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

#include "component_blocks.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "editor/docks/scene_tree_dock.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/inspector/editor_inspector.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/menu_button.h"
#include "scene/gui/panel_container.h"
#include "scene/gui/popup_menu.h"
#include "scene/main/node.h"

namespace {

HashSet<ObjectID> expanded_blocks;

enum BlockMenu {
	MENU_SELECT,
	MENU_MOVE_UP,
	MENU_MOVE_DOWN,
	MENU_REMOVE,
};

void rebuild_inspector() {
	EditorInspector *inspector = EditorInterface::get_singleton()->get_inspector();
	if (inspector) {
		callable_mp(inspector, &EditorInspector::update_tree).call_deferred();
	}
}

bool is_active(const Node *p_node) {
	bool valid = false;
	Variant v = p_node->get("visible", &valid);
	if (valid && v.get_type() == Variant::BOOL) {
		return v;
	}
	return p_node->get_process_mode() != Node::PROCESS_MODE_DISABLED;
}

String block_title(const Node *p_node) {
	String type = p_node->get_class();
	Ref<Script> script = p_node->get_script();
	if (script.is_valid()) {
		if (script->get_global_name() != StringName()) {
			type = script->get_global_name();
		} else if (!script->get_path().is_empty()) {
			type = script->get_path().get_file();
		}
	}
	return p_node->get_name() == StringName(type) ? type : vformat("%s (%s)", p_node->get_name(), type);
}

} // namespace

// One component block of the panel.
class ComponentBlock : public VBoxContainer {
	GDCLASS(ComponentBlock, VBoxContainer);

	Node *component = nullptr;
	Button *fold_button = nullptr;
	PanelContainer *body = nullptr;
	PanelContainer *header_panel = nullptr;
	Label *title_label = nullptr;
	EditorInspector *sub_inspector = nullptr;

	void _fold_toggled(bool p_expanded) {
		body->set_visible(p_expanded);
		if (p_expanded) {
			expanded_blocks.insert(component->get_instance_id());
			if (sub_inspector->get_edited_object() != component) {
				sub_inspector->edit(component);
			}
		} else {
			expanded_blocks.erase(component->get_instance_id());
		}
	}

	void _active_toggled(bool p_on) {
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		ur->create_action(p_on ? TTR("Activate Component") : TTR("Deactivate Component"), UndoRedo::MERGE_DISABLE, component);
		bool valid = false;
		Variant v = component->get("visible", &valid);
		if (valid && v.get_type() == Variant::BOOL) {
			ur->add_do_property(component, "visible", p_on);
			ur->add_undo_property(component, "visible", !p_on);
		} else {
			ur->add_do_property(component, "process_mode", p_on ? Node::PROCESS_MODE_INHERIT : Node::PROCESS_MODE_DISABLED);
			ur->add_undo_property(component, "process_mode", component->get_process_mode());
		}
		ur->commit_action();
	}

	void _menu_option(int p_option) {
		Node *parent = component->get_parent();
		if (!parent) {
			return;
		}
		EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
		const int index = component->get_index();
		switch (p_option) {
			case MENU_SELECT: {
				EditorNode::get_singleton()->push_item(component);
			} break;
			case MENU_MOVE_UP:
			case MENU_MOVE_DOWN: {
				const int target = index + (p_option == MENU_MOVE_UP ? -1 : 1);
				if (target < 0 || target >= parent->get_child_count()) {
					return;
				}
				ur->create_action(TTR("Move Component"), UndoRedo::MERGE_DISABLE, parent);
				ur->add_do_method(parent, "move_child", component, target);
				ur->add_undo_method(parent, "move_child", component, index);
				ur->commit_action();
			} break;
			case MENU_REMOVE: {
				ur->create_action(TTR("Remove Component"), UndoRedo::MERGE_DISABLE, parent);
				ur->add_do_method(parent, "remove_child", component);
				ur->add_undo_method(parent, "add_child", component, true);
				ur->add_undo_method(parent, "move_child", component, index);
				// Restore the owner of the component and of everything below it that the scene owns,
				// the same way deleting a node in the Scene dock does.
				if (component->get_owner()) {
					List<Node *> owned;
					component->get_owned_by(component->get_owner(), &owned);
					Array owners;
					for (Node *n : owned) {
						owners.push_back(n);
					}
					ur->add_undo_method(SceneTreeDock::get_singleton(), "_set_owners", component->get_owner(), owners);
				}
				ur->add_undo_reference(component);
				ur->commit_action();
			} break;
		}
	}

protected:
	void _notification(int p_what) {
		if (p_what == NOTIFICATION_THEME_CHANGED || p_what == NOTIFICATION_ENTER_TREE) {
			header_panel->add_theme_style_override(SceneStringName(panel), get_theme_stylebox(SNAME("bg"), SNAME("EditorInspectorCategory")));
			title_label->add_theme_font_override(SceneStringName(font), get_theme_font(SNAME("bold"), EditorStringName(EditorFonts)));
			title_label->add_theme_font_size_override(SceneStringName(font_size), get_theme_font_size(SNAME("bold_size"), EditorStringName(EditorFonts)));
		}
	}

public:
	ComponentBlock(Node *p_component, int p_index, int p_count) {
		component = p_component;

		// The header looks like the header of a class block of the Inspector.
		header_panel = memnew(PanelContainer);
		add_child(header_panel);
		HBoxContainer *header = memnew(HBoxContainer);
		header_panel->add_child(header);

		fold_button = memnew(Button);
		fold_button->set_flat(true);
		fold_button->set_toggle_mode(true);
		fold_button->set_text(String::utf8("▸"));
		fold_button->set_tooltip_text(TTR("Show or hide the properties of this component."));
		header->add_child(fold_button);

		CheckBox *active = memnew(CheckBox);
		active->set_pressed_no_signal(is_active(component));
		active->set_tooltip_text(TTR("Active"));
		active->connect(SceneStringName(toggled), callable_mp(this, &ComponentBlock::_active_toggled));
		header->add_child(active);

		Label *title = memnew(Label);
		const String full_title = block_title(component);
		title->set_text(full_title);
		title->set_tooltip_text(full_title);
		title->set_mouse_filter(Control::MOUSE_FILTER_PASS);
		title_label = title;
		title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		title->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
		header->add_child(title);

		MenuButton *menu = memnew(MenuButton);
		menu->set_text(String::utf8("⋮"));
		menu->set_flat(true);
		PopupMenu *popup = menu->get_popup();
		popup->add_item(TTR("Select"), MENU_SELECT);
		popup->add_item(TTR("Move Up"), MENU_MOVE_UP);
		popup->add_item(TTR("Move Down"), MENU_MOVE_DOWN);
		popup->add_separator();
		popup->add_item(TTR("Remove Component"), MENU_REMOVE);
		popup->set_item_disabled(popup->get_item_index(MENU_MOVE_UP), p_index == 0);
		popup->set_item_disabled(popup->get_item_index(MENU_MOVE_DOWN), p_index == p_count - 1);
		popup->connect(SceneStringName(id_pressed), callable_mp(this, &ComponentBlock::_menu_option));
		header->add_child(menu);

		body = memnew(PanelContainer);
		body->set_visible(false);
		add_child(body);

		sub_inspector = memnew(EditorInspector);
		sub_inspector->set_vertical_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
		sub_inspector->set_show_categories(true, true);
		sub_inspector->set_use_doc_hints(true);
		sub_inspector->set_use_folding(true);
		sub_inspector->set_draw_focus_border(false);
		body->add_child(sub_inspector);

		fold_button->connect(SceneStringName(toggled), callable_mp(this, &ComponentBlock::_fold_toggled));
		if (expanded_blocks.has(component->get_instance_id())) {
			fold_button->set_pressed_no_signal(true);
			_fold_toggled(true);
		}
	}
};

// Header plus all blocks.
class ComponentPanel : public VBoxContainer {
	GDCLASS(ComponentPanel, VBoxContainer);

	void _children_changed() {
		rebuild_inspector();
	}

public:
	ComponentPanel(Node *p_host) {
		// Rebuild the blocks when children are added, removed or reordered (also via undo/redo).
		// The receiver is this panel, so the connection ends when the panel is freed.
		p_host->connect("child_order_changed", callable_mp(this, &ComponentPanel::_children_changed), CONNECT_ONE_SHOT | CONNECT_DEFERRED);

		Label *header = memnew(Label);
		header->set_text(vformat(TTR("Components (%d)"), p_host->get_child_count(false)));
		add_child(header);
		for (int i = 0; i < p_host->get_child_count(false); i++) {
			add_child(memnew(ComponentBlock(p_host->get_child(i), i, p_host->get_child_count(false))));
		}
	}
};

void ComponentBlocksPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(ComponentBlock);
	GDREGISTER_ABSTRACT_CLASS(ComponentPanel);
}

bool ComponentBlocksInspectorPlugin::can_handle(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	// Only nodes of the edited scene, and only if they have children to show.
	return node && node->get_child_count(false) > 0 && (node->get_owner() != nullptr || node == EditorNode::get_singleton()->get_edited_scene());
}

void ComponentBlocksInspectorPlugin::parse_end(Object *p_object) {
	Node *node = Object::cast_to<Node>(p_object);
	if (node) {
		ComponentPanel *panel = memnew(ComponentPanel(node));
		panel->set_meta(SNAME("_unity_component_panel"), true); // Placed after the Transform block and never folded away.
		add_custom_control(panel);
	}
}

ComponentBlocksPlugin::ComponentBlocksPlugin() {
	inspector_plugin.instantiate();
	add_inspector_plugin(inspector_plugin);
}

ComponentBlocksPlugin::~ComponentBlocksPlugin() {
	remove_inspector_plugin(inspector_plugin);
}

#endif // TOOLS_ENABLED
