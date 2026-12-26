/**************************************************************************/
/*  test_navigation_agent_types.h                                         */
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

#ifndef NAVIGATION_3D_DISABLED

#include "../navigation_agent_types.h"
#include "../navigation_areas.h"
#include "../navigation_mover_3d.h"
#include "../navigation_surface_3d.h"

#include "core/config/project_settings.h"
#include "scene/3d/node_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "scene/resources/navigation_mesh.h"
#include "tests/test_macros.h"

namespace TestNavigationAgentTypes {

TEST_CASE("[SceneTree][NavigationAgentTypes] types come from the project settings") {
	NavigationAgentTypes::TypeSettings type;
	CHECK(NavigationAgentTypes::find_type("Humanoid", type));
	CHECK(type.radius == doctest::Approx(0.5));
	CHECK(type.height == doctest::Approx(2.0));
	CHECK_FALSE(NavigationAgentTypes::find_type("", type));
	CHECK_FALSE(NavigationAgentTypes::find_type("Dragon", type));

	ProjectSettings::get_singleton()->set_setting("navigation/agent_types/type_2/name", "Dragon");
	ProjectSettings::get_singleton()->set_setting("navigation/agent_types/type_2/radius", 3.0);
	CHECK(NavigationAgentTypes::find_type("Dragon", type));
	CHECK(type.radius == doctest::Approx(3.0));
	CHECK(NavigationAgentTypes::get_type_names().has("Dragon"));
	ProjectSettings::get_singleton()->set_setting("navigation/agent_types/type_2/name", "");
	ProjectSettings::get_singleton()->set_setting("navigation/agent_types/type_2/radius", 0.5);
	CHECK_FALSE(NavigationAgentTypes::find_type("Dragon", type));
}

TEST_CASE("[SceneTree][NavigationAgentTypes] one map per type and world") {
	Ref<World3D> world;
	world.instantiate();
	const RID default_map = world->get_navigation_map();

	CHECK(NavigationAgentTypes::get_map(world.ptr(), "") == default_map);
	CHECK(NavigationAgentTypes::get_map(world.ptr(), "Unknown") == default_map);

	const RID humanoid = NavigationAgentTypes::get_map(world.ptr(), "Humanoid");
	CHECK(humanoid.is_valid());
	CHECK(humanoid != default_map);
	CHECK(NavigationAgentTypes::get_map(world.ptr(), "Humanoid") == humanoid);

	Ref<World3D> other;
	other.instantiate();
	CHECK(NavigationAgentTypes::get_map(other.ptr(), "Humanoid") != humanoid);

	// The test server is gone before the module shuts down, so clean up here.
	NavigationAgentTypes::free_all_maps();
}

TEST_CASE("[SceneTree][NavigationSurface3D] agent type sets the mesh size and the map") {
	NavigationSurface3D *surface = memnew(NavigationSurface3D);
	Ref<NavigationMesh> mesh;
	mesh.instantiate();
	surface->set_navigation_mesh(mesh);
	SceneTree::get_singleton()->get_root()->add_child(surface);

	CHECK(surface->get_navigation_map() == surface->get_world_3d()->get_navigation_map());

	surface->set_agent_type("Humanoid");
	CHECK(mesh->get_agent_radius() == doctest::Approx(0.5));
	CHECK(mesh->get_agent_height() == doctest::Approx(2.0));
	CHECK(mesh->get_agent_max_climb() == doctest::Approx(0.75));
	CHECK(mesh->get_agent_max_slope() == doctest::Approx(45.0));
	CHECK(surface->get_navigation_map() != surface->get_world_3d()->get_navigation_map());
	CHECK(surface->get_navigation_map() == NavigationAgentTypes::get_map(surface->get_world_3d().ptr(), "Humanoid"));

	// Back to the default map.
	surface->set_agent_type("");
	CHECK(surface->get_navigation_map() == surface->get_world_3d()->get_navigation_map());

	memdelete(surface);
	NavigationAgentTypes::free_all_maps();
}

TEST_CASE("[SceneTree][NavigationAreas] area cost, surface area and agent override") {
	CHECK(NavigationAreas::get_area_cost(3) == doctest::Approx(1.0));
	ProjectSettings::get_singleton()->set_setting("navigation/areas/layer_3/cost", 4.0);
	CHECK(NavigationAreas::get_area_cost(3) == doctest::Approx(4.0));

	NavigationSurface3D *surface = memnew(NavigationSurface3D);
	SceneTree::get_singleton()->get_root()->add_child(surface);
	CHECK(surface->get_navigation_layers() == 1u);
	CHECK(surface->get_travel_cost() == doctest::Approx(1.0));
	surface->set_area(3);
	CHECK(surface->get_navigation_layers() == 4u);
	CHECK(surface->get_travel_cost() == doctest::Approx(4.0));
	surface->set_area(0); // Leaves layers and cost as they are.
	CHECK(surface->get_navigation_layers() == 4u);
	memdelete(surface);

	Node3D *body = memnew(Node3D);
	NavigationMover3D *mover = memnew(NavigationMover3D);
	body->add_child(mover);
	SceneTree::get_singleton()->get_root()->add_child(body);
	CHECK(mover->get_navigation_layers() == 0xFFFFFFFFu);
	CHECK(mover->get_area_cost(3) == doctest::Approx(4.0));
	mover->set_area_cost(3, 10.0);
	CHECK(mover->get_area_cost(3) == doctest::Approx(10.0));
	CHECK(mover->get_layer_travel_cost(3) == doctest::Approx(10.0));
	mover->reset_area_cost(3);
	CHECK(mover->get_area_cost(3) == doctest::Approx(4.0));
	CHECK(mover->get_layer_travel_cost(3) < 0.0);
	memdelete(body);

	ProjectSettings::get_singleton()->set_setting("navigation/areas/layer_3/cost", 1.0);
}

} // namespace TestNavigationAgentTypes

#endif // NAVIGATION_3D_DISABLED
