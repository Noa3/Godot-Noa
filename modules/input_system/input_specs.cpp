/**************************************************************************/
/*  input_specs.cpp                                                       */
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

#include "input_specs.h"

float InputSpec::get_float(const String &p_key, float p_default) const {
	HashMap<String, String>::ConstIterator it = params.find(p_key.to_lower());
	return it && it->value.is_valid_float() ? it->value.to_float() : p_default;
}

int InputSpec::get_int(const String &p_key, int p_default) const {
	HashMap<String, String>::ConstIterator it = params.find(p_key.to_lower());
	return it && it->value.is_valid_float() ? (int)it->value.to_float() : p_default;
}

bool InputSpec::get_bool(const String &p_key, bool p_default) const {
	HashMap<String, String>::ConstIterator it = params.find(p_key.to_lower());
	if (!it) {
		return p_default;
	}
	const String v = it->value.to_lower();
	return v == "true" || v == "1";
}

InputSpec InputSpecs::parse_one(const String &p_text) {
	InputSpec spec;
	const String text = p_text.strip_edges();
	const int open = text.find_char('(');
	if (open < 0) {
		spec.name = text.to_lower();
		return spec;
	}
	spec.name = text.substr(0, open).strip_edges().to_lower();
	const int close = text.rfind_char(')');
	const String inner = text.substr(open + 1, (close > open ? close : text.length()) - open - 1);
	for (const String &pair : inner.split(",", false)) {
		const int eq = pair.find_char('=');
		if (eq > 0) {
			spec.params[pair.substr(0, eq).strip_edges().to_lower()] = pair.substr(eq + 1).strip_edges();
		}
	}
	return spec;
}

Vector<InputSpec> InputSpecs::parse_list(const String &p_text) {
	Vector<InputSpec> out;
	for (const String &part : p_text.split(";", false)) {
		InputSpec spec = parse_one(part);
		if (!spec.name.is_empty()) {
			out.push_back(spec);
		}
	}
	return out;
}

namespace {

float deadzone_1d(float p_value, float p_min, float p_max) {
	const float a = Math::abs(p_value);
	if (a <= p_min) {
		return 0;
	}
	return SIGN(p_value) * CLAMP((a - p_min) / (p_max - p_min), 0.0f, 1.0f);
}

float normalize_1d(float p_value, float p_min, float p_max, float p_zero) {
	if (p_value < p_min) {
		return 0;
	}
	if (p_value > p_max) {
		return 1;
	}
	if (Math::is_equal_approx(p_min, p_max)) {
		return p_value >= p_zero ? 1.0f : 0.0f;
	}
	if (p_value >= p_zero) {
		return Math::is_equal_approx(p_max, p_zero) ? 1.0f : (p_value - p_zero) / (p_max - p_zero) * 0.5f + 0.5f;
	}
	return Math::is_equal_approx(p_zero, p_min) ? 0.0f : (p_value - p_min) / (p_zero - p_min) * 0.5f;
}

} // namespace

InputValue InputSpecs::apply_processors(const InputValue &p_value, const Vector<InputSpec> &p_processors) {
	InputValue v = p_value;
	for (const InputSpec &p : p_processors) {
		if (p.name == "invert") {
			v.v = v.vec ? -v.v : Vector2(-v.v.x, 0);
		} else if (p.name == "invertvector2") {
			if (v.vec) {
				if (p.get_bool("invertx", true)) {
					v.v.x = -v.v.x;
				}
				if (p.get_bool("inverty", true)) {
					v.v.y = -v.v.y;
				}
			}
		} else if (p.name == "scale") {
			v.v *= p.get_float("factor", 1);
		} else if (p.name == "scalevector2") {
			v.v.x *= p.get_float("x", 1);
			v.v.y *= p.get_float("y", 1);
		} else if (p.name == "clamp") {
			const float lo = p.get_float("min", 0);
			const float hi = p.get_float("max", 0);
			if (!v.vec) {
				v.v.x = CLAMP(v.v.x, lo, hi);
			}
		} else if (p.name == "normalize") {
			if (!v.vec) {
				v.v.x = normalize_1d(v.v.x, p.get_float("min", 0), p.get_float("max", 1), p.get_float("zero", 0));
			}
		} else if (p.name == "normalizevector2") {
			if (v.vec) {
				v.v.x = normalize_1d(v.v.x, p.get_float("min", 0), p.get_float("max", 1), p.get_float("zero", 0));
				v.v.y = normalize_1d(v.v.y, p.get_float("min", 0), p.get_float("max", 1), p.get_float("zero", 0));
			}
		} else if (p.name == "axisdeadzone") {
			const float lo = p.get_float("min", 0.125f);
			const float hi = p.get_float("max", 0.925f);
			if (v.vec) {
				v.v.x = deadzone_1d(v.v.x, lo, hi);
				v.v.y = deadzone_1d(v.v.y, lo, hi);
			} else {
				v.v.x = deadzone_1d(v.v.x, lo, hi);
			}
		} else if (p.name == "stickdeadzone") {
			const float lo = p.get_float("min", 0.125f);
			const float hi = p.get_float("max", 0.925f);
			if (v.vec) {
				const float len = v.v.length();
				if (len <= lo) {
					v.v = Vector2();
				} else {
					v.v = v.v / len * CLAMP((len - lo) / (hi - lo), 0.0f, 1.0f);
				}
			}
		}
	}
	return v;
}
