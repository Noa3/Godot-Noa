/**************************************************************************/
/*  unity_line_converter.h                                                */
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

#include "unity_yaml.h"

#include "core/templates/hash_set.h"
#include "scene/3d/node_3d.h"
#include "scene/resources/material.h"

// Converts Unity's line-like components:
//  - Splines (a MonoBehaviour "SplineContainer" of the Splines package) into a Path3D with a Curve3D. If the Spline Kit
//    package is installed in the project, a SplinePath3D is used so that the tangent mode of every knot is kept.
//  - TrailRenderer (class 96) into a Trail3D.
//  - LineRenderer (class 120) into a RibbonLine3D of the Spline Kit package if it is installed. Without it, a plain
//    mesh is built (camera facing through a small shader) so that the line is still visible.
//
// Everything that cannot be carried over is added to the warnings (the import report).
class UnityLineConverter {
public:
	struct Inputs {
		const UnityYAML::Document *component = nullptr;
		Ref<Material> material; // Converted first material of the renderer, may be empty.
		String name; // Name of the GameObject, used in the report.
	};

	// True if the serialized fields of a MonoBehaviour look like the Splines package's SplineContainer.
	static bool is_spline_container(const Dictionary &p_fields);

	static Node3D *convert_spline_container(const Inputs &p_inputs, HashSet<String> *r_warnings);
	static Node3D *convert_trail(const Inputs &p_inputs, HashSet<String> *r_warnings);
	static Node3D *convert_line(const Inputs &p_inputs, HashSet<String> *r_warnings);
};
