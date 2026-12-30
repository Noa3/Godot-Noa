/**************************************************************************/
/*  unity_humanoid.h                                                      */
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

#include "core/object/ref_counted.h"
#include "core/variant/dictionary.h"
#include "editor/import/3d/resource_importer_scene.h"
#include "scene/resources/bone_map.h"

class Skeleton3D;

// Unity's "Rig > Animation Type > Humanoid" keeps the bone assignment in the model's .meta file
// (ModelImporter.humanDescription.human). This turns it into Godot's BoneMap with the humanoid profile, so that
// Godot's own retargeting (bone renamer, rest pose fixer) does the rest on import.
class UnityHumanoid {
public:
	// "Left Thumb Proximal" -> "LeftThumbMetacarpal" (Unity's thumb has no metacarpal slot, its proximal is Godot's metacarpal).
	// Returns an empty name for a Unity bone that has no counterpart in the Godot profile.
	static StringName godot_bone_name(const String &p_unity_human_name);

	// Reads humanDescription.human of a ModelImporter section. Only bones that exist in the skeleton are mapped.
	// r_mapped counts the mapped bones, r_unmapped lists Unity bones that were skipped (with the reason).
	static Ref<BoneMap> build_bone_map(const Dictionary &p_model_importer, const Skeleton3D *p_skeleton, int &r_mapped, Vector<String> &r_unmapped);

	// How many of the human bones in the meta file have a skeleton bone of that name (used to pick the right skeleton).
	static int count_matches(const Dictionary &p_model_importer, const Skeleton3D *p_skeleton);

	static bool is_humanoid(const Dictionary &p_model_importer);
};

// Fills in "retarget/bone_map" for the skeleton of a model whose .meta says Humanoid, unless the import settings
// already carry a bone map (a map made by hand always wins).
class UnityHumanoidPostImport : public EditorScenePostImportPlugin {
	GDCLASS(UnityHumanoidPostImport, EditorScenePostImportPlugin);

public:
	virtual void pre_process(Node *p_scene, const HashMap<StringName, Variant> &p_options) override;
};
