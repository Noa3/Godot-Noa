/**************************************************************************/
/*  hair_groom_formats.h                                                  */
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

#include "hair_groom.h"

#include "core/templates/local_vector.h"

// Readers for the file formats a groom comes in. Each one only extracts the curves with the transforms above them; HairGroomFormats::assemble()
// then applies the transforms, the up axis and the units, so that all formats end up the same way.
namespace HairGroomFormats {

struct CurveSet {
	Vector<int> counts; // Points of each curve.
	Vector<Vector3> points;
	Vector<float> widths; // Empty, or one per point.
	Transform3D transform; // Curve space to the space of the file.
};

struct Scene {
	LocalVector<CurveSet> curves;
	char up_axis = 0; // 'Y', 'Z' or 0 when the file does not say.
	double meters_per_unit = 0.0; // 0 when the file does not say.
};

// USD in its text form (.usda). Binary .usdc and .usdz are refused with a message that says how to convert them.
Error load_usda(const String &p_path, Scene &r_scene);

// Alembic in its Ogawa form (.abc, the one every current tool writes). The old HDF5 form is refused.
Error load_alembic(const String &p_path, Scene &r_scene);

// Widths as files give them: one per point, one per curve or a single one. Returns one per point, or nothing when the count fits none of them.
Vector<float> expand_widths(const Vector<float> &p_widths, const Vector<int> &p_counts, int p_point_count);

// Joins the curves of a scene into one groom in meters, y up. Curves with fewer than two points are dropped.
Error assemble(const Scene &p_scene, const HairGroom::LoadOptions &p_options, Ref<HairGroom> &r_groom);

} // namespace HairGroomFormats
