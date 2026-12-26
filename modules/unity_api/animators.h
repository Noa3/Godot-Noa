/**************************************************************************/
/*  animators.h                                                           */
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

#include "core/object/object.h"
#include "core/string/node_path.h"
#include "core/variant/variant.h"

class AnimationTree;

// Unity-style access to the parameters of an AnimationTree by plain name.
// A name is looked up as a transition condition ("parameters/conditions/<name>") first and then as
// any other parameter ("parameters/<name>"), so state machine conditions and blend positions share one API.
class Animators : public Object {
	GDCLASS(Animators, Object);

	static String _find(AnimationTree *p_tree, const String &p_name);

protected:
	static void _bind_methods();

public:
	static void register_helper_classes();

	static bool has_parameter(AnimationTree *p_tree, const String &p_name);
	static PackedStringArray get_parameter_names(AnimationTree *p_tree);

	static void set_bool(AnimationTree *p_tree, const String &p_name, bool p_value);
	static bool get_bool(AnimationTree *p_tree, const String &p_name);
	static void set_float(AnimationTree *p_tree, const String &p_name, double p_value);
	static double get_float(AnimationTree *p_tree, const String &p_name);
	static void set_integer(AnimationTree *p_tree, const String &p_name, int64_t p_value);
	static int64_t get_integer(AnimationTree *p_tree, const String &p_name);

	// A trigger is a bool condition that is set for the next animation update and reset afterwards.
	static void set_trigger(AnimationTree *p_tree, const String &p_name);
	static void reset_trigger(AnimationTree *p_tree, const String &p_name);
};
