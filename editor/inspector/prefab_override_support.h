/**************************************************************************/
/*  prefab_override_support.h                                           */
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

#pragma once

#include "core/object/object.h"
#include "core/variant/variant.h"

class Node;

// Godot-Noa: helpers for the Unity-style prefab override look in the Inspector.
// A property is a prefab override when the node comes from an instanced (or inherited) scene and its value differs from
// the value that scene gives it.
class PrefabOverrideSupport : public Object {
	GDCLASS(PrefabOverrideSupport, Object);

	static PrefabOverrideSupport *singleton;

protected:
	static void _bind_methods();

public:
	// True when p_object is a node inside a scene that is instanced or inherited by the edited scene.
	static bool is_prefab_node(Object *p_object);
	// True when "Apply to Prefab" can write p_property of p_node back into the source scene.
	static bool can_apply_to_prefab(Node *p_node, const StringName &p_property);
	// The scene file that defines p_node and the path of the node inside it ("." for the root of an instance), found for the
	// root of an instance as well as for its children (Editable Children). Empty path when there is none.
	static String get_source_scene(Node *p_node, NodePath &r_node_path);
	// Applies the current value of p_property of p_node to its source scene, as one undoable action.
	// Returns an error text, empty on success.
	static String apply_to_prefab(Node *p_node, const StringName &p_property);

	// Writes p_to into the node p_node_path of the source scene file p_path. Open instances that still showed p_from follow, except p_skip_node.
	void write_value(const String &p_path, const NodePath &p_node_path, const StringName &p_property, const Variant &p_from, const Variant &p_to, ObjectID p_skip_node);
};
