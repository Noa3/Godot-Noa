/**************************************************************************/
/*  sdf_shadow_proxy_3d.h                                                 */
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

#include "scene/3d/node_3d.h"
#include "servers/rendering/sdf_proxy_registry.h"

// A simple shape that stands in for a moving object in the SDF far shadows.
//
// The far shadows trace the SDFGI distance field, which only knows static geometry. Put one of these on a character or
// a vehicle and it casts a far shadow too, with a box, sphere or capsule that roughly covers it. The shape is only used
// for shadows beyond the shadow map range and does not draw anything.
class SDFShadowProxy3D : public Node3D {
	GDCLASS(SDFShadowProxy3D, Node3D);

public:
	enum Shape {
		SHAPE_BOX,
		SHAPE_SPHERE,
		SHAPE_CAPSULE,
	};

private:
	Shape shape = SHAPE_CAPSULE;
	Vector3 box_size = Vector3(1, 1, 1);
	float radius = 0.4f;
	float height = 1.8f;
	bool enabled = true;

	uint32_t handle = 0;
	bool registered = false;

	void _register();
	void _unregister();
	void _update();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	void set_shape(Shape p_shape);
	Shape get_shape() const { return shape; }
	void set_box_size(const Vector3 &p_size);
	Vector3 get_box_size() const { return box_size; }
	void set_radius(float p_radius);
	float get_radius() const { return radius; }
	void set_height(float p_height);
	float get_height() const { return height; }
	void set_enabled(bool p_enabled);
	bool is_enabled() const { return enabled; }

	// The shape as the renderer sees it: world transform without scale and size in meters.
	void get_world_shape(Transform3D &r_transform, SDFProxyRegistry::Shape &r_shape, Vector3 &r_size) const;

	PackedStringArray get_configuration_warnings() const override;
};

VARIANT_ENUM_CAST(SDFShadowProxy3D::Shape);
