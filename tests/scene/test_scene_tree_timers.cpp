/**************************************************************************/
/*  test_scene_tree_timers.cpp                                            */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_scene_tree_timers)

#include "core/object/callable_mp.h"
#include "core/object/object.h"
#include "scene/main/scene_tree.h"

namespace TestSceneTreeTimers {

class TimerCounter : public Object {
public:
	int timeouts = 0;
	int nested_runs = 0;

	void on_timeout_nested() {
		timeouts++;
		if (nested_runs < 3) {
			// Like a progress dialog that runs the main loop inside a handler.
			nested_runs++;
			SceneTree::get_singleton()->process(0.1);
		}
	}
};

TEST_CASE("[SceneTree] A timer handler that runs the main loop again") {
	SceneTree *tree = SceneTree::get_singleton();
	REQUIRE(tree != nullptr);

	TimerCounter counter;
	Ref<SceneTreeTimer> timer = tree->create_timer(0.0);
	timer->connect("timeout", callable_mp(&counter, &TimerCounter::on_timeout_nested));

	ERR_PRINT_OFF;
	tree->process(0.1);
	ERR_PRINT_ON;

	// The timeout is sent once, not again by the loop inside the handler.
	CHECK_EQ(counter.timeouts, 1);
}

} // namespace TestSceneTreeTimers
