/**************************************************************************/
/*  net_world.h                                                           */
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

#include "core/variant/variant.h"

class Node;

// Glue between the netcode and the large world module (FloatingOrigin, WorldPosition), used by name so that the
// netcode module does not depend on it. In a very large world every computer keeps its own origin near its own player,
// so a Vector3 means something else on every computer. Exact WorldPositions are the same everywhere; these functions
// turn the local Vector3 of a node into one and back, and find the exact position the netcode keeps for a character.
namespace NetWorld {

// Something that behaves like a WorldPosition (has relative_to and moved_by).
bool is_world_position(const Variant &p_value);

// The FloatingOrigin of this world (first node of the group "floating_origin"), or null if there is none.
Node *find_origin(Node *p_from);

// Position of a node (local to this computer's origin) as a WorldPosition. Without an origin the local position is
// taken as it is, around the cell of the zero point. Returns nil if the large world module is not part of the build.
Variant to_world(Node *p_origin, const Vector3 &p_local);

// The other way round. Without an origin the zero point is the middle of cell (0, 0, 0). Returns false if the position
// is in another space.
bool to_local(Node *p_origin, const Variant &p_world, Vector3 &r_local);

// "a seen from b" (a - b) in meters, calculated with 64-bit floats. False if they cannot be measured.
bool relative_to(const Variant &p_a, const Variant &p_b, Vector3 &r_delta);

// A WorldPosition moved by a small delta; nil on failure.
Variant moved_by(const Variant &p_world, const Vector3 &p_delta);

// The WorldPosition in the middle of the cell that holds p_world (the origin of the frame a character is simulated in).
Variant cell_center(const Variant &p_world);

// A copy that nobody else can change.
Variant duplicate(const Variant &p_world);

// The exact position of a node: what a NetPredictor on it keeps, or else its property (a Vector3 local to this
// computer's origin, for example global_position) converted with the origin. Nil if nothing is known.
Variant exact_position(Node *p_node, const String &p_property);

// What to write into a property that holds p_current when the netcode has p_value: a WorldPosition is turned into a
// Vector3 local to this computer's origin if the property is a Vector3; everything else passes unchanged.
Variant value_for_property(Node *p_node, const Variant &p_current, const Variant &p_value);

} // namespace NetWorld
