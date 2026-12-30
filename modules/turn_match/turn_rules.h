/**************************************************************************/
/*  turn_rules.h                                                          */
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

#include "core/math/random_number_generator.h"
#include "core/object/gdvirtual.gen.h"
#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"

// The rules of one turn based game. The game script extends this class and fills in the virtual methods; the engine
// never looks inside the game state (a Dictionary), it only asks the rules. One rules object can serve any number of
// matches, so it must not keep match data in member variables.
class TurnRules : public RefCounted {
	GDCLASS(TurnRules, RefCounted);

protected:
	static void _bind_methods();

	GDVIRTUAL3R(Dictionary, _setup, Array, Dictionary, Ref<RandomNumberGenerator>)
	GDVIRTUAL1RC(Array, _get_active_players, Dictionary)
	GDVIRTUAL3RC(String, _validate_move, Dictionary, Variant, Dictionary)
	GDVIRTUAL4R(Array, _apply_move, Dictionary, Variant, Dictionary, Ref<RandomNumberGenerator>)
	GDVIRTUAL2RC(Dictionary, _get_view, Dictionary, Variant)
	GDVIRTUAL1RC(Dictionary, _get_result, Dictionary)
	GDVIRTUAL2RC(Dictionary, _get_timeout_move, Dictionary, Variant)

public:
	// Each wrapper returns false (or the default) when the script does not implement the method.
	bool setup(const Array &p_players, const Dictionary &p_options, const Ref<RandomNumberGenerator> &p_rng, Dictionary &r_state);
	Array get_active_players(const Dictionary &p_state);
	String validate_move(const Dictionary &p_state, const Variant &p_player, const Dictionary &p_move);
	bool apply_move(Dictionary &p_state, const Variant &p_player, const Dictionary &p_move, const Ref<RandomNumberGenerator> &p_rng, Array &r_events);
	Dictionary get_view(const Dictionary &p_state, const Variant &p_viewer);
	Dictionary get_result(const Dictionary &p_state);
	Dictionary get_timeout_move(const Dictionary &p_state, const Variant &p_player);
};
