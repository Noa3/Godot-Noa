/**************************************************************************/
/*  directional_shadow_splits.h                                           */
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

#include "core/config/project_settings.h"
#include "core/math/math_funcs.h"
#include "core/typedefs.h"
#include "servers/rendering/rendering_server_enums.h"

// Where the cascades of a directional light's shadow end.
//
// Manual: the fractions of the shadow range the user typed in (the original behavior).
//
// Automatic: derived only from the camera's near plane, the shadow distance and the number of cascades, so the
// distances never change while the camera moves, turns or zooms and the shadows do not jump or shimmer.
// The bounding sphere of a cascade [a, b] grows with b, so the shadow texels per screen pixel at the start of a
// cascade are proportional to r(a, b) / a. For a perspective camera that ratio is the same in every cascade exactly
// when the cascade ends form a geometric series, so the sharpness steps from one cascade to the next are equal and
// the blend between them is as unnoticeable as it can be. Geometry closer than the "focus distance" is not worth a
// cascade of its own, so the series starts there and the first cascade also covers everything in front of it.
// An orthogonal camera has the same pixel size at every distance, so there equal-length cascades are the even ones.
// Automatic also rounds the radius of every cascade's bounding sphere up to a few steps (quantize_radius), so that
// zooming or resizing the window does not re-fit the shadow maps every frame.
namespace DirectionalShadowSplits {

// The series starts at this multiple of the camera's near plane: 3 m for the default near plane of 0.05 m, and a camera
// with a larger near plane (a bigger world) gets a proportionally larger start.
static constexpr real_t FOCUS_DISTANCE_PER_NEAR = 60.0;
// Every cascade end is at most this much further than the previous one (ratio of its end to its start), so that with
// a very long shadow distance the first cascades are not stretched too thin: the series then starts later instead.
static constexpr real_t MAX_STEP_RATIO = 4.0;
// Every cascade is at least this much longer than the previous one (ratio of its end to its start).
static constexpr real_t MIN_STEP_RATIO = 1.6;

// The distance a directional light draws its shadow to (its LIGHT_PARAM_SHADOW_MAX_DISTANCE, 0 = up to the camera far
// plane) once the global cap (set for the Low quality level, 0 = none) is applied: a light with a shorter distance keeps
// its own, a light with no distance gets the cap.
inline real_t apply_distance_cap(real_t p_light_max_distance, real_t p_cap) {
	if (p_cap <= 0.0) {
		return p_light_max_distance;
	}
	return p_light_max_distance > 0.0 ? MIN(p_light_max_distance, p_cap) : p_cap;
}

inline bool is_automatic(RSE::LightDirectionalSplitMode p_mode) {
	switch (p_mode) {
		case RSE::LIGHT_DIRECTIONAL_SPLIT_MANUAL:
			return false;
		case RSE::LIGHT_DIRECTIONAL_SPLIT_AUTOMATIC:
			return true;
		default:
			// The project setting that lights left on "Project Default" follow.
			return GLOBAL_GET_CACHED(bool, "rendering/lights_and_shadows/directional_shadow/automatic_splits");
	}
}

// Automatic distances always blend into the next cascade, because a visible edge between two cascades is the one
// inconsistency this mode is meant to remove.
inline bool uses_blending(RSE::LightDirectionalSplitMode p_mode, bool p_blend_splits) {
	return p_blend_splits || is_automatic(p_mode);
}

// The radius of the sphere that a cascade's shadow map is fitted to follows the camera's field of view and aspect ratio,
// so while zooming or resizing the window it changes every frame; the shadow map is then re-fitted every frame, which
// makes the shadows shimmer. Rounding it up to one of a few sizes keeps the shadow map still until the next size is
// reached (it then steps by at most 9 %, which a cascade covers with the margin it already has).
static constexpr real_t RADIUS_STEPS_PER_OCTAVE = 8.0;

inline real_t quantize_radius(real_t p_radius) {
	if (p_radius <= 0.0) {
		return p_radius;
	}
	return Math::pow(real_t(2.0), Math::ceil(Math::log(p_radius) / Math::log(real_t(2.0)) * RADIUS_STEPS_PER_OCTAVE - real_t(1e-6)) / RADIUS_STEPS_PER_OCTAVE);
}

// Fills r_distances[0..p_splits] (needs room for 5 values): the nearest distance, the end of every cascade, the farthest distance.
// p_manual_offsets holds the fractions of the range for the cascade ends 1 to 3 (read for the first p_splits - 1 only).
inline void compute_distances(bool p_automatic, bool p_orthogonal, int p_splits, real_t p_min, real_t p_max, const real_t *p_manual_offsets, real_t *r_distances) {
	const real_t range = p_max - p_min;
	r_distances[0] = p_min;

	if (!p_automatic) {
		for (int i = 0; i < p_splits - 1 && i < 3; i++) {
			r_distances[i + 1] = p_min + p_manual_offsets[i] * range;
		}
	} else if (p_orthogonal) {
		for (int i = 1; i < p_splits; i++) {
			r_distances[i] = p_min + range * real_t(i) / real_t(p_splits);
		}
	} else if (p_splits > 1) {
		real_t start = p_min * FOCUS_DISTANCE_PER_NEAR;
		start = MAX(start, p_max / Math::pow(MAX_STEP_RATIO, real_t(p_splits)));
		start = MIN(start, p_max / Math::pow(MIN_STEP_RATIO, real_t(p_splits)));
		start = MAX(start, p_min);
		const real_t ratio = p_max / start;
		for (int i = 1; i < p_splits; i++) {
			r_distances[i] = start * Math::pow(ratio, real_t(i) / real_t(p_splits));
		}
	}
	r_distances[p_splits] = p_max;
}

} // namespace DirectionalShadowSplits
