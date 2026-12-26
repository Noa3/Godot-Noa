/**************************************************************************/
/*  components.cpp                                                        */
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

#include "components.h"

#include "core/object/class_db.h"
#include "core/object/script_language.h"
#include "scene/main/node.h"

bool Components::matches(const Node *p_node, const Variant &p_type) {
	if (p_type.get_type() == Variant::STRING || p_type.get_type() == Variant::STRING_NAME) {
		const StringName name = p_type;
		if (p_node->is_class(name)) {
			return true;
		}
		// Global class name of the attached script or one of its base scripts.
		Ref<Script> script = p_node->get_script();
		while (script.is_valid()) {
			if (script->get_global_name() == name) {
				return true;
			}
			script = script->get_base_script();
		}
		return false;
	}
	Ref<Script> wanted = p_type;
	if (wanted.is_valid()) {
		Ref<Script> script = p_node->get_script();
		return script.is_valid() && (script == wanted || script->inherits_script(wanted));
	}
	return false;
}

Node *Components::get_component(Node *p_node, const Variant &p_type) {
	ERR_FAIL_NULL_V(p_node, nullptr);
	if (matches(p_node, p_type)) {
		return p_node;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (matches(child, p_type)) {
			return child;
		}
	}
	return nullptr;
}

TypedArray<Node> Components::get_components(Node *p_node, const Variant &p_type) {
	TypedArray<Node> result;
	ERR_FAIL_NULL_V(p_node, result);
	if (matches(p_node, p_type)) {
		result.push_back(p_node);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Node *child = p_node->get_child(i);
		if (matches(child, p_type)) {
			result.push_back(child);
		}
	}
	return result;
}

static void _collect_in_children(Node *p_node, const Variant &p_type, TypedArray<Node> &r_result, bool p_first_only) {
	if (Components::matches(p_node, p_type)) {
		r_result.push_back(p_node);
		if (p_first_only) {
			return;
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect_in_children(p_node->get_child(i), p_type, r_result, p_first_only);
		if (p_first_only && !r_result.is_empty()) {
			return;
		}
	}
}

Node *Components::get_component_in_children(Node *p_node, const Variant &p_type) {
	ERR_FAIL_NULL_V(p_node, nullptr);
	TypedArray<Node> result;
	_collect_in_children(p_node, p_type, result, true);
	return result.is_empty() ? nullptr : Object::cast_to<Node>(result[0]);
}

TypedArray<Node> Components::get_components_in_children(Node *p_node, const Variant &p_type) {
	TypedArray<Node> result;
	ERR_FAIL_NULL_V(p_node, result);
	_collect_in_children(p_node, p_type, result, false);
	return result;
}

Node *Components::get_component_in_parent(Node *p_node, const Variant &p_type) {
	ERR_FAIL_NULL_V(p_node, nullptr);
	for (Node *n = p_node; n; n = n->get_parent()) {
		if (matches(n, p_type)) {
			return n;
		}
	}
	return nullptr;
}

Node *Components::add_component(Node *p_node, const Variant &p_type) {
	ERR_FAIL_NULL_V(p_node, nullptr);
	Node *component = nullptr;
	if (p_type.get_type() == Variant::STRING || p_type.get_type() == Variant::STRING_NAME) {
		const StringName name = p_type;
		ERR_FAIL_COND_V_MSG(!ClassDB::class_exists(name) || !ClassDB::is_parent_class(name, "Node") || !ClassDB::can_instantiate(name), nullptr, vformat("Cannot add a component of type \"%s\".", name));
		component = Object::cast_to<Node>(ClassDB::instantiate(name));
	} else {
		Ref<Script> script = p_type;
		ERR_FAIL_COND_V_MSG(script.is_null(), nullptr, "The component type must be a class name or a Script.");
		const StringName base = script->get_instance_base_type();
		ERR_FAIL_COND_V_MSG(base == StringName() || !ClassDB::is_parent_class(base, "Node"), nullptr, "The script does not extend Node.");
		component = Object::cast_to<Node>(ClassDB::instantiate(base));
		if (component) {
			component->set_script(script);
		}
	}
	ERR_FAIL_NULL_V(component, nullptr);
	p_node->add_child(component, true);
	if (p_node->get_owner()) {
		component->set_owner(p_node->get_owner());
	}
	return component;
}

void Components::_bind_methods() {
	ClassDB::bind_static_method("Components", D_METHOD("get_component", "node", "type"), &Components::get_component);
	ClassDB::bind_static_method("Components", D_METHOD("get_components", "node", "type"), &Components::get_components);
	ClassDB::bind_static_method("Components", D_METHOD("get_component_in_children", "node", "type"), &Components::get_component_in_children);
	ClassDB::bind_static_method("Components", D_METHOD("get_components_in_children", "node", "type"), &Components::get_components_in_children);
	ClassDB::bind_static_method("Components", D_METHOD("get_component_in_parent", "node", "type"), &Components::get_component_in_parent);
	ClassDB::bind_static_method("Components", D_METHOD("add_component", "node", "type"), &Components::add_component);
}
