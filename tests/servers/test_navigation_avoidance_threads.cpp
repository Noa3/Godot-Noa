/**************************************************************************/
/*  test_navigation_avoidance_threads.cpp                                 */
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

TEST_FORCE_LINK(test_navigation_avoidance_threads)

#include "modules/modules_enabled.gen.h" // For navigation 2D.

#ifdef MODULE_NAVIGATION_2D_ENABLED

#include "core/object/callable_mp.h"
#include "servers/navigation_2d/navigation_server_2d.h"

namespace TestNavigationAvoidanceThreads {

class VelocityCollector : public Object {
	GDCLASS(VelocityCollector, Object);

public:
	Vector2 velocity;
	void collect(Vector2 p_velocity) { velocity = p_velocity; }
};

// A dense crowd, so that every agent has neighbors that are updated while it is computing.
static Vector<Vector2> _run_crowd() {
	NavigationServer2D *server = NavigationServer2D::get_singleton();
	RID map = server->map_create();
	server->map_set_active(map, true);

	const int side = 24;
	Vector<RID> agents;
	Vector<VelocityCollector *> collectors;
	for (int i = 0; i < side * side; i++) {
		RID agent = server->agent_create();
		VelocityCollector *collector = memnew(VelocityCollector);
		server->agent_set_map(agent, map);
		server->agent_set_avoidance_enabled(agent, true);
		server->agent_set_radius(agent, 1.0);
		server->agent_set_position(agent, Vector2((i % side) * 1.5f, (i / side) * 1.5f));
		const float angle = float(i) * 0.7f;
		server->agent_set_velocity(agent, Vector2(Math::cos(angle), Math::sin(angle)) * 3.0f);
		server->agent_set_avoidance_callback(agent, callable_mp(collector, &VelocityCollector::collect));
		agents.push_back(agent);
		collectors.push_back(collector);
	}

	server->physics_process(0.1);

	Vector<Vector2> result;
	for (VelocityCollector *collector : collectors) {
		result.push_back(collector->velocity);
	}
	for (int i = 0; i < agents.size(); i++) {
		server->free_rid(agents[i]);
		memdelete(collectors[i]);
	}
	server->free_rid(map);
	return result;
}

TEST_SUITE("[Navigation2D]") {
	TEST_CASE("[NavigationServer2D] Threaded avoidance gives the same result on every run") {
		const Vector<Vector2> first = _run_crowd();
		bool all_equal = true;
		for (int run = 0; run < 8; run++) {
			if (_run_crowd() != first) {
				all_equal = false;
			}
		}
		// Agents must all read the state from before the step, not the half updated state of a neighbor.
		CHECK_MESSAGE(all_equal, "the safe velocities differ between runs");
	}
}

} // namespace TestNavigationAvoidanceThreads

#endif // MODULE_NAVIGATION_2D_ENABLED
