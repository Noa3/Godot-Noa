/**************************************************************************/
/*  camera_blend.h                                                        */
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

#include "core/math/math_funcs.h"
#include "core/math/rect2.h"
#include "core/math/vector2.h"
#include "core/math/vector2i.h"

// Math shared by the virtual camera classes (3D now, a 2D variant can use the same functions):
// blend curves and frame-rate independent smoothing. Header only.
namespace CameraBlendMath {

// Styles as integers so that each class can expose its own enum: 0 cut, 1 linear, 2 ease in, 3 ease out, 4 ease in-out.
enum { STYLE_CUT,
	STYLE_LINEAR,
	STYLE_EASE_IN,
	STYLE_EASE_OUT,
	STYLE_EASE_IN_OUT };

// Maps linear progress t (0..1) to the weight of the new camera.
inline float ease(float p_t, int p_style) {
	const float t = CLAMP(p_t, 0.0f, 1.0f);
	switch (p_style) {
		case STYLE_CUT:
			return 1.0f;
		case STYLE_EASE_IN:
			return t * t;
		case STYLE_EASE_OUT:
			return 1.0f - (1.0f - t) * (1.0f - t);
		case STYLE_EASE_IN_OUT:
			return t * t * (3.0f - 2.0f * t);
		default:
			return t;
	}
}

// Part of the remaining distance to close this frame so that a value follows its target with the given
// time constant in seconds, at any frame rate. 0 (or less) means no smoothing.
inline float damp_factor(float p_damping, float p_delta) {
	if (p_damping <= 0.0f) {
		return 1.0f;
	}
	return 1.0f - Math::exp(-p_delta / p_damping);
}

// Smooth, repeatable pseudo noise in about -1..1 (sum of sines), no random state needed.
inline float noise(float p_x, float p_seed) {
	return Math::sin(p_x + p_seed * 12.9898f) * 0.5f + Math::sin(p_x * 2.3f + p_seed * 78.233f) * 0.3f + Math::sin(p_x * 4.1f + p_seed * 37.719f) * 0.2f;
}

// Pixel perfect 2D: the biggest whole-number zoom at which the reference resolution still fits into the viewport.
inline int integer_scale(const Vector2 &p_viewport, const Vector2i &p_reference) {
	if (p_reference.x <= 0 || p_reference.y <= 0) {
		return 1;
	}
	return MAX(1, (int)Math::floor(MIN(p_viewport.x / p_reference.x, p_viewport.y / p_reference.y)));
}

// A position moved to the nearest screen pixel at the given zoom (one screen pixel is 1 / zoom world units).
inline Vector2 snap_to_pixel(const Vector2 &p_position, float p_zoom) {
	if (p_zoom <= 0.0f) {
		return p_position;
	}
	return (p_position * p_zoom).round() / p_zoom;
}

// Keeps a camera position inside a rectangle so that the view (given size in world units, centered on the
// position) stays inside it. If the view is bigger than the rectangle on an axis, the rectangle's middle is used.
inline Vector2 confine_to_rect(const Vector2 &p_position, const Rect2 &p_rect, const Vector2 &p_view_size) {
	Vector2 out = p_position;
	const Vector2 half = p_view_size * 0.5f;
	for (int i = 0; i < 2; i++) {
		const float lo = p_rect.position[i] + half[i];
		const float hi = p_rect.position[i] + p_rect.size[i] - half[i];
		out[i] = lo > hi ? (p_rect.position[i] + p_rect.size[i] * 0.5f) : CLAMP(p_position[i], lo, hi);
	}
	return out;
}

} // namespace CameraBlendMath
