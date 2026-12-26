/**************************************************************************/
/*  unity_particle_converter.h                                            */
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
#include "scene/resources/mesh.h"

// Converts the serialized data of a Unity ParticleSystem (class 198) and its ParticleSystemRenderer (class 199)
// into a GPUParticles3D with a ParticleProcessMaterial.
//
// If the "particle_system" module is present, a ParticleSystem3D (timeline with bursts, duration, rate over distance)
// is created instead of a plain GPUParticles3D. Properties that only exist in the extended ParticleProcessMaterial
// (cone, hemisphere, noise, ...) are set by name, so the importer also works without them and says so in the report.
//
// Everything that cannot be carried over is added to the warnings (the import report).
class UnityParticleConverter {
public:
	struct Inputs {
		const UnityYAML::Document *system = nullptr;
		const UnityYAML::Document *renderer = nullptr; // Optional.
		Ref<Material> material; // Converted material of the renderer, may be empty.
		String material_path; // ".mat" file, used to read the blend mode. May be empty.
		Ref<Mesh> mesh; // Mesh of the renderer in mesh mode.
		String name; // Name of the GameObject, used in the report.
	};

	// Returns the node for the system. It is a GPUParticles3D, or a Node3D holder with the particles as child when the
	// shape module is rotated (the process material cannot rotate its shape).
	static Node3D *convert(const Inputs &p_inputs, HashSet<String> *r_warnings);

	// Systems in local simulation space apply gravity in the space of the emitter, but Unity's gravity points down in the
	// world. Call this once on the finished tree: it turns the gravity of every such system into the emitter's space.
	static void apply_world_gravity(Node3D *p_node, const Transform3D &p_parent_global = Transform3D());
};
