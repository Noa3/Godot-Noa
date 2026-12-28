/**************************************************************************/
/*  test_unity_lighting.h                                                 */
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

#include "../unity_import_report.h"
#include "../unity_lighting_converter.h"
#include "../unity_scene_converter.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "scene/3d/mesh_instance_3d.h"
#include "tests/test_macros.h"

namespace TestUnityLighting {

TEST_CASE("[UnityLighting] Light modes and indirect multiplier") {
	Vector<String> notes;
	DirectionalLight3D *realtime = memnew(DirectionalLight3D);
	Dictionary d = UnityYAML::parse_map("m_Lightmapping: 4\nm_BounceIntensity: 2\n");
	CHECK_FALSE(UnityLightingConverter::apply_light(realtime, d, notes));
	CHECK(realtime->get_bake_mode() == Light3D::BAKE_DYNAMIC); // Default until the scene gets a LightmapGI node.
	CHECK(realtime->get_param(Light3D::PARAM_INDIRECT_ENERGY) == doctest::Approx(2.0));

	OmniLight3D *mixed = memnew(OmniLight3D);
	CHECK(UnityLightingConverter::apply_light(mixed, UnityYAML::parse_map("m_Lightmapping: 1\nm_BounceIntensity: 0.5\n"), notes));
	CHECK(mixed->get_bake_mode() == Light3D::BAKE_DYNAMIC); // Baked Indirect: direct light stays real-time.
	CHECK(mixed->get_param(Light3D::PARAM_INDIRECT_ENERGY) == doctest::Approx(0.5));
	CHECK(notes.is_empty());

	OmniLight3D *baked = memnew(OmniLight3D);
	CHECK(UnityLightingConverter::apply_light(baked, UnityYAML::parse_map("m_Lightmapping: 2\n"), notes));
	CHECK(baked->get_bake_mode() == Light3D::BAKE_STATIC);
	CHECK(notes.size() == 1); // "also lights in real time" is reported.
	memdelete(realtime);
	memdelete(mixed);
	memdelete(baked);
}

TEST_CASE("[UnityLighting] Contribute GI, Receive GI and Scale In Lightmap") {
	Vector<String> notes;
	MeshInstance3D *mi = memnew(MeshInstance3D);
	Dictionary stat = UnityYAML::parse_map("m_StaticEditorFlags: 4294967295\n");
	UnityLightingConverter::apply_renderer(mi, stat, UnityYAML::parse_map("m_ReceiveGI: 1\nm_ScaleInLightmap: 4\n"), notes);
	CHECK(mi->get_gi_mode() == GeometryInstance3D::GI_MODE_STATIC);
	CHECK(mi->get_lightmap_scale() == GeometryInstance3D::LIGHTMAP_SCALE_4X);

	UnityLightingConverter::apply_renderer(mi, UnityYAML::parse_map("m_StaticEditorFlags: 0\n"), UnityYAML::parse_map("m_ScaleInLightmap: 1\n"), notes);
	CHECK(mi->get_gi_mode() == GeometryInstance3D::GI_MODE_DYNAMIC);

	UnityLightingConverter::apply_renderer(mi, stat, UnityYAML::parse_map("m_ScaleInLightmap: 0.25\n"), notes);
	CHECK(mi->get_lightmap_scale() == GeometryInstance3D::LIGHTMAP_SCALE_1X);
	CHECK(notes.size() == 1);
	memdelete(mi);
}

TEST_CASE("[UnityLighting] LightmapGI only for baked scenes") {
	Vector<String> notes;
	float indirect = 1.0f;
	Dictionary scene = UnityYAML::parse_map("m_GISettings:\n  m_BounceScale: 1.5\n  m_IndirectOutputScale: 2\n  m_EnableBakedLightmaps: 1\n");
	Dictionary lighting = UnityYAML::parse_map("m_PVRBounces: 4\nm_PVRSampleCount: 2048\nm_BakeResolution: 80\nm_LightmapMaxSize: 4096\nm_PVRDirectSampleCount: 32\n");
	// No baked light and no baked data: nothing to bake.
	CHECK(UnityLightingConverter::make_lightmap_gi(scene, lighting, false, notes, indirect) == nullptr);

	LightmapGI *gi = UnityLightingConverter::make_lightmap_gi(scene, lighting, true, notes, indirect);
	REQUIRE(gi != nullptr);
	CHECK(gi->get_bounces() == 4);
	CHECK(gi->get_bounce_indirect_energy() == doctest::Approx(1.5));
	CHECK(gi->get_bake_quality() == LightmapGI::BAKE_QUALITY_ULTRA);
	CHECK(gi->get_texel_scale() == doctest::Approx(2.0));
	CHECK(gi->get_max_texture_size() == 4096);
	CHECK(indirect == doctest::Approx(2.0));
	CHECK(notes.size() >= 2); // Sample counts and the "no bake was started" note.
	memdelete(gi);

	Dictionary off = UnityYAML::parse_map("m_GISettings:\n  m_EnableBakedLightmaps: 0\n");
	CHECK(UnityLightingConverter::make_lightmap_gi(off, Dictionary(), true, notes, indirect) == nullptr);
}

TEST_CASE("[SceneTree][UnityLighting] Scene with a baked light, probes and a lighting settings asset") {
	UnityImportReport::reset_for_tests(); // No report file next to the engine.
	const String dir = OS::get_singleton()->get_cache_path().path_join("unity_lighting_test");
	DirAccess::make_dir_recursive_absolute(dir);
	const String scene = dir.path_join("Test.unity");
	Ref<FileAccess> f = FileAccess::open(scene, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
			"--- !u!157 &1\nLightmapSettings:\n  m_GISettings:\n    m_BounceScale: 1\n    m_IndirectOutputScale: 3\n    m_EnableBakedLightmaps: 1\n  m_LightingDataAsset: {fileID: 0}\n"
			"--- !u!1 &10\nGameObject:\n  m_Component:\n  - component: {fileID: 11}\n  - component: {fileID: 12}\n  m_Layer: 0\n  m_Name: Sun\n  m_StaticEditorFlags: 0\n"
			"--- !u!4 &11\nTransform:\n  m_GameObject: {fileID: 10}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n"
			"--- !u!108 &12\nLight:\n  m_GameObject: {fileID: 10}\n  m_Type: 1\n  m_Intensity: 1\n  m_Lightmapping: 2\n  m_BounceIntensity: 1.5\n"
			"--- !u!1 &30\nGameObject:\n  m_Component:\n  - component: {fileID: 31}\n  - component: {fileID: 32}\n  m_Layer: 0\n  m_Name: Lamp\n"
			"--- !u!4 &31\nTransform:\n  m_GameObject: {fileID: 30}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n"
			"--- !u!108 &32\nLight:\n  m_GameObject: {fileID: 30}\n  m_Type: 2\n  m_Intensity: 1\n  m_Lightmapping: 4\n"
			"--- !u!1 &20\nGameObject:\n  m_Component:\n  - component: {fileID: 21}\n  - component: {fileID: 22}\n  m_Layer: 0\n  m_Name: Probes\n"
			"--- !u!4 &21\nTransform:\n  m_GameObject: {fileID: 20}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n"
			"--- !u!220 &22\nLightProbeGroup:\n  m_GameObject: {fileID: 20}\n  m_SourcePositions:\n  - {x: 1, y: 2, z: 3}\n  - {x: 0, y: 0, z: 0}\n");
	f.unref();

	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file(scene, warnings);
	REQUIRE(root != nullptr);
	LightmapGI *gi = Object::cast_to<LightmapGI>(root->find_child("LightmapGI", true, false));
	REQUIRE(gi != nullptr);
	DirectionalLight3D *sun = Object::cast_to<DirectionalLight3D>(root->find_child("Sun", true, false));
	REQUIRE(sun != nullptr);
	CHECK(sun->get_bake_mode() == Light3D::BAKE_STATIC);
	CHECK(sun->get_param(Light3D::PARAM_INDIRECT_ENERGY) == doctest::Approx(4.5)); // 1.5 x Indirect Intensity 3.
	OmniLight3D *lamp = Object::cast_to<OmniLight3D>(root->find_child("Lamp", true, false));
	REQUIRE(lamp != nullptr);
	CHECK(lamp->get_bake_mode() == Light3D::BAKE_DISABLED); // Realtime light in a scene with a LightmapGI node.
	CHECK_FALSE(lamp->has_meta("_unity_realtime_light"));
	LightmapProbe *probe = Object::cast_to<LightmapProbe>(root->find_child("Probe0", true, false));
	REQUIRE(probe != nullptr);
	CHECK(probe->get_position().is_equal_approx(Vector3(1, 2, -3)));
	memdelete(root);
	DirAccess::remove_file_or_error(scene);
}

} // namespace TestUnityLighting
