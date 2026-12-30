/**************************************************************************/
/*  layer_matrix.h                                                        */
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

#include "core/templates/vector.h"
#include "core/variant/variant.h"

class Node;

// Global "which layer collides with which layer" matrix. Godot decides collisions per object
// with a layer and a mask. When the matrix is enabled, the mask of every collision object that
// sits on exactly one layer is set from that layer's matrix row when the node enters the tree.
// Objects on zero or several layers and objects with the meta "ignore_layer_matrix" are left alone.
class LayerMatrix {
public:
	enum Space {
		SPACE_2D,
		SPACE_3D,
	};

	static constexpr int LAYER_COUNT = 32;

	static void register_settings();
	static void install_runtime_hook();
	static void remove_runtime_hook();

	static bool is_enabled(Space p_space);
	static void set_enabled(Space p_space, bool p_enabled);
	// Row i holds the mask (bit j set: layer i collides with layer j).
	static Vector<uint32_t> get_rows(Space p_space);
	static void set_rows(Space p_space, const Vector<uint32_t> &p_rows);

	// Returns the mask the matrix assigns to an object with the given layer,
	// or p_current_mask if the matrix does not apply to it.
	static uint32_t mask_for(const Vector<uint32_t> &p_rows, uint32_t p_layer, uint32_t p_current_mask);

	static const char *setting_enabled(Space p_space);
	static const char *setting_rows(Space p_space);
};
