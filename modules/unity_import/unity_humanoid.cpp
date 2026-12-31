/**************************************************************************/
/*  unity_humanoid.cpp                                                    */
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

#include "unity_humanoid.h"

#include "unity_import_report.h"
#include "unity_project.h"
#include "unity_yaml.h"

#include "core/io/file_access.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/resources/skeleton_profile.h"

namespace {

Dictionary human_entry(const Variant &p_v) {
	return p_v.get_type() == Variant::DICTIONARY ? Dictionary(p_v) : Dictionary();
}

Array human_list(const Dictionary &p_model_importer) {
	Variant desc = p_model_importer.get("humanDescription", Variant());
	if (desc.get_type() != Variant::DICTIONARY) {
		return Array();
	}
	Variant human = Dictionary(desc).get("human", Variant());
	return human.get_type() == Variant::ARRAY ? Array(human) : Array();
}

// Unity "Left Index Proximal" has the side first; Godot writes the same words without spaces.
String squash(const String &p_name) {
	return p_name.replace(" ", "");
}

} // namespace

bool UnityHumanoid::is_humanoid(const Dictionary &p_model_importer) {
	return UnityYAML::to_int(p_model_importer.get("animationType", 2), 2) == 3 && !human_list(p_model_importer).is_empty();
}

StringName UnityHumanoid::godot_bone_name(const String &p_unity_human_name) {
	String name = squash(p_unity_human_name);
	if (name.is_empty()) {
		return StringName();
	}
	// Thumbs: Unity Proximal/Intermediate/Distal are Godot Metacarpal/Proximal/Distal.
	if (name.contains("Thumb")) {
		if (name.ends_with("Proximal")) {
			return StringName(name.substr(0, name.length() - 8) + "Metacarpal");
		}
		if (name.ends_with("Intermediate")) {
			return StringName(name.substr(0, name.length() - 12) + "Proximal");
		}
		return StringName(name);
	}
	// Everything else shares the name: Hips, Spine, Chest, UpperChest, Neck, Head, LeftEye, Jaw, LeftShoulder, LeftUpperArm,
	// LeftLowerArm, LeftHand, LeftUpperLeg, LeftLowerLeg, LeftFoot, LeftToes, finger bones.
	return StringName(name);
}

int UnityHumanoid::count_matches(const Dictionary &p_model_importer, const Skeleton3D *p_skeleton) {
	int n = 0;
	const Array list = human_list(p_model_importer);
	for (int i = 0; i < list.size(); i++) {
		const String bone = human_entry(list[i]).get("boneName", "");
		if (!bone.is_empty() && p_skeleton->find_bone(bone) >= 0) {
			n++;
		}
	}
	return n;
}

Ref<BoneMap> UnityHumanoid::build_bone_map(const Dictionary &p_model_importer, const Skeleton3D *p_skeleton, int &r_mapped, Vector<String> &r_unmapped) {
	r_mapped = 0;
	Ref<SkeletonProfileHumanoid> profile;
	profile.instantiate();
	Ref<BoneMap> map;
	map.instantiate();
	map->set_profile(profile);

	const Array list = human_list(p_model_importer);
	for (int i = 0; i < list.size(); i++) {
		const Dictionary e = human_entry(list[i]);
		const String bone = e.get("boneName", "");
		const String human = e.get("humanName", "");
		if (bone.is_empty() || human.is_empty()) {
			continue; // Unity lists every human slot; unassigned ones have an empty boneName.
		}
		const StringName target = godot_bone_name(human);
		if (profile->find_bone(target) < 0) {
			r_unmapped.push_back(human + ": no counterpart in Godot's humanoid profile");
			continue;
		}
		if (p_skeleton->find_bone(bone) < 0) {
			r_unmapped.push_back(human + ": bone '" + bone + "' is not in the imported skeleton");
			continue;
		}
		map->set_skeleton_bone_name(target, bone);
		r_mapped++;
	}
	return map;
}

void UnityHumanoidPostImport::pre_process(Node *p_scene, const HashMap<StringName, Variant> &p_options) {
	if (!UnityImportReport::is_active() || source_file.is_empty() || !FileAccess::exists(source_file + ".meta")) {
		return;
	}
	const Dictionary meta = UnityProject::get_meta(source_file);
	Variant mi = meta.get("ModelImporter", Variant());
	if (mi.get_type() != Variant::DICTIONARY || !UnityHumanoid::is_humanoid(mi)) {
		return;
	}
	const Dictionary importer = mi;

	// The skeleton that carries most of the named bones is the character's skeleton.
	TypedArray<Node> skeletons = p_scene->find_children("*", "Skeleton3D", true, false);
	Skeleton3D *best = nullptr;
	int best_count = 0;
	for (int i = 0; i < skeletons.size(); i++) {
		Skeleton3D *s = Object::cast_to<Skeleton3D>(skeletons[i]);
		const int c = UnityHumanoid::count_matches(importer, s);
		if (c > best_count) {
			best_count = c;
			best = s;
		}
	}
	UnityImportReport::begin_file(source_file);
	if (!best) {
		UnityImportReport::count("humanoid:no skeleton in the model matches the humanDescription (nothing mapped)");
		UnityImportReport::end_file();
		return;
	}

	Variant sub_v = p_options.has("_subresources") ? p_options["_subresources"] : Variant();
	if (sub_v.get_type() != Variant::DICTIONARY) {
		UnityImportReport::end_file();
		return;
	}
	Dictionary subresources = sub_v; // Shared by reference with the importer, which reads "nodes" after this step.
	Dictionary nodes = subresources.get("nodes", Dictionary());
	const String key = "PATH:" + String(p_scene->get_path_to(best));
	Dictionary node_settings = nodes.get(key, Dictionary());
	if (node_settings.get("retarget/bone_map", Variant()).get_type() == Variant::OBJECT) {
		UnityImportReport::count("humanoid:the skeleton already has a Bone Map set by hand (kept)");
		UnityImportReport::end_file();
		return;
	}
	int mapped = 0;
	Vector<String> unmapped;
	Ref<BoneMap> map = UnityHumanoid::build_bone_map(importer, best, mapped, unmapped);
	node_settings["retarget/bone_map"] = map;
	nodes[key] = node_settings;
	subresources["nodes"] = nodes;

	UnityImportReport::count(vformat("humanoid:%d humanoid bones mapped from the Unity avatar", mapped));
	for (const String &u : unmapped) {
		UnityImportReport::count("humanoid:skipped " + u);
	}
	UnityImportReport::end_file();
}
