/**************************************************************************/
/*  test_components.h                                                     */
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

#include "../components.h"

#include "scene/2d/node_2d.h"
#include "scene/main/node.h"
#include "tests/test_macros.h"

namespace TestComponents {

TEST_CASE("[Components] queries on node, children and parents") {
	Node *root = memnew(Node);
	Node2D *player = memnew(Node2D);
	Node *timer = memnew(Node);
	Node2D *sprite = memnew(Node2D);
	root->add_child(player);
	player->add_child(timer);
	player->add_child(sprite);
	Node *deep = memnew(Node);
	sprite->add_child(deep);

	CHECK(Components::get_component(player, "Node2D") == player);
	CHECK(Components::get_component(root, "Node2D") == player);
	CHECK(Components::get_component(deep, "Node2D") == nullptr); // Neither itself nor a child.
	CHECK(Components::get_component(root, "Node") == root);
	CHECK(Components::get_components(player, "Node2D").size() == 2);
	CHECK(Components::get_component_in_children(root, "Node2D") == player);
	CHECK(Components::get_components_in_children(root, "Node2D").size() == 2);
	CHECK(Components::get_component_in_parent(deep, "Node2D") == sprite);
	CHECK(Components::get_component_in_parent(deep, "Control") == nullptr);

	memdelete(root);
}

TEST_CASE("[Components] add_component creates a child") {
	Node *root = memnew(Node);
	Node *added = Components::add_component(root, "Node2D");
	REQUIRE(added != nullptr);
	CHECK(added->get_parent() == root);
	CHECK(added->is_class("Node2D"));
	ERR_PRINT_OFF;
	CHECK(Components::add_component(root, "NotAClass") == nullptr);
	ERR_PRINT_ON;
	memdelete(root);
}

} // namespace TestComponents
