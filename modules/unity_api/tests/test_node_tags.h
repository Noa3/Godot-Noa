/**************************************************************************/
/*  test_node_tags.h                                                      */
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

#include "../node_tags.h"

#include "scene/main/node.h"
#include "scene/main/window.h"

#include "tests/test_macros.h"

namespace TestNodeTags {

TEST_CASE("[SceneTree][NodeTags] set, compare and replace tags") {
	Node *node = memnew(Node);
	SceneTree::get_singleton()->get_root()->add_child(node);

	CHECK(NodeTags::get_tag(node) == "Untagged");
	CHECK(NodeTags::compare_tag(node, "Untagged"));

	NodeTags::set_tag(node, "Player");
	CHECK(NodeTags::get_tag(node) == "Player");
	CHECK(NodeTags::compare_tag(node, "Player"));
	CHECK(NodeTags::find_with_tag(SceneTree::get_singleton(), "Player") == node);
	CHECK(NodeTags::find_all_with_tag(SceneTree::get_singleton(), "Player").size() == 1);

	NodeTags::set_tag(node, "Enemy");
	CHECK_FALSE(NodeTags::compare_tag(node, "Player"));
	CHECK(NodeTags::compare_tag(node, "Enemy"));

	NodeTags::set_tag(node, "Untagged");
	CHECK(NodeTags::get_tag(node) == "Untagged");

	memdelete(node);
}

} // namespace TestNodeTags
