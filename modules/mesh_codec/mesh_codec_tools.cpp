/**************************************************************************/
/*  mesh_codec_tools.cpp                                                  */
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

#include "mesh_codec_tools.h"

#include "mesh_codec.h"

void GodotNoaMeshCodec::_bind_methods() {
	ClassDB::bind_static_method("GodotNoaMeshCodec", D_METHOD("encode_surface", "surface"), &GodotNoaMeshCodec::encode_surface);
	ClassDB::bind_static_method("GodotNoaMeshCodec", D_METHOD("decode_surface", "surface", "quiet"), &GodotNoaMeshCodec::decode_surface, DEFVAL(false));
}

Dictionary GodotNoaMeshCodec::encode_surface(const Dictionary &p_surface) {
	Dictionary d = p_surface.duplicate(false);
#ifdef TOOLS_ENABLED
	MeshCodec::encode_surface(d, 19);
#endif
	return d;
}

Dictionary GodotNoaMeshCodec::decode_surface(const Dictionary &p_surface, bool p_quiet) {
	Dictionary d = p_surface.duplicate(false);
	if (!d.has("noa_codec")) {
		return d;
	}
	String error;
	if (MeshCodec::decode_surface(d, error) != OK) {
		if (!p_quiet) {
			ERR_PRINT(vformat("Mesh codec: %s.", error));
		}
		return Dictionary();
	}
	return d;
}
