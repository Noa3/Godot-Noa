/**************************************************************************/
/*  spot_light_2d.h                                                       */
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

#include "scene/2d/light_2d.h"

// A 2D light with a cone (inner and outer angle) and a soft radial falloff, like a spot light
// in other engines. The cone points along the node's +X axis. It is a PointLight2D whose
// texture is generated from the properties, so it works in every renderer and the light
// size is set with texture_scale as before.
class SpotLight2D : public PointLight2D {
	GDCLASS(SpotLight2D, PointLight2D);

	real_t cone_angle = 60.0;
	real_t inner_cone_angle = 30.0;
	real_t inner_radius = 0.0;
	real_t falloff = 1.0;
	bool texture_dirty = true;

	void _update_texture();
	void _mark_dirty();

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &p_property) const;
	void _notification(int p_what);

public:
	static constexpr int TEXTURE_SIZE = 256;

	void set_cone_angle(real_t p_degrees);
	real_t get_cone_angle() const;
	void set_inner_cone_angle(real_t p_degrees);
	real_t get_inner_cone_angle() const;
	void set_inner_radius(real_t p_radius);
	real_t get_inner_radius() const;
	void set_falloff(real_t p_falloff);
	real_t get_falloff() const;

	SpotLight2D();
};
