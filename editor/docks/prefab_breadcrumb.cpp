/**************************************************************************/
/*  prefab_breadcrumb.cpp                                                 */
/**************************************************************************/

#include "prefab_breadcrumb.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"

#include "modules/modules_enabled.gen.h" // For MODULE_UNITY_API_ENABLED.

#ifdef MODULE_UNITY_API_ENABLED
#include "modules/unity_api/editor/prefab_tools.h"
#endif

void PrefabBreadcrumb::remember_origin(const String &p_from, const String &p_opened) {
	if (p_from.is_empty() || p_opened.is_empty() || p_from == p_opened) {
		return;
	}
	origin_of[p_opened] = p_from;
}

Vector<String> PrefabBreadcrumb::_get_chain() const {
	Vector<String> chain;
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	if (!root || root->get_scene_file_path().is_empty()) {
		return chain;
	}
	String current = root->get_scene_file_path();
	chain.push_back(current);
	while (origin_of.has(current) && chain.size() < 16) {
		const String from = origin_of[current];
		if (chain.has(from)) {
			break;
		}
		chain.insert(0, from);
		current = from;
	}
	return chain;
}

void PrefabBreadcrumb::_open(const String &p_path) {
	EditorNode::get_singleton()->open_scene(p_path);
}

void PrefabBreadcrumb::_overrides_pressed() {
#ifdef MODULE_UNITY_API_ENABLED
	PrefabToolsPlugin::show_overrides_dialog();
#endif
}

void PrefabBreadcrumb::_back_pressed() {
	const Vector<String> chain = _get_chain();
	if (chain.size() >= 2) {
		_open(chain[chain.size() - 2]);
	}
}

void PrefabBreadcrumb::_update() {
	const Vector<String> chain = _get_chain();
	const bool has_path = chain.size() >= 2;
	back_button->set_visible(has_path);

	// The Overrides button is for an instance of another scene that is selected in the Hierarchy.
	bool instance_selected = false;
#ifdef MODULE_UNITY_API_ENABLED
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	const List<Node *> &selected = EditorNode::get_singleton()->get_editor_selection()->get_top_selected_node_list();
	instance_selected = root && selected.size() == 1 && selected.front()->get() != root && selected.front()->get()->is_instance();
#endif
	overrides_button->set_visible(instance_selected);
	set_visible(has_path || instance_selected);

	for (int i = path_box->get_child_count() - 1; i >= 0; i--) {
		Node *c = path_box->get_child(i);
		path_box->remove_child(c);
		c->queue_free();
	}
	if (!has_path) {
		return;
	}
	for (int i = 0; i < chain.size(); i++) {
		if (i > 0) {
			Label *sep = memnew(Label);
			sep->set_text(">");
			sep->set_modulate(Color(1, 1, 1, 0.6));
			path_box->add_child(sep);
		}
		Button *b = memnew(Button);
		b->set_theme_type_variation("FlatButton");
		b->set_text(chain[i].get_file().get_basename());
		b->set_tooltip_text(chain[i]);
		if (i == chain.size() - 1) {
			b->set_disabled(true); // The scene that is open now.
			b->add_theme_color_override("font_disabled_color", get_theme_color(SNAME("accent_color"), EditorStringName(Editor)));
		} else {
			b->connect(SceneStringName(pressed), callable_mp(this, &PrefabBreadcrumb::_open).bind(chain[i]));
		}
		path_box->add_child(b);
	}
}

void PrefabBreadcrumb::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			EditorNode::get_singleton()->connect("scene_changed", callable_mp(this, &PrefabBreadcrumb::_update));
			EditorNode::get_singleton()->get_editor_selection()->connect("selection_changed", callable_mp(this, &PrefabBreadcrumb::_update));
			_update();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			back_button->set_button_icon(get_editor_theme_icon(SNAME("Back")));
		} break;
	}
}

PrefabBreadcrumb::PrefabBreadcrumb() {
	back_button = memnew(Button);
	back_button->set_theme_type_variation("FlatButton");
	back_button->set_tooltip_text(TTRC("Back to the scene this prefab was opened from."));
	back_button->connect(SceneStringName(pressed), callable_mp(this, &PrefabBreadcrumb::_back_pressed));
	add_child(back_button);

	path_box = memnew(HBoxContainer);
	path_box->set_h_size_flags(SIZE_EXPAND_FILL);
	add_child(path_box);

	overrides_button = memnew(Button);
	overrides_button->set_text(TTR("Overrides"));
	overrides_button->set_tooltip_text(TTRC("Show what differs from the prefab in the selected instance. Apply or revert each change."));
	overrides_button->connect(SceneStringName(pressed), callable_mp(this, &PrefabBreadcrumb::_overrides_pressed));
	add_child(overrides_button);
	set_visible(false);
}
