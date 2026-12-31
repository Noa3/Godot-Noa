/**************************************************************************/
/*  face_expression.h                                                     */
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

#include "core/io/resource.h"

// Godot-Noa: a named set of face shape weights ("happy": mouthSmileLeft 0.75, cheekSquintLeft 0.45, ...). Shape names
// are the ARKit names; a name that is not an ARKit channel is applied to a mesh shape of exactly that name.
class FaceExpression : public Resource {
	GDCLASS(FaceExpression, Resource);

	Dictionary weights;

protected:
	static void _bind_methods();

public:
	void set_weights(const Dictionary &p_weights);
	Dictionary get_weights() const;

	void set_weight(const String &p_shape, float p_weight);
	float get_weight(const String &p_shape) const;
	bool has_shape(const String &p_shape) const;
	void erase_shape(const String &p_shape);
	void clear();
	PackedStringArray get_shape_names() const;

	// A copy with left and right swapped (a smirk to the left becomes a smirk to the right).
	Ref<FaceExpression> get_mirrored() const;
	// A new expression: this one scaled by (1 - p_amount) plus p_other scaled by p_amount.
	Ref<FaceExpression> blend_with(const Ref<FaceExpression> &p_other, float p_amount) const;

	static PackedStringArray get_preset_names();
	static Ref<FaceExpression> create_preset(const String &p_name);
};
