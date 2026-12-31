/**************************************************************************/
/*  mesh_codec_tools.h                                                    */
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

#include "core/object/class_db.h"
#include "core/object/object.h"

// Script access to the mesh codec for tests and tools (tools/godot-noa/test_mesh_codec.py). Surfaces are the
// dictionaries of ArrayMesh's "_surfaces" property.
class GodotNoaMeshCodec : public Object {
	GDCLASS(GodotNoaMeshCodec, Object);

protected:
	static void _bind_methods();

public:
	// The codec's version of the surface (it stays as it was when nothing gets smaller); needs an editor build.
	static Dictionary encode_surface(const Dictionary &p_surface);
	// The plain surface, or an empty dictionary (and an error message unless p_quiet) when the packed one is damaged.
	static Dictionary decode_surface(const Dictionary &p_surface, bool p_quiet = false);
};
