/**************************************************************************/
/*  hair_groom_formats.cpp                                                */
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

#include "hair_groom_formats.h"

Vector<float> HairGroomFormats::expand_widths(const Vector<float> &p_widths, const Vector<int> &p_counts, int p_point_count) {
	Vector<float> out;
	const int curve_count = p_counts.size();
	if (p_widths.size() == p_point_count) {
		out = p_widths;
	} else if (p_widths.size() == curve_count && curve_count > 0) {
		out.resize(p_point_count);
		float *dst = out.ptrw();
		int at = 0;
		for (int c = 0; c < curve_count; c++) {
			for (int k = 0; k < p_counts[c] && at < p_point_count; k++) {
				dst[at++] = p_widths[c];
			}
		}
	} else if (p_widths.size() == 1) {
		out.resize(p_point_count);
		out.fill(p_widths[0]);
	}
	return out;
}

Error HairGroomFormats::assemble(const Scene &p_scene, const HairGroom::LoadOptions &p_options, Ref<HairGroom> &r_groom) {
	const HairGroom::UpAxis up_axis = p_options.up_axis != HairGroom::UP_AXIS_AUTO ? p_options.up_axis : (p_scene.up_axis == 'Z' ? HairGroom::UP_AXIS_Z : HairGroom::UP_AXIS_Y);
	const double unit_scale = (p_options.apply_units && p_scene.meters_per_unit > 0.0) ? p_scene.meters_per_unit : 1.0;
	const float scale = p_options.scale * unit_scale;

	PackedInt32Array offsets;
	PackedVector3Array points;
	PackedFloat32Array widths;
	bool any_widths = false;
	int dropped = 0;

	for (const CurveSet &set : p_scene.curves) {
		const Transform3D &t = set.transform;
		// Widths follow the size of the transform above the curves.
		const Vector3 basis_scale = t.basis.get_scale();
		const float width_factor = scale * (Math::abs(basis_scale.x) + Math::abs(basis_scale.y) + Math::abs(basis_scale.z)) / 3.0f;
		any_widths = any_widths || !set.widths.is_empty();

		int at = 0;
		for (int c = 0; c < set.counts.size(); c++) {
			const int n = set.counts[c];
			if (n < 2) {
				dropped++;
				at += MAX(n, 0);
				continue;
			}
			if (offsets.is_empty()) {
				offsets.push_back(0);
			}
			for (int k = 0; k < n; k++) {
				Vector3 p = t.xform(set.points[at + k]);
				if (up_axis == HairGroom::UP_AXIS_Z) {
					p = Vector3(p.x, p.z, -p.y);
				}
				points.push_back(p * scale);
				// Not every curves object of a file has widths. The ones without get 0, which the mesh builder replaces by the default.
				widths.push_back(set.widths.is_empty() ? 0.0f : set.widths[at + k] * width_factor);
			}
			at += n;
			offsets.push_back(points.size());
		}
	}
	if (dropped > 0) {
		WARN_PRINT(vformat("Hair groom: %d curves with fewer than two points were dropped.", dropped));
	}
	if (offsets.is_empty()) {
		return ERR_FILE_CORRUPT;
	}
	r_groom.instantiate();
	r_groom->set_strand_offsets(offsets);
	r_groom->set_points(points);
	if (any_widths) {
		r_groom->set_widths(widths);
	}
	return OK;
}
