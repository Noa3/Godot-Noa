/**************************************************************************/
/*  spot_light_2d.cpp                                                     */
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

#include "spot_light_2d.h"

#include "core/object/class_db.h"
#include "scene/resources/image_texture.h"

void SpotLight2D::_update_texture() {
	texture_dirty = false;

	const int size = TEXTURE_SIZE;
	const real_t half_outer = Math::deg_to_rad(cone_angle) * 0.5;
	const real_t half_inner = MIN(Math::deg_to_rad(inner_cone_angle) * 0.5, half_outer);
	const real_t center = (size - 1) * 0.5;

	Vector<uint8_t> pixels;
	pixels.resize(size * size * 4);
	uint8_t *w = pixels.ptrw();
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			const real_t vx = (x - center) / (size * 0.5);
			const real_t vy = (y - center) / (size * 0.5);
			const real_t r = Math::sqrt(vx * vx + vy * vy);

			real_t intensity = 0.0;
			if (r < 1.0) {
				// Angle between this pixel and the cone axis (+X), 0 to PI.
				const real_t theta = r > 0.0001 ? Math::abs(Math::atan2(vy, vx)) : 0.0;
				real_t angular = 1.0;
				if (theta >= half_outer) {
					angular = 0.0;
				} else if (theta > half_inner) {
					angular = (half_outer - theta) / (half_outer - half_inner);
					angular = angular * angular * (3.0 - 2.0 * angular); // smoothstep
				}
				real_t radial = 1.0;
				if (r > inner_radius) {
					radial = Math::pow((double)((1.0 - r) / (1.0 - inner_radius)), (double)falloff);
				}
				intensity = angular * radial;
			}
			uint8_t *p = w + (y * size + x) * 4;
			p[0] = 255;
			p[1] = 255;
			p[2] = 255;
			p[3] = (uint8_t)CLAMP(Math::round(intensity * 255.0), 0.0, 255.0);
		}
	}
	Ref<Image> image = Image::create_from_data(size, size, false, Image::FORMAT_RGBA8, pixels);
	set_texture(ImageTexture::create_from_image(image));
}

void SpotLight2D::_mark_dirty() {
	texture_dirty = true;
	if (is_inside_tree()) {
		_update_texture();
	}
}

void SpotLight2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (texture_dirty) {
				_update_texture();
			}
		} break;
	}
}

void SpotLight2D::_validate_property(PropertyInfo &p_property) const {
	// The texture is generated from the properties and is not saved.
	if (p_property.name == "texture") {
		p_property.usage = PROPERTY_USAGE_NONE;
	}
}

void SpotLight2D::set_cone_angle(real_t p_degrees) {
	p_degrees = CLAMP(p_degrees, 0.1, 360.0);
	if (cone_angle == p_degrees) {
		return;
	}
	cone_angle = p_degrees;
	_mark_dirty();
}

real_t SpotLight2D::get_cone_angle() const {
	return cone_angle;
}

void SpotLight2D::set_inner_cone_angle(real_t p_degrees) {
	p_degrees = CLAMP(p_degrees, 0.0, 360.0);
	if (inner_cone_angle == p_degrees) {
		return;
	}
	inner_cone_angle = p_degrees;
	_mark_dirty();
}

real_t SpotLight2D::get_inner_cone_angle() const {
	return inner_cone_angle;
}

void SpotLight2D::set_inner_radius(real_t p_radius) {
	p_radius = CLAMP(p_radius, 0.0, 0.99);
	if (inner_radius == p_radius) {
		return;
	}
	inner_radius = p_radius;
	_mark_dirty();
}

real_t SpotLight2D::get_inner_radius() const {
	return inner_radius;
}

void SpotLight2D::set_falloff(real_t p_falloff) {
	p_falloff = CLAMP(p_falloff, 0.1, 8.0);
	if (falloff == p_falloff) {
		return;
	}
	falloff = p_falloff;
	_mark_dirty();
}

real_t SpotLight2D::get_falloff() const {
	return falloff;
}

void SpotLight2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_cone_angle", "degrees"), &SpotLight2D::set_cone_angle);
	ClassDB::bind_method(D_METHOD("get_cone_angle"), &SpotLight2D::get_cone_angle);
	ClassDB::bind_method(D_METHOD("set_inner_cone_angle", "degrees"), &SpotLight2D::set_inner_cone_angle);
	ClassDB::bind_method(D_METHOD("get_inner_cone_angle"), &SpotLight2D::get_inner_cone_angle);
	ClassDB::bind_method(D_METHOD("set_inner_radius", "radius"), &SpotLight2D::set_inner_radius);
	ClassDB::bind_method(D_METHOD("get_inner_radius"), &SpotLight2D::get_inner_radius);
	ClassDB::bind_method(D_METHOD("set_falloff", "falloff"), &SpotLight2D::set_falloff);
	ClassDB::bind_method(D_METHOD("get_falloff"), &SpotLight2D::get_falloff);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "cone_angle", PROPERTY_HINT_RANGE, "0.1,360,0.1,degrees"), "set_cone_angle", "get_cone_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inner_cone_angle", PROPERTY_HINT_RANGE, "0,360,0.1,degrees"), "set_inner_cone_angle", "get_inner_cone_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inner_radius", PROPERTY_HINT_RANGE, "0,0.99,0.01"), "set_inner_radius", "get_inner_radius");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "falloff", PROPERTY_HINT_RANGE, "0.1,8,0.05"), "set_falloff", "get_falloff");
}

SpotLight2D::SpotLight2D() {
	_update_texture();
}
