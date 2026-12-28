/**************************************************************************/
/*  test_ui_list_view_limits.h                                            */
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

#include "../ui_list_view.h"

#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

using namespace UITK;

namespace TestUIListViewLimits {

TEST_CASE("[UIToolkit][SceneTree] ListView keeps the item height finite") {
	ListView *list = memnew(ListView);
	SceneTree::get_singleton()->get_root()->add_child(list);
	Array items;
	for (int i = 0; i < 3; i++) {
		items.push_back(vformat("item %d", i));
	}
	list->set_items_source(items);

	for (float height : { (float)Math::NaN, (float)Math::INF, (float)-Math::INF, 1e30f, 0.0f, -5.0f }) {
		list->set_fixed_item_height(height);
		CHECK(Math::is_finite(list->get_fixed_item_height()));
		CHECK(list->get_fixed_item_height() >= 1.0f);
		CHECK(list->get_fixed_item_height() <= ListView::MAX_ITEM_HEIGHT);
	}
	memdelete(list);
}

TEST_CASE("[UIToolkit][SceneTree] ListView with tiny rows does not toggle its scroll bar forever") {
	// The scroll bar adds to the minimum height of the list while it is visible. With rows of 1 px the list used to
	// need the bar, then grow, then not need it, and so on, queueing updates until the message queue overflowed.
	float heights[2];
	for (int variant = 0; variant < 2; variant++) {
		ListView *list = memnew(ListView);
		SceneTree::get_singleton()->get_root()->add_child(list);
		list->set_fixed_item_height(1.0f);
		Array items;
		for (int i = 0; i < (variant == 0 ? 2 : 1000); i++) {
			items.push_back("x");
		}
		list->set_items_source(items);
		for (int frame = 0; frame < 3; frame++) {
			SceneTree::get_singleton()->process(0);
		}
		heights[variant] = list->get_minimum_size().y;
		memdelete(list);
	}
	// The minimum height must not depend on whether the bar is currently shown.
	CHECK(heights[0] == heights[1]);
}

} // namespace TestUIListViewLimits
