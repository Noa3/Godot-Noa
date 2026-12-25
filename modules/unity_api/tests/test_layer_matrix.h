/**************************************************************************/
/*  test_layer_matrix.h                                                   */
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

#include "../layer_matrix.h"

#include "tests/test_macros.h"

namespace TestLayerMatrix {

TEST_CASE("[LayerMatrix] mask_for only applies to single-layer objects") {
	Vector<uint32_t> rows;
	rows.resize(LayerMatrix::LAYER_COUNT);
	rows.fill(0);
	rows.write[0] = 0b110; // Layer 1 collides with layers 2 and 3.
	rows.write[2] = 0b001;

	CHECK(LayerMatrix::mask_for(rows, 0b001, 0xFF) == 0b110);
	CHECK(LayerMatrix::mask_for(rows, 0b100, 0xFF) == 0b001);
	CHECK(LayerMatrix::mask_for(rows, 0b101, 0xAB) == 0xAB); // Two layers: untouched.
	CHECK(LayerMatrix::mask_for(rows, 0, 0xAB) == 0xAB); // No layer: untouched.
}

} // namespace TestLayerMatrix
