/**************************************************************************/
/*  mesh_codec.h                                                          */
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

#pragma once

#include "core/string/ustring.h"
#include "core/variant/dictionary.h"

// Lossless codec for the byte arrays of a mesh surface (vertex, attribute, skin, index and LOD index data) in exported
// resources. Each array becomes: meshoptimizer's vertex or index codec (when the array has that shape), then Zstandard,
// or plain Zstandard, or stored as it was, whichever is smallest. What comes out of decode() is bit-identical to what
// went into encode().
//
// A surface written by encode() has "noa_codec" (the format version) and the arrays under "<key>_enc" instead of
// "<key>", so a build without this module refuses to load it.
namespace MeshCodec {

constexpr int FORMAT_VERSION = 1;

// Needs the plain arrays in p_surface; leaves it untouched when nothing got smaller. Returns the bytes saved.
int64_t encode_surface(Dictionary &p_surface, int p_zstd_level);

// Turns a surface with "noa_codec" back into the plain one. Everything in it is validated (sizes, counts, stream
// lengths); a damaged surface returns an error and a message, it never reads or writes out of bounds.
Error decode_surface(Dictionary &p_surface, String &r_error);

} // namespace MeshCodec
