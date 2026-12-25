/**************************************************************************/
/*  editor_hidden_nodes.cpp                                               */
/**************************************************************************/

#include "editor_hidden_nodes.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "editor/editor_node.h"
#include "editor/editor_undo_redo_manager.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/canvas_item.h"
#include "scene/main/scene_tree.h"
#include "servers/rendering/rendering_server.h"

EditorHiddenNodes *EditorHiddenNodes::singleton = nullptr;

void EditorHiddenNodes::_bind_methods() {
	ADD_SIGNAL(MethodInfo("hidden_changed"));
}

bool EditorHiddenNodes::_is_in_isolation(Node *p_node) const {
	// A node stays visible when it is isolated, below an isolated node, or above one.
	for (const ObjectID &id : isolated) {
		Node *iso = Object::cast_to<Node>(ObjectDB::get_instance(id));
		if (!iso) {
			continue;
		}
		if (p_node == iso || iso->is_ancestor_of(p_node) || p_node->is_ancestor_of(iso)) {
			return true;
		}
	}
	return false;
}

void EditorHiddenNodes::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		EditorNode::get_singleton()->connect("scene_changed", callable_mp(this, &EditorHiddenNodes::queue_refresh));
		// Changing the layers of a hidden node would make it show up again, so re-apply after every edit.
		EditorUndoRedoManager::get_singleton()->connect("version_changed", callable_mp(this, &EditorHiddenNodes::_version_changed));
	}
}

bool EditorHiddenNodes::_isolating_here() const {
	Node *root = EditorNode::get_singleton()->get_edited_scene();
	return is_isolating() && root && root->get_instance_id() == isolation_root;
}

bool EditorHiddenNodes::is_hidden(Node *p_node) const {
	return p_node && hidden.has(p_node->get_instance_id());
}

bool EditorHiddenNodes::is_effectively_hidden(Node *p_node) const {
	if (!p_node) {
		return false;
	}
	if (_isolating_here() && !_is_in_isolation(p_node)) {
		return true;
	}
	Node *n = p_node;
	while (n) {
		if (hidden.has(n->get_instance_id())) {
			return true;
		}
		n = n->get_parent();
	}
	return false;
}

void EditorHiddenNodes::_apply_node(Node *p_node, bool p_parent_hidden) {
	bool h = p_parent_hidden || hidden.has(p_node->get_instance_id());
	bool iso_hidden = _isolating_here() && !_is_in_isolation(p_node);
	// Isolation only hides geometry, so lights and cameras keep the scene lit.
	if (iso_hidden && !Object::cast_to<GeometryInstance3D>(p_node) && !Object::cast_to<CanvasItem>(p_node)) {
		iso_hidden = false;
	}
	bool eff = h || iso_hidden;

	if (VisualInstance3D *vi = Object::cast_to<VisualInstance3D>(p_node)) {
		if (vi->get_instance().is_valid()) {
			RS::get_singleton()->instance_set_layer_mask(vi->get_instance(), eff ? 0 : vi->get_layer_mask());
		}
	} else if (CanvasItem *ci = Object::cast_to<CanvasItem>(p_node)) {
		if (ci->get_canvas_item().is_valid()) {
			RS::get_singleton()->canvas_item_set_visibility_layer(ci->get_canvas_item(), eff ? 0 : ci->get_visibility_layer());
		}
	}

	for (int i = 0; i < p_node->get_child_count(); i++) {
		_apply_node(p_node->get_child(i), h);
	}
}

void EditorHiddenNodes::_refresh() {
	refresh_queued = false;
	// Forget nodes that no longer exist.
	Vector<ObjectID> gone;
	for (const ObjectID &id : hidden) {
		if (!ObjectDB::get_instance(id)) {
			gone.push_back(id);
		}
	}
	for (const ObjectID &id : gone) {
		hidden.erase(id);
	}
	for (const ObjectID &id : isolated) {
		if (!ObjectDB::get_instance(id)) {
			isolated.clear();
			break;
		}
	}
	if (isolated.is_empty()) {
		isolation_root = ObjectID();
	}

	Node *root = EditorNode::get_singleton()->get_edited_scene();
	if (root) {
		_apply_node(root, false);
	}
}

void EditorHiddenNodes::queue_refresh() {
	if (refresh_queued) {
		return;
	}
	refresh_queued = true;
	callable_mp(this, &EditorHiddenNodes::_refresh).call_deferred();
}

void EditorHiddenNodes::_node_added(Node *p_node) {
	// New nodes below a hidden node, or created during isolation, must follow the state.
	if (!hidden.is_empty() || is_isolating()) {
		queue_refresh();
	}
}

void EditorHiddenNodes::_version_changed() {
	if (!hidden.is_empty() || is_isolating()) {
		queue_refresh();
	}
}

void EditorHiddenNodes::_changed() {
	_refresh();
	emit_signal(SNAME("hidden_changed"));
}

void EditorHiddenNodes::set_hidden(Node *p_node, bool p_hidden) {
	ERR_FAIL_NULL(p_node);
	if (p_hidden) {
		hidden.insert(p_node->get_instance_id());
	} else {
		hidden.erase(p_node->get_instance_id());
	}
	_changed();
}

void EditorHiddenNodes::toggle_hidden(const List<Node *> &p_nodes) {
	if (p_nodes.is_empty()) {
		return;
	}
	// If any selected node is visible, hide all of them. Otherwise show all.
	bool any_visible = false;
	for (Node *n : p_nodes) {
		if (!is_hidden(n)) {
			any_visible = true;
			break;
		}
	}
	for (Node *n : p_nodes) {
		if (any_visible) {
			hidden.insert(n->get_instance_id());
		} else {
			hidden.erase(n->get_instance_id());
		}
	}
	_changed();
}

void EditorHiddenNodes::isolate(const List<Node *> &p_nodes) {
	if (is_isolating()) {
		isolated.clear();
		isolation_root = ObjectID();
	} else {
		if (p_nodes.is_empty()) {
			return;
		}
		for (Node *n : p_nodes) {
			isolated.insert(n->get_instance_id());
		}
		Node *root = EditorNode::get_singleton()->get_edited_scene();
		isolation_root = root ? root->get_instance_id() : ObjectID();
	}
	_changed();
}

void EditorHiddenNodes::show_all() {
	hidden.clear();
	isolated.clear();
	isolation_root = ObjectID();
	_changed();
}

EditorHiddenNodes::EditorHiddenNodes() {
	singleton = this;
	SceneTree *st = Object::cast_to<SceneTree>(OS::get_singleton()->get_main_loop());
	if (st) {
		st->connect(SNAME("node_added"), callable_mp(this, &EditorHiddenNodes::_node_added));
	}
}

EditorHiddenNodes::~EditorHiddenNodes() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
