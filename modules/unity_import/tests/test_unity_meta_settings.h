/**************************************************************************/
/*  test_unity_meta_settings.h                                            */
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

#include "../unity_humanoid.h"
#include "../unity_import_report.h"
#include "../unity_meta_settings.h"
#include "../unity_yaml.h"

#include "scene/resources/skeleton_profile.h"
#include "tests/test_macros.h"

namespace TestUnityMetaSettings {

TEST_CASE("[UnityMetaSettings] Texture settings") {
	const String meta =
			"TextureImporter:\n"
			"  mipmaps:\n"
			"    enableMipMap: 1\n"
			"    sRGBTexture: 0\n"
			"  maxTextureSize: 512\n"
			"  alphaIsTransparency: 1\n"
			"  textureType: 1\n"
			"  textureSettings:\n"
			"    filterMode: 0\n"
			"    wrapU: 1\n";
	Dictionary importer = Dictionary(UnityYAML::parse_map(meta)["TextureImporter"]);
	HashMap<StringName, Variant> params;
	Vector<String> notes;
	UnityMetaSettings::map_texture(importer, params, notes);
	CHECK(int(params["compress/normal_map"]) == 1);
	CHECK(bool(params["mipmaps/generate"]) == true);
	CHECK(int(params["process/size_limit"]) == 512);
	CHECK(bool(params["process/fix_alpha_border"]) == true);
	CHECK(notes.size() == 2); // Point filter and wrap mode have no per-texture counterpart.
}

TEST_CASE("[UnityMetaSettings] Sprite texture is 2D") {
	Dictionary importer = Dictionary(UnityYAML::parse_map("TextureImporter:\n  textureType: 8\n  spriteMode: 2\n  spritePixelsToUnits: 32\n  mipmaps:\n    enableMipMap: 0\n")["TextureImporter"]);
	HashMap<StringName, Variant> params;
	Vector<String> notes;
	UnityMetaSettings::map_texture(importer, params, notes);
	CHECK(int(params["compress/mode"]) == 0);
	CHECK(bool(params["mipmaps/generate"]) == false);
	CHECK(notes.size() == 2); // Slices and pixels per unit.
}

TEST_CASE("[UnityMetaSettings] Audio and model settings") {
	Dictionary audio = Dictionary(UnityYAML::parse_map("AudioImporter:\n  forceToMono: 1\n  defaultSettings:\n    compressionFormat: 2\n")["AudioImporter"]);
	HashMap<StringName, Variant> params;
	Vector<String> notes;
	UnityMetaSettings::map_audio(audio, "wav", params, notes);
	CHECK(bool(params["force/mono"]) == true);
	CHECK(int(params["compress/mode"]) == 1);

	Dictionary model = Dictionary(UnityYAML::parse_map("ModelImporter:\n  animationType: 0\n  meshes:\n    globalScale: 0.01\n")["ModelImporter"]);
	HashMap<StringName, Variant> mparams;
	Vector<String> mnotes;
	UnityMetaSettings::map_model(model, mparams, mnotes);
	CHECK(double(mparams["nodes/root_scale"]) == doctest::Approx(0.01));
	CHECK(bool(mparams["animation/import"]) == false);
}

TEST_CASE("[UnityImportReport] Counts add up and summary mode hides names") {
	UnityImportReport::reset_for_tests();
	UnityImportReport::begin_file("res://Assets/Secret/Boss.prefab");
	UnityImportReport::count("component:Animator", 2);
	UnityImportReport::count("shader:custom shader replaced by StandardMaterial3D");
	UnityImportReport::end_file();
	UnityImportReport::begin_file("res://Assets/Other.prefab");
	UnityImportReport::count("component:Animator");
	UnityImportReport::end_file();

	const String full = UnityImportReport::build_markdown(false);
	CHECK(full.contains("| 3 | 2 | Animator |"));
	CHECK(full.contains("Assets/Secret/Boss.prefab"));
	const String summary = UnityImportReport::build_markdown(true);
	CHECK(summary.contains("| 3 | 2 | Animator |"));
	CHECK_FALSE(summary.contains("Secret"));
	CHECK_FALSE(summary.contains("Boss"));
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[UnityImportReport] Messages lose asset names") {
	CHECK(UnityImportReport::normalize_message("Texture could not be loaded: res://Assets/a.png") == "Texture could not be loaded");
	CHECK(UnityImportReport::normalize_message("Component Foo on 'Hero' is not supported") == "Component Foo on '...' is not supported");
}

TEST_CASE("[UnityHumanoid] Unity avatar slot names become Godot humanoid profile names") {
	CHECK(UnityHumanoid::godot_bone_name("Hips") == StringName("Hips"));
	CHECK(UnityHumanoid::godot_bone_name("LeftUpperArm") == StringName("LeftUpperArm"));
	CHECK(UnityHumanoid::godot_bone_name("Left Index Proximal") == StringName("LeftIndexProximal"));
	CHECK(UnityHumanoid::godot_bone_name("Right Little Distal") == StringName("RightLittleDistal"));
	// Unity's thumb has no metacarpal: its three bones are Godot's metacarpal, proximal and distal.
	CHECK(UnityHumanoid::godot_bone_name("Left Thumb Proximal") == StringName("LeftThumbMetacarpal"));
	CHECK(UnityHumanoid::godot_bone_name("Left Thumb Intermediate") == StringName("LeftThumbProximal"));
	CHECK(UnityHumanoid::godot_bone_name("Right Thumb Distal") == StringName("RightThumbDistal"));
	CHECK(UnityHumanoid::godot_bone_name("") == StringName());

	// Every slot of Unity's avatar that has a Godot counterpart exists in the profile.
	Ref<SkeletonProfileHumanoid> profile;
	profile.instantiate();
	const char *slots[] = { "Hips", "Spine", "Chest", "UpperChest", "Neck", "Head", "Left Eye", "Right Eye", "Jaw", "Left Shoulder", "Left Upper Arm",
		"Left Lower Arm", "Left Hand", "Left Upper Leg", "Left Lower Leg", "Left Foot", "Left Toes", "Left Thumb Proximal", "Left Thumb Intermediate",
		"Left Thumb Distal", "Left Index Proximal", "Left Index Intermediate", "Left Index Distal", "Left Middle Proximal", "Left Ring Distal",
		"Left Little Intermediate", "Right Hand", "Right Toes" };
	for (const char *slot : slots) {
		INFO(slot);
		CHECK(profile->find_bone(UnityHumanoid::godot_bone_name(slot)) >= 0);
	}
}

} // namespace TestUnityMetaSettings
