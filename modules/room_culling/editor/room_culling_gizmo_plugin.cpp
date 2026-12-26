/**************************************************************************/
/*  room_culling_gizmo_plugin.cpp                                         */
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

#include "room_culling_gizmo_plugin.h"

#include "../portal_3d.h"
#include "../room_3d.h"

#include "core/math/geometry_3d.h"
#include "editor/editor_undo_redo_manager.h"
#include "editor/scene/3d/node_3d_editor_plugin.h"
#include "editor/settings/editor_settings.h"
#include "scene/resources/3d/primitive_meshes.h"

// Moves a handle along one local axis of the node and returns the distance from the center, snapped when snapping is on.
static real_t _axis_handle_distance(Node3D *p_node, const Vector3 &p_axis, Camera3D *p_camera, const Point2 &p_point) {
	const Transform3D gi = p_node->get_global_transform().affine_inverse();
	const Vector3 ray_from = gi.xform(p_camera->project_ray_origin(p_point));
	const Vector3 ray_to = ray_from + gi.basis.xform(p_camera->project_ray_normal(p_point)) * 4096;
	Vector3 ra, rb;
	Geometry3D::get_closest_points_between_segments(p_axis * -4096, p_axis * 4096, ray_from, ray_to, ra, rb);
	real_t d = ra.dot(p_axis);
	if (Node3DEditor::get_singleton()->is_snap_enabled()) {
		d = Math::snapped(d, Node3DEditor::get_singleton()->get_translate_snap());
	}
	return MAX(d, 0.005);
}

// Rooms.

RoomGizmoPlugin::RoomGizmoPlugin() {
	create_material("room_material", Color(0.3, 0.7, 1.0));
	create_material("room_solid_material", Color(0.3, 0.7, 1.0, 0.08));
	create_handle_material("handles");
}

bool RoomGizmoPlugin::has_gizmo(Node3D *p_spatial) {
	return Object::cast_to<Room3D>(p_spatial) != nullptr;
}

String RoomGizmoPlugin::get_gizmo_name() const {
	return "Room3D";
}

int RoomGizmoPlugin::get_priority() const {
	return -1;
}

String RoomGizmoPlugin::get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return p_id == 0 ? TTR("Size X") : (p_id == 1 ? TTR("Size Y") : TTR("Size Z"));
}

Variant RoomGizmoPlugin::get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return Object::cast_to<Room3D>(p_gizmo->get_node_3d())->get_size();
}

void RoomGizmoPlugin::set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	Room3D *room = Object::cast_to<Room3D>(p_gizmo->get_node_3d());
	Vector3 axis;
	axis[p_id] = 1.0;
	Vector3 size = room->get_size();
	size[p_id] = _axis_handle_distance(room, axis, p_camera, p_point) * 2.0;
	room->set_size(size);
}

void RoomGizmoPlugin::commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	Room3D *room = Object::cast_to<Room3D>(p_gizmo->get_node_3d());
	if (p_cancel) {
		room->set_size(p_restore);
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Room Size"));
	ur->add_do_method(room, "set_size", room->get_size());
	ur->add_undo_method(room, "set_size", p_restore);
	ur->commit_action();
}

void RoomGizmoPlugin::redraw(EditorNode3DGizmo *p_gizmo) {
	p_gizmo->clear();
	Room3D *room = Object::cast_to<Room3D>(p_gizmo->get_node_3d());

	const Vector3 h = room->get_size() * 0.5;
	const AABB aabb(-h, h * 2.0);

	Vector<Vector3> lines;
	for (int i = 0; i < 12; i++) {
		Vector3 a, b;
		aabb.get_edge(i, a, b);
		lines.push_back(a);
		lines.push_back(b);
	}
	p_gizmo->add_lines(lines, get_material("room_material", p_gizmo));
	p_gizmo->add_collision_segments(lines);

	Ref<BoxMesh> box;
	box.instantiate();
	box->set_size(room->get_size());
	p_gizmo->add_mesh(box, get_material("room_solid_material", p_gizmo));

	Vector<Vector3> handles;
	handles.push_back(Vector3(h.x, 0, 0));
	handles.push_back(Vector3(0, h.y, 0));
	handles.push_back(Vector3(0, 0, h.z));
	p_gizmo->add_handles(handles, get_material("handles", p_gizmo));
}

// Portals.

PortalGizmoPlugin::PortalGizmoPlugin() {
	create_material("portal_open_material", Color(0.3, 1.0, 0.4));
	create_material("portal_closed_material", Color(1.0, 0.3, 0.3));
	create_material("portal_open_solid_material", Color(0.3, 1.0, 0.4, 0.15));
	create_material("portal_closed_solid_material", Color(1.0, 0.3, 0.3, 0.15));
	create_handle_material("handles");
}

bool PortalGizmoPlugin::has_gizmo(Node3D *p_spatial) {
	return Object::cast_to<Portal3D>(p_spatial) != nullptr;
}

String PortalGizmoPlugin::get_gizmo_name() const {
	return "Portal3D";
}

int PortalGizmoPlugin::get_priority() const {
	return -1;
}

String PortalGizmoPlugin::get_handle_name(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return p_id == 0 ? TTR("Width") : TTR("Height");
}

Variant PortalGizmoPlugin::get_handle_value(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary) const {
	return Object::cast_to<Portal3D>(p_gizmo->get_node_3d())->get_size();
}

void PortalGizmoPlugin::set_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, Camera3D *p_camera, const Point2 &p_point) {
	Portal3D *portal = Object::cast_to<Portal3D>(p_gizmo->get_node_3d());
	Vector3 axis;
	axis[p_id] = 1.0;
	Vector2 size = portal->get_size();
	size[p_id] = _axis_handle_distance(portal, axis, p_camera, p_point) * 2.0;
	portal->set_size(size);
}

void PortalGizmoPlugin::commit_handle(const EditorNode3DGizmo *p_gizmo, int p_id, bool p_secondary, const Variant &p_restore, bool p_cancel) {
	Portal3D *portal = Object::cast_to<Portal3D>(p_gizmo->get_node_3d());
	if (p_cancel) {
		portal->set_size(p_restore);
		return;
	}
	EditorUndoRedoManager *ur = EditorUndoRedoManager::get_singleton();
	ur->create_action(TTR("Change Portal Size"));
	ur->add_do_method(portal, "set_size", portal->get_size());
	ur->add_undo_method(portal, "set_size", p_restore);
	ur->commit_action();
}

void PortalGizmoPlugin::redraw(EditorNode3DGizmo *p_gizmo) {
	p_gizmo->clear();
	Portal3D *portal = Object::cast_to<Portal3D>(p_gizmo->get_node_3d());
	const bool open = portal->is_open();

	const Vector2 h = portal->get_size() * 0.5;
	const Vector3 c0(-h.x, -h.y, 0), c1(h.x, -h.y, 0), c2(h.x, h.y, 0), c3(-h.x, h.y, 0);

	Vector<Vector3> lines;
	lines.push_back(c0);
	lines.push_back(c1);
	lines.push_back(c1);
	lines.push_back(c2);
	lines.push_back(c2);
	lines.push_back(c3);
	lines.push_back(c3);
	lines.push_back(c0);
	// An arrow towards +Z, the side of room A.
	const real_t arrow = MAX(MIN(h.x, h.y) * 0.8, 0.2);
	lines.push_back(Vector3());
	lines.push_back(Vector3(0, 0, arrow));
	lines.push_back(Vector3(0, 0, arrow));
	lines.push_back(Vector3(arrow * 0.2, 0, arrow * 0.7));
	lines.push_back(Vector3(0, 0, arrow));
	lines.push_back(Vector3(-arrow * 0.2, 0, arrow * 0.7));
	p_gizmo->add_lines(lines, get_material(open ? "portal_open_material" : "portal_closed_material", p_gizmo));
	p_gizmo->add_collision_segments(lines);

	Vector<Vector3> tri;
	tri.push_back(c0);
	tri.push_back(c1);
	tri.push_back(c2);
	tri.push_back(c0);
	tri.push_back(c2);
	tri.push_back(c3);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = tri;
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	p_gizmo->add_mesh(mesh, get_material(open ? "portal_open_solid_material" : "portal_closed_solid_material", p_gizmo));

	Vector<Vector3> handles;
	handles.push_back(Vector3(h.x, 0, 0));
	handles.push_back(Vector3(0, h.y, 0));
	p_gizmo->add_handles(handles, get_material("handles", p_gizmo));
}
