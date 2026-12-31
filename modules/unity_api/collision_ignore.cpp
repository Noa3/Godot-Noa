/**************************************************************************/
/*  render_texture_link.h                                                    */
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
#include "collision_ignore.h"

#include "core/object/class_db.h"
#ifndef PHYSICS_2D_DISABLED
#include "scene/2d/physics/physics_body_2d.h"
#endif
#ifndef PHYSICS_3D_DISABLED
#include "scene/3d/physics/physics_body_3d.h"
#endif

void UnityCollisionIgnore::_notification(int p_what) {
	if (p_what != NOTIFICATION_READY) {
		return;
	}
	Node *own = get_parent();
	Node *rigidbody = own ? own->get_parent() : nullptr;
	if (!own || !rigidbody) {
		return;
	}
#ifndef PHYSICS_2D_DISABLED
	if (PhysicsBody2D *a = Object::cast_to<PhysicsBody2D>(own)) {
		if (PhysicsBody2D *b = Object::cast_to<PhysicsBody2D>(rigidbody)) {
			a->add_collision_exception_with(b);
			b->add_collision_exception_with(a);
			set_meta("applied", true);
		}
		return;
	}
#endif
#ifndef PHYSICS_3D_DISABLED
	if (PhysicsBody3D *a3 = Object::cast_to<PhysicsBody3D>(own)) {
		if (PhysicsBody3D *b3 = Object::cast_to<PhysicsBody3D>(rigidbody)) {
			a3->add_collision_exception_with(b3);
			b3->add_collision_exception_with(a3);
			set_meta("applied", true);
		}
	}
#endif
}

void UnityCollisionIgnore::_bind_methods() {
}
