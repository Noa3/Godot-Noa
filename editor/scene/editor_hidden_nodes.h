/**************************************************************************/
/*  editor_hidden_nodes.h                                                 */
/**************************************************************************/

#pragma once

#include "core/templates/hash_set.h"
#include "scene/main/node.h"

// Editor-only visibility of nodes (Unity's Scene Visibility: H and Shift+H).
// Hiding only affects the 2D/3D viewports of the editor. The "visible" property of a node is never touched,
// and nothing is stored in the scene file. Children of a hidden node are hidden too.
class EditorHiddenNodes : public Node {
	GDCLASS(EditorHiddenNodes, Node);

	static EditorHiddenNodes *singleton;

	HashSet<ObjectID> hidden;
	HashSet<ObjectID> isolated; // Selection that stays visible while isolating.
	ObjectID isolation_root;
	bool refresh_queued = false;

	bool _isolating_here() const;
	bool _is_in_isolation(Node *p_node) const;
	void _apply_node(Node *p_node, bool p_parent_hidden);
	void _node_added(Node *p_node);
	void _version_changed();
	void _refresh();
	void _changed();

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	static EditorHiddenNodes *get_singleton() { return singleton; }

	bool is_hidden(Node *p_node) const; // The node itself was hidden with H.
	bool is_effectively_hidden(Node *p_node) const; // Hidden itself, through a parent or by isolation.
	bool is_isolating() const { return !isolated.is_empty(); }

	void toggle_hidden(const List<Node *> &p_nodes);
	void set_hidden(Node *p_node, bool p_hidden);
	void isolate(const List<Node *> &p_nodes); // Toggles: leaves isolation if it is active.
	void show_all();

	void queue_refresh();

	EditorHiddenNodes();
	~EditorHiddenNodes();
};
