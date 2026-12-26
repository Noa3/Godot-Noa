/**************************************************************************/
/*  mesh_sdf.h                                                            */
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

#include "core/math/aabb.h"
#include "core/math/face3.h"
#include "core/math/vector3.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"

// BBLight (Godot-Noa): bakes a coarse signed distance field of a closed triangle mesh, so a moving object can block light with
// its real shape instead of a box (an L-shaped object leaves its gap open). The field covers the mesh bounds plus a margin.
// Values are 8 bit: 0.5 on the surface, 0 and 1 are `range` meters inside and outside.
struct MeshSDF {
	static constexpr uint32_t SIZE = 32; // Cells per axis.
	static constexpr uint32_t MAX_TRIANGLES = 20000; // Brute force: bigger meshes keep their box.

	Vector<uint8_t> data;
	AABB box; // The field box in the mesh's local space (mesh bounds plus margin).
	float range = 1.0;
	float fill = 1.0; // Share of the mesh's bounding box that is inside the mesh. A box is good enough when this is high.

	// p_faces: the triangles of the mesh. Returns false for empty or too large meshes.
	static bool compute(const Vector<Face3> &p_faces, MeshSDF &r_sdf);

	// Key from the content of the mesh (its triangles and the field format version): a changed mesh gets a new key and so a new field.
	static String content_key(const Vector<Face3> &p_faces);
	// Where the baked field of a key lives. The editor writes it, the export plugin copies it into the game.
	static String cache_path(const String &p_key);
	// File format: "BBSF", version, size, range, fill, box (6 floats), data size, then the data compressed with Zstandard.
	Vector<uint8_t> serialize() const;
	static bool deserialize(const Vector<uint8_t> &p_bytes, MeshSDF &r_sdf);
	// Reads or writes the file of a key. Safe to call from a background thread.
	static bool load(const String &p_key, MeshSDF &r_sdf);
	bool save(const String &p_key) const;
};
