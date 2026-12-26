/**************************************************************************/
/*  test_fog_zone_3d.h                                                    */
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

#include "../fog_zone_3d.h"

#include "tests/test_macros.h"

namespace TestFogZone3D {

TEST_CASE("[FogZone3D] defaults and limits") {
	FogZone3D *zone = memnew(FogZone3D);
	CHECK(zone->get_shape() == FogZone3D::SHAPE_BOX);
	CHECK(zone->get_preset() == FogZone3D::PRESET_CUSTOM);
	CHECK(zone->get_size().is_equal_approx(Vector3(10, 4, 10)));
	CHECK(zone->get_steps() == 24);

	zone->set_steps(1000);
	zone->set_density(-1.0f);
	zone->set_size(Vector3(0, -3, 5));
	zone->set_anisotropy(-4.0f);
	CHECK(zone->get_steps() == 64);
	CHECK(zone->get_density() == doctest::Approx(0.0f));
	CHECK(zone->get_size().is_equal_approx(Vector3(0.1f, 0.1f, 5.0f)));
	CHECK(zone->get_anisotropy() == doctest::Approx(-0.95f));
	memdelete(zone);
}

TEST_CASE("[FogZone3D] a preset copies its values, custom changes nothing") {
	FogZone3D *zone = memnew(FogZone3D);
	zone->set_size(Vector3(7, 3, 7));
	zone->set_density(0.5f);
	zone->set_preset(FogZone3D::PRESET_CUSTOM);
	CHECK(zone->get_density() == doctest::Approx(0.5f));

	zone->set_preset(FogZone3D::PRESET_MORNING_MIST);
	CHECK(zone->get_preset() == FogZone3D::PRESET_MORNING_MIST);
	CHECK(zone->get_density() == doctest::Approx(0.1f));
	CHECK(zone->get_height_falloff() > 1.0f);
	CHECK(zone->get_size().is_equal_approx(Vector3(7, 3, 7))); // The size is the user's.

	zone->set_density(0.3f); // Changing a value afterwards is fine.
	CHECK(zone->get_density() == doctest::Approx(0.3f));
	memdelete(zone);
}

} // namespace TestFogZone3D
