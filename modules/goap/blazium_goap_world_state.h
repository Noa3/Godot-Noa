/**************************************************************************/
/*  blazium_goap_world_state.h                                            */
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

#include "core/object/ref_counted.h"
#include "core/string/string_name.h"
#include "core/variant/dictionary.h"

// The facts an agent knows: names mapped to values. Actions read them as preconditions and write them as effects.
class BlaziumGoapWorldState : public RefCounted {
	GDCLASS(BlaziumGoapWorldState, RefCounted);

	Dictionary facts;

protected:
	static void _bind_methods();

public:
	// [{"name": key, "value": value}, ...], in the order the facts were added.
	Array get_elements() const;
	Variant get_state(const StringName &p_name, const Variant &p_default = Variant()) const;
	void set_state(const StringName &p_name, const Variant &p_value);
	void erase_state(const StringName &p_name);
	void clear_state();

	const Dictionary &get_state_dictionary() const { return facts; }
	void set_state_dictionary(const Dictionary &p_state);

	// Does a fact with this value meet a wanted value? Numbers meet by value whether int or float (5 meets 5.0),
	// everything else must have the same type and be equal. A fact that does not exist is null and meets only null.
	static bool is_satisfied(const Variant &p_blackboard_value, const Variant &p_desired_value);
	// Are all wanted entries met by the facts in p_blackboard?
	static bool all_satisfied(const Dictionary &p_blackboard, const Dictionary &p_wanted);
};
