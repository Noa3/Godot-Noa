/**************************************************************************/
/*  test_model_2d.h                                                       */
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

#include "../model_2d.h"

#include "core/object/message_queue.h"
#include "scene/2d/sprite_2d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "tests/test_macros.h"

namespace TestModel2D {

TEST_CASE("[Model2D] layout of a box without rotation") {
	Dictionary d = Model2D::compute_layout(AABB(Vector3(-0.5, -0.5, -0.5), Vector3(1, 1, 1)), Vector3(), 64, 2);
	CHECK(Vector2i(d["size"]) == Vector2i(68, 68));
	CHECK(Vector2(d["sprite_offset"]).is_equal_approx(Vector2()));
	const Vector3 cam = d["camera_position"];
	CHECK(cam.is_equal_approx(Vector3(0, 0, 1.5)));
	CHECK(float(d["camera_size"]) == doctest::Approx(68.0 / 64.0));
}

TEST_CASE("[Model2D] the model's origin stays at the node position") {
	// A figure standing on the origin: x 0..1, y 0..2.
	Dictionary d = Model2D::compute_layout(AABB(Vector3(0, 0, 0), Vector3(1, 2, 1)), Vector3(), 64, 0);
	CHECK(Vector2i(d["size"]) == Vector2i(64, 128));
	// The origin is the bottom-left of the image, so the sprite is moved up and to the right.
	CHECK(Vector2(d["sprite_offset"]).is_equal_approx(Vector2(32, -64)));
}

TEST_CASE("[Model2D] the size follows the view and is limited") {
	AABB box(Vector3(-1, -1, -1), Vector3(2, 2, 2));
	Vector2i front = Model2D::compute_layout(box, Vector3(), 32, 0)["size"];
	Vector2i iso = Model2D::compute_layout(box, Vector3(-35.264, 45, 0), 32, 0)["size"];
	CHECK(front == Vector2i(64, 64));
	// A cube seen from a corner is wider (about 2.83 units) than from the front.
	CHECK(iso.x > front.x);
	Vector2i huge = Model2D::compute_layout(AABB(Vector3(), Vector3(1000, 1000, 1000)), Vector3(), 1024, 0)["size"];
	CHECK(huge == Vector2i(4096, 4096));
}

TEST_CASE("[SceneTree][Model2D] a model gets an image, the update mode follows the setting") {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	MeshInstance3D *mi = memnew(MeshInstance3D);
	mi->set_mesh(mesh);
	Ref<PackedScene> scene;
	scene.instantiate();
	mi->set_name("Box");
	REQUIRE(scene->pack(mi) == OK);
	memdelete(mi);

	Model2D *node = memnew(Model2D);
	SceneTree::get_singleton()->get_root()->add_child(node);
	CHECK(node->get_image_size() == Vector2i());

	node->set_padding(0);
	node->set_camera_rotation(Vector3());
	node->set_pixels_per_unit(64);
	node->set_model(scene);
	MessageQueue::get_singleton()->flush();
	CHECK(node->get_image_size() == Vector2i(64, 64));
	CHECK(node->get_model_instance() != nullptr);
	CHECK(node->get_estimated_memory_bytes() == int64_t(64) * 64 * 8 * 4);

	SubViewport *vp = Object::cast_to<SubViewport>(node->get_child(0, true));
	REQUIRE(vp != nullptr);
	CHECK(vp->get_update_mode() == SubViewport::UPDATE_WHEN_PARENT_VISIBLE);
	node->set_update_mode(Model2D::UPDATE_ON_CHANGE);
	CHECK(vp->get_update_mode() == SubViewport::UPDATE_ONCE);
	node->set_update_mode(Model2D::UPDATE_ALWAYS);
	CHECK(vp->get_update_mode() == SubViewport::UPDATE_ALWAYS);

	// Removing the model frees the image and stops drawing.
	node->set_model(Ref<PackedScene>());
	MessageQueue::get_singleton()->flush();
	CHECK(node->get_image_size() == Vector2i());
	CHECK(vp->get_update_mode() == SubViewport::UPDATE_DISABLED);
	memdelete(node);
}

} // namespace TestModel2D
