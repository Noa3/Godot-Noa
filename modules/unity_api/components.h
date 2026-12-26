/**************************************************************************/
/*  components.h                                                          */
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
#include "core/variant/typed_array.h"

class Node;

// GetComponent-style queries. A "game object" is a node, and its components are the node itself
// and its direct child nodes. A type is a class name (String) or a Script.
class Components : public Object {
	GDCLASS(Components, Object);

protected:
	static void _bind_methods();

public:
	static bool matches(const Node *p_node, const Variant &p_type);

	static Node *get_component(Node *p_node, const Variant &p_type);
	static TypedArray<Node> get_components(Node *p_node, const Variant &p_type);
	static Node *get_component_in_children(Node *p_node, const Variant &p_type);
	static TypedArray<Node> get_components_in_children(Node *p_node, const Variant &p_type);
	static Node *get_component_in_parent(Node *p_node, const Variant &p_type);
	static Node *add_component(Node *p_node, const Variant &p_type);
};
