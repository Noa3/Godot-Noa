/**************************************************************************/
/*  animator_parameters.cpp                                               */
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

#include "animator_parameters.h"

#include "../animators.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/themes/editor_scale.h"
#include "scene/animation/animation_tree.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/spin_box.h"

// Runtime values that the tree reports about itself; they are not parameters one sets.
static bool _is_runtime_value(const PropertyInfo &p_info) {
	if (p_info.type == Variant::OBJECT) {
		return true;
	}
	const String name = p_info.name.get_slice("/", p_info.name.get_slice_count("/") - 1);
	return name == "current_length" || name == "current_position" || name == "current_delta";
}

AnimationTree *AnimatorParametersPanel::_get_tree() const {
	return ObjectDB::get_instance<AnimationTree>(tree_id);
}

void AnimatorParametersPanel::_set_parameter(const String &p_path, const Variant &p_value) {
	AnimationTree *tree = _get_tree();
	if (!tree) {
		return;
	}
	const Variant old_value = tree->get(p_path);
	if (old_value == p_value) {
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Set Animator Parameter"), UndoRedo::MERGE_ENDS, tree);
	ur->add_do_property(tree, p_path, p_value);
	ur->add_undo_property(tree, p_path, old_value);
	ur->commit_action();
}

void AnimatorParametersPanel::_bool_toggled(bool p_pressed, const String &p_path) {
	_set_parameter(p_path, p_pressed);
}

void AnimatorParametersPanel::_number_changed(double p_value, const String &p_path, int p_type) {
	if (p_type == Variant::INT) {
		_set_parameter(p_path, (int64_t)p_value);
	} else {
		_set_parameter(p_path, p_value);
	}
}

void AnimatorParametersPanel::_trigger(const String &p_path) {
	AnimationTree *tree = _get_tree();
	if (tree) {
		Animators::set_trigger(tree, p_path.trim_prefix("parameters/"));
	}
}

void AnimatorParametersPanel::_search_changed(const String &p_text) {
	_rebuild();
}

String AnimatorParametersPanel::_make_signature() const {
	String sig = search->get_text().strip_edges().to_lower();
	AnimationTree *tree = _get_tree();
	if (!tree) {
		return sig;
	}
	List<PropertyInfo> props;
	tree->get_property_list(&props);
	for (const PropertyInfo &pi : props) {
		if (pi.name.begins_with("parameters/") && !_is_runtime_value(pi)) {
			sig += "|" + pi.name + ":" + itos(pi.type);
		}
	}
	return sig;
}

void AnimatorParametersPanel::_rebuild() {
	for (int i = rows->get_child_count() - 1; i >= 0; i--) {
		Node *c = rows->get_child(i);
		rows->remove_child(c);
		memdelete(c);
	}
	shown.clear();
	signature = _make_signature();
	AnimationTree *tree = _get_tree();
	if (!tree) {
		return;
	}

	const String filter = search->get_text().strip_edges().to_lower();
	List<PropertyInfo> props;
	tree->get_property_list(&props);
	String last_group;
	for (int pass = 0; pass < 2; pass++) {
		// Conditions first (pass 0), then every other parameter.
		for (const PropertyInfo &pi : props) {
			if (!pi.name.begins_with("parameters/") || _is_runtime_value(pi)) {
				continue;
			}
			const String name = pi.name.trim_prefix("parameters/");
			const bool is_condition = name.begins_with("conditions/");
			if (is_condition != (pass == 0)) {
				continue;
			}
			if (!filter.is_empty() && !name.to_lower().contains(filter)) {
				continue;
			}
			if (pass == 0 && last_group.is_empty()) {
				Label *header = memnew(Label);
				header->set_text(TTR("Conditions"));
				header->set_theme_type_variation("HeaderSmall");
				rows->add_child(header);
				last_group = "c";
			} else if (pass == 1 && last_group != "p") {
				Label *header = memnew(Label);
				header->set_text(TTR("Parameters"));
				header->set_theme_type_variation("HeaderSmall");
				rows->add_child(header);
				last_group = "p";
			}

			HBoxContainer *row = memnew(HBoxContainer);
			Label *label = memnew(Label);
			label->set_text(is_condition ? name.trim_prefix("conditions/") : name);
			label->set_tooltip_text(pi.name);
			label->set_mouse_filter(Control::MOUSE_FILTER_PASS);
			label->set_custom_minimum_size(Size2(240, 0) * EDSCALE);
			label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
			row->add_child(label);

			Row r;
			r.path = pi.name;
			r.type = pi.type;
			switch (pi.type) {
				case Variant::BOOL: {
					CheckBox *cb = memnew(CheckBox);
					cb->connect("toggled", callable_mp(this, &AnimatorParametersPanel::_bool_toggled).bind(pi.name));
					row->add_child(cb);
					r.control = cb;
					if (is_condition) {
						Button *trigger = memnew(Button);
						trigger->set_text(TTR("Trigger"));
						trigger->set_tooltip_text(TTR("Sets the condition for two frames, then resets it."));
						trigger->connect(SceneStringName(pressed), callable_mp(this, &AnimatorParametersPanel::_trigger).bind(pi.name));
						row->add_child(trigger);
					}
				} break;
				case Variant::INT:
				case Variant::FLOAT: {
					SpinBox *sb = memnew(SpinBox);
					sb->set_allow_greater(true);
					sb->set_allow_lesser(true);
					sb->set_min(-1e9);
					sb->set_max(1e9);
					sb->set_step(pi.type == Variant::INT ? 1.0 : 0.01);
					if (pi.hint == PROPERTY_HINT_RANGE) {
						const Vector<String> parts = pi.hint_string.split(",");
						if (parts.size() >= 2) {
							sb->set_min(parts[0].to_float());
							sb->set_max(parts[1].to_float());
						}
						if (parts.size() >= 3 && pi.type == Variant::FLOAT && parts[2].to_float() > 0.0) {
							sb->set_step(parts[2].to_float());
						}
					}
					sb->set_h_size_flags(Control::SIZE_EXPAND_FILL);
					sb->connect("value_changed", callable_mp(this, &AnimatorParametersPanel::_number_changed).bind(pi.name, (int)pi.type));
					row->add_child(sb);
					r.control = sb;
				} break;
				default: {
					Label *value = memnew(Label);
					row->add_child(value);
					r.control = value;
				} break;
			}
			shown.push_back(r);
			rows->add_child(row);
		}
	}
	_refresh_values();
}

void AnimatorParametersPanel::_refresh_values() {
	AnimationTree *tree = _get_tree();
	if (!tree) {
		return;
	}
	for (const Row &r : shown) {
		const Variant v = tree->get(r.path);
		if (CheckBox *cb = Object::cast_to<CheckBox>(r.control)) {
			cb->set_pressed_no_signal(v);
		} else if (SpinBox *sb = Object::cast_to<SpinBox>(r.control)) {
			if (!sb->get_line_edit()->has_focus()) {
				sb->set_value_no_signal(v);
			}
		} else if (Label *l = Object::cast_to<Label>(r.control)) {
			l->set_text(String(v));
		}
	}
}

void AnimatorParametersPanel::_notification(int p_what) {
	if (p_what == NOTIFICATION_PROCESS) {
		refresh_timer += get_process_delta_time();
		if (refresh_timer < 0.25) {
			return;
		}
		refresh_timer = 0.0;
		if (!_get_tree()) {
			if (!shown.is_empty()) {
				_rebuild();
			}
			return;
		}
		// The parameter list changes when states, transitions or nodes of the tree are edited.
		if (_make_signature() != signature) {
			_rebuild();
		} else {
			_refresh_values();
		}
	}
}

void AnimatorParametersPanel::edit(AnimationTree *p_tree) {
	tree_id = p_tree ? p_tree->get_instance_id() : ObjectID();
	_rebuild();
}

AnimatorParametersPanel::AnimatorParametersPanel() {
	set_name(TTRC("Animator Parameters"));
	set_icon_name("AnimationTree");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	search = memnew(LineEdit);
	search->set_placeholder(TTR("Search parameters"));
	search->set_clear_button_enabled(true);
	search->connect("text_changed", callable_mp(this, &AnimatorParametersPanel::_search_changed));
	vb->add_child(search);

	ScrollContainer *scroll = memnew(ScrollContainer);
	scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	vb->add_child(scroll);

	rows = memnew(VBoxContainer);
	rows->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	scroll->add_child(rows);
}

void AnimatorParametersPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(AnimatorParametersPanel);
}

void AnimatorParametersPlugin::edit(Object *p_object) {
	panel->edit(Object::cast_to<AnimationTree>(p_object));
}

bool AnimatorParametersPlugin::handles(Object *p_object) const {
	return Object::cast_to<AnimationTree>(p_object) != nullptr;
}

void AnimatorParametersPlugin::make_visible(bool p_visible) {
	if (p_visible) {
		panel->make_visible();
	} else {
		panel->close();
	}
	panel->set_process(p_visible);
}

AnimatorParametersPlugin::AnimatorParametersPlugin() {
	panel = memnew(AnimatorParametersPanel);
	panel->set_custom_minimum_size(Size2(0, 200) * EDSCALE);
	EditorDockManager::get_singleton()->add_dock(panel);
	panel->close();
}

#endif // TOOLS_ENABLED
