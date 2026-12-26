/**************************************************************************/
/*  hierarchy_create_menu.h                                               */
/**************************************************************************/

#pragma once

#include "scene/gui/popup_menu.h"

// Godot-Noa: Unity-style "Create" menu for the Hierarchy: categories (Empty, 3D Object, 2D Object, Light, ...)
// with the most common node types. Emits "node_type_selected" with the class name, or "other_node_selected".
class HierarchyCreateMenu : public PopupMenu {
	GDCLASS(HierarchyCreateMenu, PopupMenu);

	static constexpr int OTHER_NODE_ID = 1000000;

	struct Entry {
		const char *label;
		const char *class_name;
	};

	Vector<PopupMenu *> submenus;
	Vector<String> entry_classes;

	bool built = false;
	void _build();
	void _id_pressed(int p_id);
	void _add_category(const String &p_name, const Vector<Entry> &p_entries);
	void _update_icons();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	HierarchyCreateMenu();
};
