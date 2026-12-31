/**************************************************************************/
/*  turn_rules.cpp                                                        */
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

#include "turn_rules.h"

#include "core/object/class_db.h"

void TurnRules::_bind_methods() {
	GDVIRTUAL_BIND(_setup, "players", "options", "rng");
	GDVIRTUAL_BIND(_get_active_players, "state");
	GDVIRTUAL_BIND(_validate_move, "state", "player", "move");
	GDVIRTUAL_BIND(_apply_move, "state", "player", "move", "rng");
	GDVIRTUAL_BIND(_get_view, "state", "viewer");
	GDVIRTUAL_BIND(_get_result, "state");
	GDVIRTUAL_BIND(_get_timeout_move, "state", "player");
}

bool TurnRules::setup(const Array &p_players, const Dictionary &p_options, const Ref<RandomNumberGenerator> &p_rng, Dictionary &r_state) {
	if (GDVIRTUAL_CALL(_setup, p_players, p_options, p_rng, r_state)) {
		return true;
	}
	ERR_FAIL_V_MSG(false, "TurnRules: the rules script must implement _setup().");
}

Array TurnRules::get_active_players(const Dictionary &p_state) {
	Array active;
	if (GDVIRTUAL_CALL(_get_active_players, p_state, active)) {
		return active;
	}
	// Default: the state names the players itself.
	Variant v = p_state.get("active", Array());
	if (v.get_type() == Variant::ARRAY) {
		return v;
	}
	return Array();
}

String TurnRules::validate_move(const Dictionary &p_state, const Variant &p_player, const Dictionary &p_move) {
	String error;
	if (GDVIRTUAL_CALL(_validate_move, p_state, p_player, p_move, error)) {
		return error;
	}
	return String();
}

bool TurnRules::apply_move(Dictionary &p_state, const Variant &p_player, const Dictionary &p_move, const Ref<RandomNumberGenerator> &p_rng, Array &r_events) {
	if (GDVIRTUAL_CALL(_apply_move, p_state, p_player, p_move, p_rng, r_events)) {
		return true;
	}
	ERR_FAIL_V_MSG(false, "TurnRules: the rules script must implement _apply_move().");
}

Dictionary TurnRules::get_view(const Dictionary &p_state, const Variant &p_viewer) {
	Dictionary view;
	if (GDVIRTUAL_CALL(_get_view, p_state, p_viewer, view)) {
		return view;
	}
	// Default: nothing is hidden.
	return p_state.duplicate(true);
}

Dictionary TurnRules::get_result(const Dictionary &p_state) {
	Dictionary result;
	if (GDVIRTUAL_CALL(_get_result, p_state, result)) {
		return result;
	}
	Variant v = p_state.get("result", Dictionary());
	if (v.get_type() == Variant::DICTIONARY) {
		return v;
	}
	return Dictionary();
}

Dictionary TurnRules::get_timeout_move(const Dictionary &p_state, const Variant &p_player) {
	Dictionary move;
	if (GDVIRTUAL_CALL(_get_timeout_move, p_state, p_player, move)) {
		return move;
	}
	return Dictionary();
}
