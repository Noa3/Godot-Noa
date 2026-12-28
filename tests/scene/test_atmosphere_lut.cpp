/**************************************************************************/
/*  test_atmosphere_lut.cpp                                               */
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

TEST_FORCE_LINK(test_atmosphere_lut)

#include "modules/modules_enabled.gen.h"

#ifdef MODULE_ATMOSPHERE_ENABLED

#include "modules/atmosphere/atmosphere_model.h"
#include "modules/atmosphere/atmosphere_sky_material.h"

namespace TestAtmosphereLUT {

TEST_CASE("[AtmosphereModel] Table lookups survive NaN coordinates and empty tables") {
	AtmosphereModel::LUT empty;
	CHECK(empty.sample(0.5f, 0.5f) == Vector3());

	AtmosphereModel::LUT lut;
	lut.width = 4;
	lut.height = 4;
	lut.data.resize(16);
	for (uint32_t i = 0; i < 16; i++) {
		lut.data[i] = Vector3(1, 2, 3);
	}
	const float nan = Math::NaN;
	CHECK(lut.sample(nan, 0.5f) == Vector3(1, 2, 3));
	CHECK(lut.sample(0.5f, nan) == Vector3(1, 2, 3));
	CHECK(lut.sample(nan, nan) == Vector3(1, 2, 3));
}

TEST_CASE("[AtmosphereSkyMaterial] get_sky_color does not crash for non-finite directions") {
	Ref<AtmosphereSkyMaterial> material;
	material.instantiate();
	const float nan = Math::NaN;
	const float inf = Math::INF;
	material->get_sky_color(Vector3(nan, nan, nan), Vector3(0, 1, 0));
	material->get_sky_color(Vector3(0, 1, 0), Vector3(nan, 0, 0));
	material->get_sky_color(Vector3(inf, 0, 0), Vector3(0, inf, 0));
	material->get_sky_color(Vector3(), Vector3());
}

} // namespace TestAtmosphereLUT

#endif // MODULE_ATMOSPHERE_ENABLED
