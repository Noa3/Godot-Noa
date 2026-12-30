/**************************************************************************/
/*  unity_shader_graph.h                                                    */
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

#include "core/templates/hash_set.h"
#include "core/variant/variant.h"
#include "core/string/ustring.h"
#include "core/templates/vector.h"

// Reads a Unity Shader Graph (.shadergraph, the JSON files of Unity 2020 and later: one object per block, nodes and edges by id) and writes
// the same fragment function as a Godot spatial shader. Follows the edges back from Base Color, Alpha, Emission, Metallic and Smoothness
// through the common nodes (Property, Sample Texture 2D, UV, Tiling And Offset, Multiply, Add, Lerp, Blend, Split, Combine, Sub Graph, ...).
// A node that is not supported anywhere on that path makes the translation fail (the caller keeps the single picture of the old import and
// reports the node types), because stacking pictures without the graph's logic can look worse than one picture.
class UnityShaderGraph {
public:
	struct Uniform {
		String name; // The name in the Godot shader.
		String type; // float, vec2, vec3, vec4, color, sampler2D.
		String reference; // The property's reference name: the key in the material's m_Floats, m_Colors and m_TexEnvs.
		Variant default_value; // float, Vector2, Vector3, Vector4 (for vectors), Color.
		String default_texture_guid;
	};
	struct Result {
		bool ok = false;
		String code;
		Vector<Uniform> uniforms;
		HashSet<String> node_types; // Every node type the graph uses (for the import report).
		HashSet<String> unsupported; // Node types on the path to the outputs that could not be translated.
		String compile_error; // Set when the generated code was rejected by the shader compiler (the graph then counts as not translated).
		HashSet<String> ignored; // Outputs that are connected but not used (normal, occlusion, vertex stage ...).
	};

	// p_resolve_guid turns the guid of a sub graph into its file path (empty = not found).
	// p_keywords: the keywords the material has switched on (Keyword nodes follow them); null = the keywords' own defaults.
	static Result translate(const String &p_path, String (*p_resolve_guid)(const String &), const HashSet<String> *p_keywords = nullptr);
};
