/**************************************************************************/
/*  hierarchy_create_menu.cpp                                             */
/**************************************************************************/

#include "hierarchy_create_menu.h"

#include "scene/main/scene_tree.h"

#include "core/object/callable_mp.h"
#include "editor/editor_node.h"
#include "editor/themes/editor_scale.h"

void HierarchyCreateMenu::_bind_methods() {
	ADD_SIGNAL(MethodInfo("node_type_selected", PropertyInfo(Variant::STRING, "type")));
	ADD_SIGNAL(MethodInfo("other_node_selected"));
}

void HierarchyCreateMenu::_id_pressed(int p_id) {
	if (p_id == OTHER_NODE_ID) {
		emit_signal(SNAME("other_node_selected"));
	} else if (p_id < entry_classes.size()) {
		emit_signal(SNAME("node_type_selected"), entry_classes[p_id]);
	}
}

void HierarchyCreateMenu::_add_category(const String &p_name, const Vector<Entry> &p_entries) {
	PopupMenu *sub = memnew(PopupMenu);
	sub->set_name(p_name);
	for (const Entry &e : p_entries) {
		const int id = entry_classes.size();
		entry_classes.push_back(e.class_name);
		sub->add_item(e.label, id);
		sub->set_item_metadata(-1, e.class_name);
	}
	sub->connect(SceneStringName(id_pressed), callable_mp(this, &HierarchyCreateMenu::_id_pressed));
	add_child(sub);
	submenus.push_back(sub);
	add_submenu_item(p_name, p_name);
}

void HierarchyCreateMenu::_update_icons() {
	for (PopupMenu *sub : submenus) {
		for (int i = 0; i < sub->get_item_count(); i++) {
			const String cls = sub->get_item_metadata(i);
			sub->set_item_icon(i, EditorNode::get_singleton()->get_class_icon(cls));
		}
	}
}

void HierarchyCreateMenu::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_POST_ENTER_TREE: {
			_build();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			_update_icons();
		} break;
	}
}

void HierarchyCreateMenu::_build() {
	// Items are added once the menu is in the tree, so that fonts and theme are available.
	if (built) {
		return;
	}
	built = true;
	connect(SceneStringName(id_pressed), callable_mp(this, &HierarchyCreateMenu::_id_pressed));
	_add_category(TTR("Create Empty"), { { "Node", "Node" }, { "Node 3D", "Node3D" }, { "Node 2D", "Node2D" } });
	_add_category(TTR("3D Object"), { { "Mesh Instance", "MeshInstance3D" }, { "Static Body", "StaticBody3D" }, { "Character Body", "CharacterBody3D" }, { "Rigid Body", "RigidBody3D" }, { "Area", "Area3D" }, { "Collision Shape", "CollisionShape3D" }, { "Sprite", "Sprite3D" } });
	_add_category(TTR("2D Object"), { { "Sprite", "Sprite2D" }, { "Animated Sprite", "AnimatedSprite2D" }, { "Tile Map Layer", "TileMapLayer" }, { "Static Body", "StaticBody2D" }, { "Character Body", "CharacterBody2D" }, { "Rigid Body", "RigidBody2D" }, { "Area", "Area2D" }, { "Collision Shape", "CollisionShape2D" } });
	_add_category(TTR("Effects"), { { "Particles 3D", "GPUParticles3D" }, { "Particles 2D", "GPUParticles2D" }, { "Fog Volume", "FogVolume" }, { "World Environment", "WorldEnvironment" } });
	_add_category(TTR("Light"), { { "Directional Light", "DirectionalLight3D" }, { "Omni Light", "OmniLight3D" }, { "Spot Light", "SpotLight3D" }, { "Point Light 2D", "PointLight2D" }, { "Directional Light 2D", "DirectionalLight2D" } });
	_add_category(TTR("Audio"), { { "Audio Source", "AudioStreamPlayer" }, { "Audio Source 2D", "AudioStreamPlayer2D" }, { "Audio Source 3D", "AudioStreamPlayer3D" }, { "Audio Listener", "AudioListener3D" } });
	_add_category(TTR("UI"), { { "Control", "Control" }, { "Panel", "Panel" }, { "Label", "Label" }, { "Button", "Button" }, { "Texture Rect", "TextureRect" }, { "Color Rect", "ColorRect" }, { "Line Edit", "LineEdit" }, { "Vertical Box", "VBoxContainer" }, { "Horizontal Box", "HBoxContainer" }, { "Canvas Layer", "CanvasLayer" } });
	_add_category(TTR("Camera"), { { "Camera 3D", "Camera3D" }, { "Camera 2D", "Camera2D" } });
	add_separator();
	add_item(TTR("Other Node..."), OTHER_NODE_ID);
	_update_icons();
}

HierarchyCreateMenu::HierarchyCreateMenu() {
}
