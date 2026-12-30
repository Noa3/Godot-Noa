/**************************************************************************/
/*  input_specs.h                                                         */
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

#include "input_controls.h"

#include "core/templates/hash_map.h"

// Processors, interactions and composites are written as text: "name(param=value,param=value)", several
// separated by semicolons. This is that text, parsed.
struct InputSpec {
	String name;
	HashMap<String, String> params;

	float get_float(const String &p_key, float p_default) const;
	int get_int(const String &p_key, int p_default) const;
	bool get_bool(const String &p_key, bool p_default) const;
};

namespace InputSpecs {
// Names are matched without regard to case.
Vector<InputSpec> parse_list(const String &p_text);
InputSpec parse_one(const String &p_text);
// Applies the processors in order: invert, scale, clamp, normalize and dead zones.
InputValue apply_processors(const InputValue &p_value, const Vector<InputSpec> &p_processors);
} // namespace InputSpecs
