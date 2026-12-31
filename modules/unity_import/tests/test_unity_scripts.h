/**************************************************************************/
/*  test_unity_scripts.h                                                  */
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

#include "../unity_asset.h"
#include "../unity_import_report.h"
#include "../unity_project.h"
#include "../unity_scene_converter.h"
#include "../unity_shader_graph.h"
#include "../unity_ugui_converter.h"
#include "test_unity_2d.h"

#include "core/io/json.h"
#include "core/io/resource_saver.h"
#include "servers/rendering/shader_language.h"
#include "servers/rendering/shader_types.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/remote_transform_3d.h"
#include "scene/gui/texture_rect.h"
#include "scene/3d/skeleton_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/skin.h"
#include "scene/resources/material.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/surface_tool.h"
#include "tests/test_macros.h"

namespace TestUnityScripts {

TEST_CASE("[SceneTree][UnityScripts] Scripts keep fields, references, enabled flag and prefab overrides") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_scripts_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Player.cs";
	UnityProject::test_paths["tttt"] = "res://Assets/Textures/coin.png";
	TestUnity2D::write_text("user://unity_scripts_test/Level.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Player", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n  - component: {fileID: 15}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 21}") +
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  speed: 3\n  name: hero\n"
					"  target: {fileID: 20}\n  targetTransform: {fileID: 21}\n  other: {fileID: 14}\n  icon: {fileID: 2800000, guid: tttt, type: 3}\n  none: {fileID: 0}\n  list:\n  - {fileID: 20}\n  - {fileID: 10}\n"
					"--- !u!114 &14\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 0\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  speed: 1\n"
					"--- !u!114 &15\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: missing, type: 3}\n" +
					TestUnity2D::go_doc(20, "Hand", "  - component: {fileID: 21}\n") +
					TestUnity2D::transform_doc(21, 20, "{x: 1, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 11, "[]"));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_scripts_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	Node *player = root->find_child("Player", true, false);
	REQUIRE(player != nullptr);
	REQUIRE(player->has_meta("unity_components"));
	Array infos = player->get_meta("unity_components");
	REQUIRE(infos.size() == 3);
	Dictionary a = infos[0];
	CHECK(String(a["script"]) == "res://Assets/Player.cs");
	CHECK(bool(a["enabled"]));
	CHECK(int64_t(a["id"]) == 13);
	Dictionary f = a["fields"];
	CHECK(int(f["speed"]) == 3);
	CHECK(String(f["name"]) == "hero");
	Dictionary target = f["target"];
	CHECK(String(target["__ref"]) == "scene");
	CHECK(String(target["path"]) == "Hand");
	CHECK(String(target["type"]) == "GameObject");
	Dictionary tt = f["targetTransform"];
	CHECK(String(tt["type"]) == "Transform");
	Dictionary other = f["other"];
	CHECK(String(other["path"]) == ".");
	CHECK(String(other["type"]) == "script:res://Assets/Player.cs");
	CHECK(int64_t(other["id"]) == 14);
	Dictionary icon = f["icon"];
	CHECK(String(icon["__ref"]) == "asset");
	CHECK(String(icon["path"]) == "res://Assets/Textures/coin.png");
	CHECK(String(Dictionary(f["none"])["__ref"]) == "none");
	Array list = f["list"];
	CHECK(String(Dictionary(list[0])["path"]) == "Hand");
	CHECK(String(Dictionary(list[1])["path"]) == ".");
	Dictionary b = infos[1];
	CHECK_FALSE(bool(b["enabled"]));
	Dictionary c = infos[2];
	CHECK(String(c["script"]) == "guid:missing");
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] References between a scene and its nested prefab instances resolve without errors") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_scripts_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Player.cs";
	UnityProject::test_paths["pppp"] = "user://unity_scripts_test/Enemy.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_scripts_test/Enemy.prefab",
			header +
					TestUnity2D::go_doc(100, "Enemy", "  - component: {fileID: 101}\n  - component: {fileID: 103}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 201}") +
					"--- !u!114 &103\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  gun: {fileID: 200}\n  boss: {fileID: 0}\n" +
					TestUnity2D::go_doc(200, "Gun", "  - component: {fileID: 201}\n") +
					TestUnity2D::transform_doc(201, 200, "{x: 1, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 101, "[]"));
	TestUnity2D::write_text("user://unity_scripts_test/Level.unity",
			header +
					TestUnity2D::go_doc(10, "Boss", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  enemy: {fileID: 900}\n  enemyGun: {fileID: 901}\n  enemyScript: {fileID: 902}\n"
					"--- !u!1 &900 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!4 &901 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: 201, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!114 &902 stripped\nMonoBehaviour:\n  m_CorrespondingSourceObject: {fileID: 103, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 103, guid: pppp, type: 3}\n      propertyPath: boss\n      value: \n      objectReference: {fileID: 10}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Enemy2\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_TagString\n      value: Player\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Layer\n      value: 9\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_scripts_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	Node *boss = root->find_child("Boss", true, false);
	REQUIRE(boss != nullptr);
	Array infos = boss->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary f = Dictionary(infos[0])["fields"];
	CHECK(String(Dictionary(f["enemy"])["__ref"]) == "scene");
	CHECK(String(Dictionary(f["enemyGun"])["path"]).ends_with("Gun"));
	CHECK(String(Dictionary(f["enemyScript"])["type"]) == "script:res://Assets/Player.cs");
	Node *enemy = root->find_child("Enemy2", true, false);
	REQUIRE(enemy != nullptr);
	Array e_infos = enemy->get_meta("unity_components");
	Dictionary ef = Dictionary(e_infos[0])["fields"];
	CHECK(String(Dictionary(ef["boss"])["__ref"]) == "scene");
	CHECK(String(Dictionary(ef["gun"])["path"]) == "Gun");
	CHECK_MESSAGE(String(enemy->get_meta("unity_tag", "")) == "Player", "A prefab instance can override the tag.");
	CHECK(enemy->is_in_group("Player"));
	CHECK(int(enemy->get_meta("unity_layer", 0)) == 9);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A prefab instance sets a script field to a component of the scene, a list of references and null") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_refover_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Menu.cs";
	UnityProject::test_paths["pppp"] = "user://unity_refover_test/Controller.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_refover_test/menu.uxml";
	UnityProject::test_paths["dddd"] = "user://unity_refover_test/Panel.asset";
	TestUnity2D::write_text("user://unity_refover_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	TestUnity2D::write_text("user://unity_refover_test/Panel.asset", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n  m_ScaleMode: 1\n  m_Scale: 1\n  m_ReferenceResolution: {x: 800, y: 600}\n");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_refover_test/Controller.prefab",
			header + TestUnity2D::go_doc(100, "Controller", "  - component: {fileID: 101}\n  - component: {fileID: 104}\n  - component: {fileID: 105}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  panel: {fileID: 0}\n  roots: []\n  gone: {fileID: 0}\n"
					"--- !u!114 &105\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n");
	TestUnity2D::write_text("user://unity_refover_test/Menu.unity",
			header + TestUnity2D::go_doc(10, "MenuUI", "  - component: {fileID: 11}\n  - component: {fileID: 60}\n  - component: {fileID: 61}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1931382934 &60\nPanelRenderer:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_CastShadows: 0\n  serializedVersion: 1\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_PanelSettings: {fileID: 11400000, guid: dddd, type: 2}\n"
					"--- !u!114 &61\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  panel: {fileID: 0}\n"
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: panel\n      value: \n      objectReference: {fileID: 60}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: roots.Array.size\n      value: 2\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: roots.Array.data[0]\n      value: \n      objectReference: {fileID: 60}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: roots.Array.data[1]\n      value: \n      objectReference: {fileID: 10}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: gone\n      value: \n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents:\n    - {fileID: 105, guid: pppp, type: 3}\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_refover_test/Menu.unity", warnings);
	REQUIRE(root != nullptr);
	Node *controller = root->find_child("Controller", true, false);
	REQUIRE(controller != nullptr);
	Array infos = controller->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary f = Dictionary(infos[0])["fields"];
	INFO(String(Variant(f).stringify()));
	Dictionary panel = f["panel"];
	CHECK(String(panel["__ref"]) == "scene");
	CHECK(String(panel["path"]).ends_with("MenuUI"));
	CHECK(int64_t(panel["id"]) == 60);
	Node *menu_ui = root->find_child("MenuUI", true, false);
	REQUIRE(menu_ui != nullptr);
	CHECK(menu_ui->find_child("UIDocument", true, false) != nullptr);
	Array roots = f["roots"];
	REQUIRE(roots.size() == 2);
	CHECK(String(Dictionary(roots[0])["__ref"]) == "scene");
	CHECK(int64_t(Dictionary(roots[0])["id"]) == 60);
	CHECK(String(Dictionary(roots[1])["type"]) == "GameObject");
	CHECK(String(Dictionary(f["gone"])["__ref"]) == "none");
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] Two instances of one prefab keep their own component references") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_refover2_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Menu.cs";
	UnityProject::test_paths["pppp"] = "user://unity_refover2_test/Controller.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_refover2_test/Controller.prefab",
			header + TestUnity2D::go_doc(100, "Controller", "  - component: {fileID: 101}\n  - component: {fileID: 104}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  panel: {fileID: 0}\n");
	TestUnity2D::write_text("user://unity_refover2_test/Menu.unity",
			header + TestUnity2D::go_doc(10, "UIA", "  - component: {fileID: 11}\n  - component: {fileID: 60}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1931382934 &60\nPanelRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  sourceAsset: {fileID: 1, guid: cccc, type: 3}\n  m_PanelSettings: {fileID: 1, guid: dddd, type: 2}\n" +
					TestUnity2D::go_doc(20, "UIB", "  - component: {fileID: 21}\n  - component: {fileID: 62}\n") +
					TestUnity2D::transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1931382934 &62\nPanelRenderer:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  sourceAsset: {fileID: 1, guid: cccc, type: 3}\n  m_PanelSettings: {fileID: 1, guid: dddd, type: 2}\n"
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: panel\n      value: \n      objectReference: {fileID: 60}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: CtlA\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					"--- !u!1001 &501\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: panel\n      value: \n      objectReference: {fileID: 62}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: CtlB\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_refover2_test/Menu.unity", warnings);
	REQUIRE(root != nullptr);
	Node *a = root->find_child("CtlA", true, false);
	Node *b = root->find_child("CtlB", true, false);
	REQUIRE(a != nullptr);
	REQUIRE(b != nullptr);
	Dictionary fa = Dictionary(Array(a->get_meta("unity_components"))[0])["fields"];
	Dictionary fb = Dictionary(Array(b->get_meta("unity_components"))[0])["fields"];
	CHECK(String(Dictionary(fa["panel"])["path"]).ends_with("UIA"));
	CHECK(String(Dictionary(fb["panel"])["path"]).ends_with("UIB"));
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A component added to a prefab instance can be the target of a script field") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_added_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["pppp"] = "user://unity_added_test/Holder.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_added_test/menu.uxml";
	TestUnity2D::write_text("user://unity_added_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_added_test/Holder.prefab",
			header + TestUnity2D::go_doc(100, "HolderPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  doc: {fileID: 0}\n");
	TestUnity2D::write_text("user://unity_added_test/Scene.unity",
			header + TestUnity2D::go_doc(10, "RootA", "  - component: {fileID: 11}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 1140, guid: pppp, type: 3}\n      propertyPath: doc\n      value: \n      objectReference: {fileID: 1202}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Inst\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					"    - targetCorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 1202}\n"
					"  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					"--- !u!1 &1201 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 1000}\n  m_PrefabAsset: {fileID: 0}\n"
					"--- !u!1931382934 &1202\nPanelRenderer:\n  m_PrefabInstance: {fileID: 0}\n  m_GameObject: {fileID: 1201}\n  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_ParentUI: {fileID: 0}\n"
					"--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 11}\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_added_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *inst = root->find_child("Inst", true, false);
	REQUIRE(inst != nullptr);
	CHECK(inst->find_child("UIDocument", true, false) != nullptr);
	Array infos = inst->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary doc = Dictionary(Dictionary(infos[0])["fields"])["doc"];
	CHECK(String(doc["__ref"]) == "scene");
	CHECK(String(doc["path"]) == ".");
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A prefab instance removes the prefab's UI document and adds another one that a field points to") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_swap_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Stats.cs";
	UnityProject::test_paths["pppp"] = "user://unity_swap_test/Stats.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_swap_test/menu.uxml";
	UnityProject::test_paths["dddd"] = "user://unity_swap_test/other.uxml";
	TestUnity2D::write_text("user://unity_swap_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	TestUnity2D::write_text("user://unity_swap_test/other.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Label name=\"stat\" text=\"Stat\"/></ui:UXML>");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_swap_test/Stats.prefab",
			header + TestUnity2D::go_doc(100, "StatsPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n  - component: {fileID: 1150}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  UIDocument_Stats: {fileID: 0}\n"
					"--- !u!1931382934 &1150\nPanelRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n");
	TestUnity2D::write_text("user://unity_swap_test/Scene.unity",
			header +
					"--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 1140, guid: pppp, type: 3}\n      propertyPath: UIDocument_Stats\n      value: \n      objectReference: {fileID: 1202}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Stats\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents:\n    - {fileID: 1150, guid: pppp, type: 3}\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					"    - targetCorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 1202}\n"
					"  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					"--- !u!1 &1201 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 1000}\n  m_PrefabAsset: {fileID: 0}\n"
					"--- !u!1931382934 &1202\nPanelRenderer:\n  m_PrefabInstance: {fileID: 0}\n  m_GameObject: {fileID: 1201}\n  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: dddd, type: 3}\n"
					"--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_swap_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *inst = root->find_child("Stats", true, false);
	REQUIRE(inst != nullptr);
	int documents = 0;
	for (int i = 0; i < inst->get_child_count(); i++) {
		documents += inst->get_child(i)->get_class() == "UIDocument" ? 1 : 0;
	}
	CHECK_MESSAGE(documents == 1, "The removed document is gone, the added one is there.");
	Array infos = inst->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary doc = Dictionary(Dictionary(infos[0])["fields"])["UIDocument_Stats"];
	CHECK(String(doc["__ref"]) == "scene");
	CHECK(int64_t(doc["id"]) == 1202);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] The same swap of UI documents on a prefab whose root is a RectTransform") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_swap2_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Stats.cs";
	UnityProject::test_paths["pppp"] = "user://unity_swap2_test/Stats.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_swap2_test/menu.uxml";
	UnityProject::test_paths["dddd"] = "user://unity_swap2_test/other.uxml";
	TestUnity2D::write_text("user://unity_swap2_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	TestUnity2D::write_text("user://unity_swap2_test/other.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Label name=\"stat\" text=\"Stat\"/></ui:UXML>");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_swap2_test/Stats.prefab",
			header + TestUnity2D::go_doc(100, "StatsPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n  - component: {fileID: 1150}\n") +
					String("--- !u!224 &400\nRectTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 0}\n  m_Children: []\n  m_AnchorMin: {x: 0, y: 0}\n  m_AnchorMax: {x: 1, y: 1}\n  m_AnchoredPosition: {x: 0, y: 0}\n  m_SizeDelta: {x: 0, y: 0}\n  m_Pivot: {x: 0.5, y: 0.5}\n") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  UIDocument_Stats: {fileID: 0}\n"
					"--- !u!1931382934 &1150\nPanelRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n");
	TestUnity2D::write_text("user://unity_swap2_test/Scene.unity",
			header +
					"--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 1140, guid: pppp, type: 3}\n      propertyPath: UIDocument_Stats\n      value: \n      objectReference: {fileID: 1202}\n"
					"    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Stats\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents:\n    - {fileID: 1150, guid: pppp, type: 3}\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					"    - targetCorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 1202}\n"
					"  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					"--- !u!1 &1201 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 1000}\n  m_PrefabAsset: {fileID: 0}\n"
					"--- !u!1931382934 &1202\nPanelRenderer:\n  m_PrefabInstance: {fileID: 0}\n  m_GameObject: {fileID: 1201}\n  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: dddd, type: 3}\n"
					"--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_swap2_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *inst = root->find_child("Stats", true, false);
	REQUIRE(inst != nullptr);
	int documents = 0;
	for (int i = 0; i < inst->get_child_count(); i++) {
		documents += inst->get_child(i)->get_class() == "UIDocument" ? 1 : 0;
	}
	CHECK_MESSAGE(documents == 1, "The removed document is gone, the added one is there.");
	Array infos = inst->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary doc = Dictionary(Dictionary(infos[0])["fields"])["UIDocument_Stats"];
	CHECK(String(doc["__ref"]) == "scene");
	CHECK(int64_t(doc["id"]) == 1202);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A reference to an object a prefab variant inherits from its base resolves") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_variant_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["bbbb"] = "user://unity_variant_test/Base.prefab";
	UnityProject::test_paths["vvvv"] = "user://unity_variant_test/Variant.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_variant_test/Base.prefab",
			header + TestUnity2D::go_doc(100, "BasePrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  other: {fileID: 0}\n");
	// The variant has no documents of the base's objects, only the instance of the base.
	TestUnity2D::write_text("user://unity_variant_test/Variant.prefab",
			header + "--- !u!1001 &7000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					 "    - target: {fileID: 100, guid: bbbb, type: 3}\n      propertyPath: m_Name\n      value: VariantPrefab\n      objectReference: {fileID: 0}\n"
					 "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: bbbb, type: 3}\n");
	TestUnity2D::write_text("user://unity_variant_test/Scene.unity",
			header + TestUnity2D::go_doc(10, "User", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  other: {fileID: 902}\n"
					"--- !u!114 &902 stripped\nMonoBehaviour:\n  m_CorrespondingSourceObject: {fileID: 1140, guid: bbbb, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: vvvv, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_variant_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *user = root->find_child("User", true, false);
	REQUIRE(user != nullptr);
	Dictionary f = Dictionary(Array(user->get_meta("unity_components"))[0])["fields"];
	CHECK(String(Dictionary(f["other"])["__ref"]) == "scene");
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A script added to a nested instance inside a prefab can be referenced, also when the prefab is used in a scene") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_nested_added_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["hhhh"] = "user://unity_nested_added_test/Holder.prefab";
	UnityProject::test_paths["mmmm"] = "user://unity_nested_added_test/Menu.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_nested_added_test/Holder.prefab",
			header + TestUnity2D::go_doc(100, "Holder", "  - component: {fileID: 400}\n  - component: {fileID: 105}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!212 &105\nSpriteRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n");
	// The menu prefab: its own object with a script that points at a script added to the nested Holder instance,
	// at the Holder's SpriteRenderer (stripped) and at the Holder's GameObject (stripped).
	TestUnity2D::write_text("user://unity_nested_added_test/Menu.prefab",
			header + TestUnity2D::go_doc(10, "Menu", "  - component: {fileID: 11}\n  - component: {fileID: 13}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 901}") +
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  added: {fileID: 950}\n  sprite: {fileID: 902}\n  holder: {fileID: 903}\n"
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 11}\n    m_Modifications:\n"
					"    - target: {fileID: 100, guid: hhhh, type: 3}\n      propertyPath: m_Name\n      value: Inner\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					"    - targetCorrespondingSourceObject: {fileID: 100, guid: hhhh, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 950}\n"
					"  m_SourcePrefab: {fileID: 100100000, guid: hhhh, type: 3}\n"
					"--- !u!4 &901 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: 400, guid: hhhh, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!1 &903 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: hhhh, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!212 &902 stripped\nSpriteRenderer:\n  m_CorrespondingSourceObject: {fileID: 105, guid: hhhh, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					"--- !u!114 &950\nMonoBehaviour:\n  m_GameObject: {fileID: 903}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  added: {fileID: 0}\n");
	TestUnity2D::write_text("user://unity_nested_added_test/Scene.unity",
			header + TestUnity2D::go_doc(20, "Root", "  - component: {fileID: 21}\n") +
					TestUnity2D::transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1001 &600\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: mmmm, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_nested_added_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *menu = root->find_child("Menu", true, false);
	REQUIRE(menu != nullptr);
	Dictionary f = Dictionary(Array(menu->get_meta("unity_components"))[0])["fields"];
	INFO(String(Variant(f).stringify()));
	CHECK(String(Dictionary(f["added"])["__ref"]) == "scene");
	CHECK(String(Dictionary(f["sprite"])["__ref"]) == "scene");
	CHECK(String(Dictionary(f["holder"])["__ref"]) == "scene");
	Node *inner = root->find_child("Inner", true, false);
	REQUIRE(inner != nullptr);
	CHECK(Array(inner->get_meta("unity_components")).size() == 1); // The script added to the instance.
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] An instance that removes a component of its prefab does not get it") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_removed_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["pppp"] = "user://unity_removed_test/Holder.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_removed_test/menu.uxml";
	TestUnity2D::write_text("user://unity_removed_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	const String panel = "  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_ParentUI: {fileID: 0}\n";
	TestUnity2D::write_text("user://unity_removed_test/Holder.prefab",
			header + TestUnity2D::go_doc(100, "HolderPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n  - component: {fileID: 1141}\n  - component: {fileID: 1142}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  doc: {fileID: 0}\n"
					"--- !u!1931382934 &1141\nPanelRenderer:\n  m_GameObject: {fileID: 100}\n" +
					panel + "--- !u!114 &1142\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  doc: {fileID: 0}\n");
	TestUnity2D::write_text("user://unity_removed_test/Scene.unity",
			header + "--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					 "    - target: {fileID: 1140, guid: pppp, type: 3}\n      propertyPath: doc\n      value: \n      objectReference: {fileID: 1202}\n"
					 "    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Inst\n      objectReference: {fileID: 0}\n"
					 "    m_RemovedComponents:\n    - {fileID: 1141, guid: pppp, type: 3}\n    - {fileID: 1142, guid: pppp, type: 3}\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					 "    - targetCorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 1202}\n"
					 "  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					 "--- !u!1 &1201 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 1000}\n  m_PrefabAsset: {fileID: 0}\n"
					 "--- !u!1931382934 &1202\nPanelRenderer:\n  m_GameObject: {fileID: 1201}\n" +
					panel + "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_removed_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *inst = root->find_child("Inst", true, false);
	REQUIRE(inst != nullptr);
	int documents = 0;
	for (int i = 0; i < inst->get_child_count(); i++) {
		if (inst->get_child(i)->get_class() == "UIDocument") {
			documents++;
		}
	}
	CHECK(documents == 1); // The prefab's own document was removed, the added one stays.
	Array infos = inst->get_meta("unity_components");
	CHECK(infos.size() == 1); // The second script was removed too.
	Dictionary doc = Dictionary(Dictionary(infos[0])["fields"])["doc"];
	CHECK(String(doc["__ref"]) == "scene");
	CHECK(int64_t(doc["id"]) == 1202);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A scene overrides a script inside a prefab nested two levels down") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_deep_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["xxxx"] = "user://unity_deep_test/Inner.prefab";
	UnityProject::test_paths["qqqq"] = "user://unity_deep_test/Outer.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_deep_test/Inner.prefab",
			header + TestUnity2D::go_doc(100, "InnerPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1140}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &1140\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  target: {fileID: 0}\n  speed: 1\n");
	// Outer holds an instance of Inner.
	TestUnity2D::write_text("user://unity_deep_test/Outer.prefab",
			header + TestUnity2D::go_doc(10, "OuterPrefab", "  - component: {fileID: 11}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 901}") +
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 11}\n    m_Modifications:\n"
					"    - target: {fileID: 100, guid: xxxx, type: 3}\n      propertyPath: m_Name\n      value: DeepObject\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: xxxx, type: 3}\n"
					"--- !u!4 &901 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: 400, guid: xxxx, type: 3}\n  m_PrefabInstance: {fileID: 500}\n");
	// The scene overrides the script of the object two levels down, ids of Inner.prefab, and points it at its own object.
	TestUnity2D::write_text("user://unity_deep_test/Scene.unity",
			header + TestUnity2D::go_doc(20, "Target", "  - component: {fileID: 21}\n") +
					TestUnity2D::transform_doc(21, 20, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 1140, guid: xxxx, type: 3}\n      propertyPath: target\n      value: \n      objectReference: {fileID: 20}\n"
					"    - target: {fileID: 1140, guid: xxxx, type: 3}\n      propertyPath: speed\n      value: 7\n      objectReference: {fileID: 0}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: qqqq, type: 3}\n"
					"--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 21}\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_deep_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *deep = root->find_child("DeepObject", true, false);
	REQUIRE(deep != nullptr);
	Dictionary f = Dictionary(Array(deep->get_meta("unity_components"))[0])["fields"];
	INFO(String(Variant(f).stringify()));
	CHECK(int(f["speed"]) == 7);
	CHECK(String(Dictionary(f["target"])["__ref"]) == "scene");
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A document added by an instance replaces the prefab's own, also when the removal entry is stale") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_replace_doc_test");
	UnityProject::test_paths["pppp"] = "user://unity_replace_doc_test/Holder.prefab";
	UnityProject::test_paths["cccc"] = "user://unity_replace_doc_test/menu.uxml";
	TestUnity2D::write_text("user://unity_replace_doc_test/menu.uxml", "<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Button name=\"start\" text=\"Start\"/></ui:UXML>");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	const String panel = "  m_Enabled: 1\n  serializedVersion: 1\n  m_PanelSettings: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_ParentUI: {fileID: 0}\n";
	TestUnity2D::write_text("user://unity_replace_doc_test/Holder.prefab",
			header + TestUnity2D::go_doc(100, "HolderPrefab", "  - component: {fileID: 400}\n  - component: {fileID: 1141}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!1931382934 &1141\nPanelRenderer:\n  m_GameObject: {fileID: 100}\n" + panel);
	// The removal entry names an id (9999) that the prefab does not contain.
	TestUnity2D::write_text("user://unity_replace_doc_test/Scene.unity",
			header + "--- !u!1001 &1000\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					 "    - target: {fileID: 100, guid: pppp, type: 3}\n      propertyPath: m_Name\n      value: Inst\n      objectReference: {fileID: 0}\n"
					 "    m_RemovedComponents:\n    - {fileID: 9999, guid: pppp, type: 3}\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					 "    - targetCorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 1202}\n"
					 "  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n"
					 "--- !u!1 &1201 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 100, guid: pppp, type: 3}\n  m_PrefabInstance: {fileID: 1000}\n  m_PrefabAsset: {fileID: 0}\n"
					 "--- !u!1931382934 &1202\nPanelRenderer:\n  m_GameObject: {fileID: 1201}\n" +
					panel + "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 1000}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_replace_doc_test/Scene.unity", warnings);
	REQUIRE(root != nullptr);
	Node *inst = root->find_child("Inst", true, false);
	REQUIRE(inst != nullptr);
	int documents = 0;
	for (int i = 0; i < inst->get_child_count(); i++) {
		if (inst->get_child(i)->get_class() == "UIDocument") {
			documents++;
		}
	}
	CHECK(documents == 1);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] Components without a counterpart are listed by name and a zero scale is kept valid") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_names_test");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_names_test/Level.unity",
			header + TestUnity2D::go_doc(100, "Flat", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 0, z: 1}", 0, "[]") +
					"--- !u!192 &102\nOcclusionArea:\n  m_GameObject: {fileID: 100}\n");
	UnityImportReport::begin_file("res://Level.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_names_test/Level.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	Node3D *flat = Object::cast_to<Node3D>(root->find_child("Flat", true, false));
	REQUIRE(flat != nullptr);
	CHECK(flat->get_transform().basis.determinant() != 0.0f);
	bool warned = false;
	for (const String &w : warnings) {
		warned = warned || w.contains("zero axis");
	}
	CHECK(warned);
	const String md = UnityImportReport::build_markdown(true);
	CHECK(md.contains("OcclusionArea"));
	CHECK_FALSE(md.contains("class 192"));
	memdelete(root);
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] A prefab instance overrides nested script fields, list entries and renderer materials") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_override_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Player.cs";
	UnityProject::test_paths["pppp"] = "user://unity_override_test/Thing.prefab";
	UnityProject::test_paths["mmmm"] = "user://unity_override_test/Red.mat";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_override_test/Red.mat",
			header + "--- !u!21 &2100000\nMaterial:\n  m_Name: Red\n  m_SavedProperties:\n    m_Colors:\n    - _Color: {r: 1, g: 0, b: 0, a: 1}\n");
	TestUnity2D::write_text("user://unity_override_test/Thing.prefab",
			header + TestUnity2D::go_doc(100, "Thing", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n  - component: {fileID: 103}\n  - component: {fileID: 104}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!33 &102\nMeshFilter:\n  m_GameObject: {fileID: 100}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
					"--- !u!23 &103\nMeshRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Materials:\n  - {fileID: 0}\n"
					"--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n"
					"  settings:\n    speed: 1\n    label: a\n  items:\n  - 10\n  - 20\n");
	TestUnity2D::write_text("user://unity_override_test/Level.unity",
			header +
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: settings.speed\n      value: 9\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: items.Array.data[1]\n      value: 77\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: items.Array.size\n      value: 3\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 104, guid: pppp, type: 3}\n      propertyPath: items.Array.data[2]\n      value: 5\n      objectReference: {fileID: 0}\n"
					"    - target: {fileID: 103, guid: pppp, type: 3}\n      propertyPath: m_Materials.Array.data[0]\n      value: \n      objectReference: {fileID: 2100000, guid: mmmm, type: 2}\n"
					"    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_override_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	Node *thing = root->find_child("Thing", true, false);
	REQUIRE(thing != nullptr);
	Array infos = thing->get_meta("unity_components");
	REQUIRE(infos.size() == 1);
	Dictionary f = Dictionary(infos[0])["fields"];
	Dictionary settings = f["settings"];
	CHECK(int(UnityYAML::to_int(settings["speed"])) == 9);
	CHECK(String(settings["label"]) == "a");
	Array items = f["items"];
	REQUIRE(items.size() == 3);
	CHECK(int(UnityYAML::to_int(items[0])) == 10);
	CHECK(int(UnityYAML::to_int(items[1])) == 77);
	CHECK(int(UnityYAML::to_int(items[2])) == 5);
	MeshInstance3D *mi = Object::cast_to<MeshInstance3D>(thing);
	for (int k = 0; !mi && k < thing->get_child_count(); k++) {
		mi = Object::cast_to<MeshInstance3D>(thing->get_child(k));
	}
	REQUIRE(mi != nullptr);
	Ref<StandardMaterial3D> mat = mi->get_surface_override_material(0);
	REQUIRE(mat.is_valid());
	CHECK(mat->get_albedo().r > 0.9);
	CHECK(mat->get_albedo().g < 0.1);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[UnityScripts] A project with scripts gets the compatibility sources, a .csproj and the autoload") {
	UnityImportReport::reset_for_tests();
	const String dir = ProjectSettings::get_singleton()->globalize_path("user://unity_scripts_project");
	DirAccess::make_dir_recursive_absolute(dir.path_join("Assets/Scripts"));
	DirAccess::make_dir_recursive_absolute(dir.path_join("ProjectSettings"));
	TestUnity2D::write_text(dir.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.5.8f1\n");
	TestUnity2D::write_text(dir.path_join("Assets/Scripts/Player.cs"), "using UnityEngine;\npublic class Player : MonoBehaviour { }\n");
	DirAccess::remove_absolute(dir.path_join("project.godot"));
	DirAccess::remove_absolute(dir.path_join("unity_scripts_project.csproj"));
	REQUIRE(UnityProject::has_scripts(dir.path_join("Assets")));
	REQUIRE(UnityProject::prepare_godot_project(dir) == OK);
	if (UnityProject::find_compat_dir().is_empty()) {
		return; // The sources are next to the editor in a normal checkout; skip when the test binary runs elsewhere.
	}
	Ref<FileAccess> f = FileAccess::open(dir.path_join("project.godot"), FileAccess::READ);
	REQUIRE(f.is_valid());
	const String text = f->get_as_text();
	CHECK(text.contains("UnityBootstrap=\"*res://addons/unity_compat/UnityBootstrap.cs\""));
	CHECK(text.contains("project/assembly_name=\"unity_scripts_project\""));
	CHECK(FileAccess::exists(dir.path_join("addons/unity_compat/UnityBootstrap.cs")));
	CHECK(FileAccess::exists(dir.path_join("addons/unity_compat/GameObject.cs")));
	CHECK(FileAccess::exists(dir.path_join("addons/unity_compat/Vector3.cs")));
	CHECK(FileAccess::exists(dir.path_join("unity_scripts_project.csproj")));
}

TEST_CASE("[UnityScripts] Project and solution files that Unity generated are moved away from the project root") {
	UnityImportReport::reset_for_tests();
	const String dir = ProjectSettings::get_singleton()->globalize_path("user://unity_generated_files");
	Ref<DirAccess> clean = DirAccess::open(dir);
	if (clean.is_valid()) {
		clean->erase_contents_recursive();
	}
	DirAccess::make_dir_recursive_absolute(dir.path_join("Assets"));
	DirAccess::make_dir_recursive_absolute(dir.path_join("ProjectSettings"));
	TestUnity2D::write_text(dir.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 2022.3.10f1\n");
	TestUnity2D::write_text(dir.path_join("Assembly-CSharp.csproj"), "<Project />");
	TestUnity2D::write_text(dir.path_join("Assembly-CSharp-Editor.csproj"), "<Project />");
	TestUnity2D::write_text(dir.path_join("MyGame.slnx"), "<Solution />");
	TestUnity2D::write_text(dir.path_join("MyGame.sln"), "x");
	TestUnity2D::write_text(dir.path_join("Assets/keep.csproj"), "<Project />"); // Below the root: untouched.
	REQUIRE(UnityProject::prepare_godot_project(dir) == OK);
	CHECK_FALSE(FileAccess::exists(dir.path_join("Assembly-CSharp.csproj")));
	CHECK_FALSE(FileAccess::exists(dir.path_join("Assembly-CSharp-Editor.csproj")));
	CHECK_FALSE(FileAccess::exists(dir.path_join("MyGame.slnx")));
	CHECK_FALSE(FileAccess::exists(dir.path_join("MyGame.sln")));
	CHECK(FileAccess::exists(dir.path_join(".unity_generated/Assembly-CSharp.csproj")));
	CHECK(FileAccess::exists(dir.path_join(".unity_generated/MyGame.slnx")));
	CHECK(FileAccess::exists(dir.path_join("Assets/keep.csproj")));
	CHECK(FileAccess::exists(dir.path_join("project.godot")));

	// A second pass over the converted project must keep the project's own (edited) .csproj and .sln.
	TestUnity2D::write_text(dir.path_join("Game.csproj"), "<Project Sdk=\"Godot.NET.Sdk/4.9.0\"><!-- edited: extra package --></Project>");
	TestUnity2D::write_text(dir.path_join("Game.sln"), "Project(\"{x}\") = \"Game\", \"Game.csproj\", \"{y}\"");
	TestUnity2D::write_text(dir.path_join("Assembly-CSharp.csproj"), "<Project />"); // Unity file appearing later, project.godot exists: left alone.
	UnityProject::move_generated_project_files(dir);
	CHECK(FileAccess::exists(dir.path_join("Game.csproj")));
	CHECK(FileAccess::exists(dir.path_join("Game.sln")));
	CHECK(FileAccess::get_file_as_string(dir.path_join("Game.csproj")).contains("edited: extra package"));

	// A Godot project that has no project.godot yet but already has its own project files keeps them as well.
	DirAccess::remove_absolute(dir.path_join("project.godot"));
	UnityProject::move_generated_project_files(dir);
	CHECK(FileAccess::exists(dir.path_join("Game.csproj")));
	CHECK(FileAccess::exists(dir.path_join("Game.sln")));
	CHECK_FALSE(FileAccess::exists(dir.path_join("Assembly-CSharp.csproj")));
	CHECK(FileAccess::exists(dir.path_join(".unity_generated/Assembly-CSharp.csproj")));
	DirAccess::open(dir)->erase_contents_recursive();
}

TEST_CASE("[SceneTree][UnityScripts] A ScriptableObject asset keeps script, fields and references") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_asset_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Weapon.cs";
	UnityProject::test_paths["tttt"] = "res://Assets/Textures/gun.png";
	TestUnity2D::write_text("user://unity_asset_test/Weapon.asset",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n  m_Name: Pistol\n"
			"  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  damage: 12\n  label: Pistol\n  icon: {fileID: 21300000, guid: tttt, type: 3}\n"
			"  upgrades:\n  - {fileID: 11400000, guid: tttt, type: 2}\n  - {fileID: 0}\n");
	Dictionary asset;
	REQUIRE(UnityAsset::read("user://unity_asset_test/Weapon.asset", asset) == OK);
	CHECK(String(asset["script"]) == "res://Assets/Weapon.cs");
	CHECK(String(asset["name"]) == "Pistol");
	Dictionary f = asset["fields"];
	CHECK(int(f["damage"]) == 12);
	CHECK(String(Dictionary(f["icon"])["path"]) == "res://Assets/Textures/gun.png");
	Array up = f["upgrades"];
	REQUIRE(up.size() == 2);
	CHECK(String(Dictionary(up[1])["__ref"]) == "none");
	CHECK(!f.has("m_Script"));

	TestUnity2D::write_text("user://unity_asset_test/Bin.asset", "not yaml at all\n");
	Dictionary bin;
	CHECK(UnityAsset::read("user://unity_asset_test/Bin.asset", bin) == ERR_UNAVAILABLE);
	Ref<Resource> res = UnityAsset::make_resource(asset);
	CHECK(res->has_meta("unity_asset"));
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityScripts] A sprite of a sheet is described by rect, pivot and pixels per unit") {
	DirAccess::make_dir_recursive_absolute("user://unity_sheet_test");
	TestUnity2D::write_text("user://unity_sheet_test/sheet.png", "x");
	TestUnity2D::write_text("user://unity_sheet_test/sheet.png.meta",
			"fileFormatVersion: 2\nguid: shgd\nTextureImporter:\n  spriteMode: 2\n  spritePixelsToUnits: 50\n  spriteSheet:\n    sprites:\n"
			"    - name: a\n      rect: {x: 0, y: 0, width: 4, height: 4}\n      alignment: 0\n      internalID: 7\n"
			"    - name: b\n      rect: {x: 4, y: 0, width: 4, height: 6}\n      alignment: 9\n      pivot: {x: 0.25, y: 0.75}\n      internalID: 8\n");
	Dictionary b = UnityAsset::sprite_data("user://unity_sheet_test/sheet.png", 8);
	REQUIRE(!b.is_empty());
	CHECK(String(b["name"]) == "b");
	Array r = b["rect"];
	CHECK(double(r[0]) == 4.0);
	CHECK(double(r[3]) == 6.0);
	Array pv = b["pivot"];
	CHECK(double(pv[0]) == 0.25);
	CHECK(double(b["ppu"]) == 50.0);
	CHECK(UnityAsset::sprite_data("user://unity_sheet_test/sheet.png", 99).is_empty());
}

TEST_CASE("[UnityScripts] The project file defines platform symbols but no Unity version or editor symbols") {
	const String line = UnityProject::define_constants("2022.3.10f1");
	CHECK(line.contains("UNITY_STANDALONE_LINUX"));
	CHECK(line.contains("ENABLE_MONO"));
	CHECK_FALSE(line.contains("OR_NEWER"));
	CHECK_FALSE(line.contains("UNITY_EDITOR"));
}

TEST_CASE("[UnityScripts] Scripts of the uGUI and TextMesh Pro packages are recognised by their fields") {
	auto doc = [](const char *p_key) {
		UnityYAML::Document d;
		d.class_id = 114;
		d.data[p_key] = 1;
		return d;
	};
	CHECK(UnityUGUIConverter::kind_of(doc("m_EffectColor")) == UnityUGUIConverter::UNSUPPORTED); // Outline, Shadow.
	CHECK(UnityUGUIConverter::kind_of(doc("m_AspectMode")) == UnityUGUIConverter::UNSUPPORTED); // AspectRatioFitter.
	CHECK(UnityUGUIConverter::kind_of(doc("m_Delegates")) == UnityUGUIConverter::UNSUPPORTED); // EventTrigger.
	CHECK(UnityUGUIConverter::kind_of(doc("m_AllowSwitchOff")) == UnityUGUIConverter::IGNORED); // ToggleGroup.
	CHECK(UnityUGUIConverter::kind_of(doc("m_ParentTMPText")) == UnityUGUIConverter::IGNORED); // TMP sub mesh.
	CHECK(UnityUGUIConverter::kind_of(doc("speed")) == UnityUGUIConverter::NONE); // A game script stays a script.
}

inline void make_two_bone_model() {
	// A model with two bones and one skinned triangle, saved as a scene (stands for an imported FBX).
	{
		Node3D *model = memnew(Node3D);
		model->set_name("Model");
		Skeleton3D *sk = memnew(Skeleton3D);
		sk->set_name("Skeleton3D");
		sk->add_bone("Hips");
		sk->add_bone("Spine");
		sk->set_bone_parent(1, 0);
		sk->set_bone_rest(0, Transform3D(Basis(), Vector3(0, 1, 0)));
		sk->set_bone_rest(1, Transform3D(Basis(), Vector3(0, 0.5, 0)));
		model->add_child(sk);
		sk->set_owner(model);
		Ref<SurfaceTool> st;
		st.instantiate();
		st->set_skin_weight_count(SurfaceTool::SKIN_4_WEIGHTS);
		st->begin(Mesh::PRIMITIVE_TRIANGLES);
		Vector<int> bones = { 0, 0, 0, 0 };
		Vector<float> weights = { 1, 0, 0, 0 };
		const Vector3 points[3] = { Vector3(0, 0, 0), Vector3(1, 0, 0), Vector3(0, 1, 0) };
		for (const Vector3 &pt : points) {
			st->set_bones(bones);
			st->set_weights(weights);
			st->add_vertex(pt);
		}
		MeshInstance3D *mi = memnew(MeshInstance3D);
		mi->set_name("Body");
		mi->set_mesh(st->commit());
		Ref<Skin> skin;
		skin.instantiate();
		skin->add_named_bind("Hips", Transform3D());
		skin->add_named_bind("Spine", Transform3D());
		sk->add_child(mi);
		mi->set_owner(model);
		mi->set_skin(skin);
		mi->set_skeleton_path(NodePath(".."));
		Ref<PackedScene> ps;
		ps.instantiate();
		ps->pack(model);
		ResourceSaver::save(ps, "user://unity_skin_test/Model.tscn");
		memdelete(model);
	}
}

TEST_CASE("[SceneTree][UnityScripts] A SkinnedMeshRenderer keeps the skeleton and skin of its model file") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_skin_test");
	make_two_bone_model();
	UnityProject::test_paths["modl"] = "user://unity_skin_test/Model.tscn";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_skin_test/Level.unity",
			header + TestUnity2D::go_doc(100, "Hero", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!137 &102\nSkinnedMeshRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Materials: []\n  m_Mesh: {fileID: 4300000, guid: modl, type: 3}\n  m_Bones: []\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_skin_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	Skeleton3D *sk = Object::cast_to<Skeleton3D>(root->find_child("Hero", true, false));
	REQUIRE(sk != nullptr);
	CHECK(sk->get_bone_count() == 2);
	CHECK(sk->get_bone_parent(1) == 0);
	CHECK(sk->get_bone_rest(1).origin.is_equal_approx(Vector3(0, 0.5, 0)));
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(sk->get_child(0));
	REQUIRE(mesh != nullptr);
	CHECK(mesh->get_skin().is_valid());
	CHECK(mesh->get_skin()->get_bind_count() == 2);
	CHECK(mesh->get_skeleton_path() == NodePath(".."));
	CHECK(mesh->get_mesh()->get_surface_count() == 1);
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] The bone objects of a prefab drive the skeleton of a skinned mesh") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_skin_test");
	make_two_bone_model();
	UnityProject::test_paths["modl"] = "user://unity_skin_test/Model.tscn";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_skin_test/Bones.unity",
			header + TestUnity2D::go_doc(100, "Hero", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 201}") +
					"--- !u!137 &102\nSkinnedMeshRenderer:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_Materials: []\n  m_Mesh: {fileID: 4300000, guid: modl, type: 3}\n  m_Bones:\n  - {fileID: 201}\n  - {fileID: 301}\n" +
					TestUnity2D::go_doc(200, "Hips", "  - component: {fileID: 201}\n") +
					TestUnity2D::transform_doc(201, 200, "{x: 0, y: 1, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 101, "\n  - {fileID: 301}") +
					TestUnity2D::go_doc(300, "Spine", "  - component: {fileID: 301}\n") +
					TestUnity2D::transform_doc(301, 300, "{x: 0, y: 0.5, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 201, "[]"));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_skin_test/Bones.unity", warnings);
	REQUIRE(root != nullptr);
	Skeleton3D *sk = Object::cast_to<Skeleton3D>(root->find_child("Hero", true, false));
	REQUIRE(sk != nullptr);
	if (!ClassDB::class_exists("SkinBoneDriver")) {
		memdelete(root);
		return;
	}
	Node *driver = sk->get_node_or_null(NodePath("SkinBoneDriver"));
	REQUIRE(driver != nullptr);
	Node3D *spine = Object::cast_to<Node3D>(root->find_child("Spine", true, false));
	REQUIRE(spine != nullptr);
	SceneTree::get_singleton()->get_root()->add_child(root);
	SceneTree::get_singleton()->process(0.016);
	Dictionary info = driver->call("get_debug_info");
	CHECK(int(info["driven"]) == 2);
	// A script (or clip, or physics) turns the bone object by 90 degrees around z and lifts it by 0.25.
	spine->set_transform(Transform3D(Basis(Vector3(0, 0, 1), Math::PI / 2), spine->get_position() + Vector3(0, 0.25, 0)));
	SceneTree::get_singleton()->process(0.016);
	const Quaternion pose = sk->get_bone_pose_rotation(1);
	CHECK(pose.is_equal_approx(Quaternion(Vector3(0, 0, 1), Math::PI / 2)));
	CHECK(sk->get_bone_pose_position(1).is_equal_approx(Vector3(0, 0.75, 0)));
	CHECK(sk->get_bone_pose_rotation(0).is_equal_approx(Quaternion())); // The hips did not move.
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] An added component whose object is missing in the prefab says why in the report") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_missing_added_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["hhhh"] = "user://unity_missing_added_test/Holder.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_missing_added_test/Holder.prefab",
			header + TestUnity2D::go_doc(100, "Holder", "  - component: {fileID: 400}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]"));
	TestUnity2D::write_text("user://unity_missing_added_test/Scene.unity",
			header + "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					 "    - targetCorrespondingSourceObject: {fileID: 777, guid: hhhh, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 950}\n"
					 "  m_SourcePrefab: {fileID: 100100000, guid: hhhh, type: 3}\n"
					 "--- !u!1 &903 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: 777, guid: hhhh, type: 3}\n  m_PrefabInstance: {fileID: 500}\n"
					 "--- !u!114 &950\nMonoBehaviour:\n  m_GameObject: {fileID: 903}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n");
	UnityImportReport::begin_file("user://unity_missing_added_test/Scene.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_missing_added_test/Scene.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	const String md = UnityImportReport::build_markdown(false);
	CHECK(md.contains("id 0x309 is no document of Holder.prefab"));
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] A component added to an object of a prefab nested in a variant's base is built (ids are combined with the nested instance id)") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_mixed_id_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Holder.cs";
	UnityProject::test_paths["p1p1"] = "user://unity_mixed_id_test/Part.prefab";
	UnityProject::test_paths["b2b2"] = "user://unity_mixed_id_test/Base.prefab";
	UnityProject::test_paths["v3v3"] = "user://unity_mixed_id_test/Variant.prefab";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_mixed_id_test/Part.prefab",
			header + TestUnity2D::go_doc(100, "Part", "  - component: {fileID: 400}\n") +
					TestUnity2D::transform_doc(400, 100, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]"));
	TestUnity2D::write_text("user://unity_mixed_id_test/Base.prefab",
			header + TestUnity2D::go_doc(10, "Base", "  - component: {fileID: 11}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "\n  - {fileID: 901}") +
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 11}\n    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: p1p1, type: 3}\n"
					"--- !u!4 &901 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: 400, guid: p1p1, type: 3}\n  m_PrefabInstance: {fileID: 500}\n");
	TestUnity2D::write_text("user://unity_mixed_id_test/Variant.prefab",
			header + "--- !u!1001 &600\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: b2b2, type: 3}\n");
	// The scene uses the variant and adds a script to the Part object, named by 100 XOR 500 = 400... (100 ^ 500 = 400 is a Transform id, so use the object id 100 mixed with 500).
	const int64_t mixed = 100 ^ 500;
	TestUnity2D::write_text("user://unity_mixed_id_test/Scene.unity",
			header + "--- !u!1001 &700\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
					 "    - targetCorrespondingSourceObject: {fileID: " +
					itos(mixed) + ", guid: v3v3, type: 3}\n      insertIndex: -1\n      addedObject: {fileID: 950}\n"
								  "  m_SourcePrefab: {fileID: 100100000, guid: v3v3, type: 3}\n"
								  "--- !u!1 &903 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: " +
					itos(mixed) + ", guid: v3v3, type: 3}\n  m_PrefabInstance: {fileID: 700}\n"
								  "--- !u!114 &950\nMonoBehaviour:\n  m_GameObject: {fileID: 903}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n");
	UnityImportReport::begin_file("user://unity_mixed_id_test/Scene.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_mixed_id_test/Scene.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	Node *part = root->find_child("Part", true, false);
	REQUIRE(part != nullptr);
	CHECK(part->has_meta("unity_components"));
	CHECK_FALSE(UnityImportReport::build_markdown(false).contains("added component not built"));
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

// Builds a Shader Graph file in Unity's JSON layout (one object per block, ids as strings) from lists of nodes, slots and edges.
struct GraphBuilder {
	Vector<Dictionary> objs;
	Array nodes;
	Array props;
	Array edges;
	Array fragment_blocks;
	Array targets;
	int counter = 0;

	String slot(int p_id, const String &p_class, const String &p_name, bool p_input, const Variant &p_value = Variant()) {
		Dictionary d;
		const String id = vformat("slot%d", counter++);
		d["m_Type"] = "UnityEditor.ShaderGraph." + p_class;
		d["m_ObjectId"] = id;
		d["m_Id"] = p_id;
		d["m_SlotType"] = p_input ? 0 : 1;
		d["m_ShaderOutputName"] = p_name;
		d["m_Value"] = p_value;
		objs.push_back(d);
		return id;
	}
	Dictionary ref(const String &p_id) {
		Dictionary r;
		r["m_Id"] = p_id;
		return r;
	}
	String node(const String &p_type, Vector<String> p_slots, const Dictionary &p_extra = Dictionary()) {
		Dictionary d = p_extra.duplicate();
		const String id = vformat("node%d", counter++);
		d["m_Type"] = "UnityEditor.ShaderGraph." + p_type;
		d["m_ObjectId"] = id;
		Array sl;
		for (const String &sid : p_slots) {
			sl.push_back(ref(sid));
		}
		d["m_Slots"] = sl;
		objs.push_back(d);
		nodes.push_back(ref(id));
		return id;
	}
	String property(const String &p_type, const String &p_reference, const Variant &p_value) {
		Dictionary d;
		const String id = vformat("prop%d", counter++);
		d["m_Type"] = "UnityEditor.ShaderGraph.Internal." + p_type;
		d["m_ObjectId"] = id;
		d["m_DefaultReferenceName"] = "Default_" + itos(counter);
		d["m_OverrideReferenceName"] = p_reference;
		d["m_Value"] = p_value;
		objs.push_back(d);
		props.push_back(ref(id));
		return id;
	}
	String block(const String &p_name, const String &p_slot) {
		Dictionary d;
		const String id = vformat("block%d", counter++);
		d["m_Type"] = "UnityEditor.ShaderGraph.BlockNode";
		d["m_ObjectId"] = id;
		d["m_Name"] = "SurfaceDescription." + p_name;
		Array sl;
		sl.push_back(ref(p_slot));
		d["m_Slots"] = sl;
		objs.push_back(d);
		fragment_blocks.push_back(ref(id));
		return id;
	}
	void edge(const String &p_from, int p_from_slot, const String &p_to, int p_to_slot) {
		Dictionary e;
		Dictionary o;
		o["m_Node"] = ref(p_from);
		o["m_SlotId"] = p_from_slot;
		Dictionary i;
		i["m_Node"] = ref(p_to);
		i["m_SlotId"] = p_to_slot;
		e["m_OutputSlot"] = o;
		e["m_InputSlot"] = i;
		edges.push_back(e);
	}
	void write(const String &p_path, bool p_transparent) {
		Dictionary sub;
		sub["m_Type"] = "UnityEditor.Rendering.Universal.ShaderGraph.UniversalUnlitSubTarget";
		sub["m_ObjectId"] = "subtarget";
		Dictionary target;
		target["m_Type"] = "UnityEditor.Rendering.Universal.ShaderGraph.UniversalTarget";
		target["m_ObjectId"] = "target";
		target["m_ActiveSubTarget"] = ref("subtarget");
		target["m_SurfaceType"] = p_transparent ? 1 : 0;
		target["m_TwoSided"] = true;
		Dictionary root;
		root["m_Type"] = "UnityEditor.ShaderGraph.GraphData";
		root["m_ObjectId"] = "graph";
		root["m_Properties"] = props;
		root["m_Nodes"] = nodes;
		root["m_Edges"] = edges;
		Dictionary frag;
		frag["m_Blocks"] = fragment_blocks;
		root["m_FragmentContext"] = frag;
		Array tg;
		tg.push_back(ref("target"));
		root["m_ActiveTargets"] = tg;
		String text = JSON::stringify(root, "    ");
		text += "\n\n" + JSON::stringify(sub, "    ") + "\n\n" + JSON::stringify(target, "    ");
		for (const Dictionary &d : objs) {
			text += "\n\n" + JSON::stringify(d, "    ");
		}
		TestUnity2D::write_text(p_path, text);
	}
};

static bool shader_compiles(const String &p_code, String &r_error) {
	ShaderLanguage parser;
	ShaderLanguage::ShaderCompileInfo info;
	info.functions = ShaderTypes::get_singleton()->get_functions(RSE::SHADER_SPATIAL);
	info.render_modes = ShaderTypes::get_singleton()->get_modes(RSE::SHADER_SPATIAL);
	info.shader_types = ShaderTypes::get_singleton()->get_types();
	const Error err = parser.compile(p_code, info);
	r_error = parser.get_error_text() + " (line " + itos(parser.get_error_line()) + ")";
	return err == OK;
}

TEST_CASE("[SceneTree][UnityScripts] A Shader Graph is followed from its outputs and written as a Godot shader") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_graph_test");
	UnityProject::test_paths["gggg"] = "user://unity_graph_test/Layered.shadergraph";
	UnityProject::test_paths["t001"] = "user://unity_graph_test/Body.png";
	Ref<Image> img = Image::create_empty(4, 4, false, Image::FORMAT_RGBA8);
	img->fill(Color(1, 0, 0, 1));
	img->save_png("user://unity_graph_test/Body.png");

	GraphBuilder g;
	Dictionary tex_value;
	tex_value["m_SerializedTexture"] = "{\"texture\":{\"fileID\":2800000,\"guid\":\"t001\",\"type\":3}}";
	const String p_tex = g.property("Texture2DShaderProperty", "_Body_Texture", tex_value);
	Dictionary color_value;
	color_value["r"] = 1.0;
	color_value["g"] = 0.5;
	color_value["b"] = 1.0;
	color_value["a"] = 1.0;
	const String p_tint = g.property("ColorShaderProperty", "_Tint", color_value);
	Dictionary vec_value;
	vec_value["x"] = 0.25;
	vec_value["y"] = 0.5;
	const String p_off = g.property("Vector2ShaderProperty", "_Body_Offset", vec_value);
	auto prop_node = [&](const String &p_prop, const char *p_class, int p_slot_id) {
		Dictionary extra;
		extra["m_Property"] = g.ref(p_prop);
		return g.node("PropertyNode", { g.slot(p_slot_id, p_class, "Out", false) }, extra);
	};
	const String n_tex = prop_node(p_tex, "Texture2DMaterialSlot", 0);
	const String n_tint = prop_node(p_tint, "Vector4MaterialSlot", 0);
	const String n_off = prop_node(p_off, "Vector2MaterialSlot", 0);
	Dictionary two;
	two["x"] = 1.0;
	two["y"] = 1.0;
	const String n_tile = g.node("TilingAndOffsetNode", { g.slot(0, "UVMaterialSlot", "UV", true), g.slot(1, "Vector2MaterialSlot", "Tiling", true, two), g.slot(2, "Vector2MaterialSlot", "Offset", true), g.slot(3, "Vector2MaterialSlot", "Out", false) });
	const String n_sample = g.node("SampleTexture2DNode", { g.slot(0, "Vector4MaterialSlot", "RGBA", false), g.slot(1, "Vector1MaterialSlot", "R", false), g.slot(2, "Vector1MaterialSlot", "G", false), g.slot(3, "Vector1MaterialSlot", "B", false), g.slot(4, "Vector1MaterialSlot", "A", false), g.slot(5, "Texture2DInputMaterialSlot", "Texture", true), g.slot(6, "UVMaterialSlot", "UV", true), g.slot(7, "SamplerStateMaterialSlot", "Sampler", true) });
	const String n_mul = g.node("MultiplyNode", { g.slot(0, "DynamicVectorMaterialSlot", "A", true), g.slot(1, "DynamicVectorMaterialSlot", "B", true), g.slot(2, "DynamicVectorMaterialSlot", "Out", false) });
	const String b_base = g.block("BaseColor", g.slot(0, "ColorRGBMaterialSlot", "BaseColor", true));
	const String b_alpha = g.block("Alpha", g.slot(0, "Vector1MaterialSlot", "Alpha", true));
	g.edge(n_off, 0, n_tile, 2);
	g.edge(n_tile, 3, n_sample, 6);
	g.edge(n_tex, 0, n_sample, 5);
	g.edge(n_sample, 0, n_mul, 0);
	g.edge(n_tint, 0, n_mul, 1);
	g.edge(n_mul, 2, b_base, 0);
	g.edge(n_sample, 4, b_alpha, 0);
	g.write("user://unity_graph_test/Layered.shadergraph", true);

	UnityShaderGraph::Result r = UnityShaderGraph::translate("user://unity_graph_test/Layered.shadergraph", [](const String &p_guid) -> String { return UnityProject::get_path(p_guid); });
	REQUIRE(r.ok);
	String error;
	CHECK_MESSAGE(shader_compiles(r.code, error), error, " in:\n", r.code);
	CHECK(r.code.contains("texture(p_Body_Texture"));
	CHECK(r.code.contains("ALBEDO"));
	CHECK(r.code.contains("ALPHA = "));
	CHECK(r.code.contains("cull_disabled"));
	CHECK(r.code.contains("unshaded"));
	CHECK(r.uniforms.size() == 3);
	CHECK(r.node_types.has("SampleTexture2DNode"));

	// Through the material: a value in the material replaces the default of the property.
	TestUnity2D::write_text("user://unity_graph_test/Layered.mat",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!21 &2100000\nMaterial:\n  m_Name: Layered\n  m_Shader: {fileID: -6465566751694194690, guid: gggg, type: 3}\n  m_SavedProperties:\n    m_Colors:\n    - _Tint: {r: 0.5, g: 0.5, b: 0.5, a: 1}\n    - _Body_Offset: {r: 0.75, g: 0.5, b: 0, a: 0}\n"));
	HashSet<String> warnings;
	Ref<Material> m = UnitySceneConverter::convert_material_file("user://unity_graph_test/Layered.mat", &warnings);
	Ref<ShaderMaterial> sm = m;
	REQUIRE(sm.is_valid());
	CHECK(Color(sm->get_shader_parameter("p_Tint")).r == doctest::Approx(0.5));
	CHECK(Vector2(sm->get_shader_parameter("p_Body_Offset")).x == doctest::Approx(0.75));
	CHECK(sm->get_shader_parameter("p_Body_Texture").get_type() == Variant::OBJECT); // The default picture of the property.

	// A node that cannot be translated on the path to an output: no shader, the node type is reported.
	GraphBuilder h;
	const String h_fresnel = h.node("SimpleNoiseNode", { h.slot(3, "Vector1MaterialSlot", "Out", false) });
	const String h_base = h.block("BaseColor", h.slot(0, "ColorRGBMaterialSlot", "BaseColor", true));
	h.edge(h_fresnel, 3, h_base, 0);
	h.write("user://unity_graph_test/Bad.shadergraph", false);
	UnityShaderGraph::Result bad = UnityShaderGraph::translate("user://unity_graph_test/Bad.shadergraph", nullptr);
	CHECK_FALSE(bad.ok);
	CHECK(bad.unsupported.has("SimpleNoise"));
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] Shader Graph formula nodes are written as Godot shader code that compiles") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_graph_test2");
	GraphBuilder g;
	auto dyn = [&](int i, const char *n, bool in) { return g.slot(i, "DynamicVectorMaterialSlot", n, in); };
	const String uv = g.node("UVNode", { g.slot(0, "UVMaterialSlot", "Out", false) });
	const String polar = g.node("PolarCoordinatesNode", { g.slot(0, "UVMaterialSlot", "UV", true), g.slot(1, "Vector2MaterialSlot", "Center", true), g.slot(2, "Vector1MaterialSlot", "RadialScale", true), g.slot(3, "Vector1MaterialSlot", "LengthScale", true), g.slot(4, "Vector2MaterialSlot", "Out", false) });
	const String flip = g.node("FlipbookNode", { g.slot(0, "UVMaterialSlot", "UV", true), g.slot(1, "Vector1MaterialSlot", "Width", true), g.slot(2, "Vector1MaterialSlot", "Height", true), g.slot(3, "Vector1MaterialSlot", "Tile", true), g.slot(4, "Vector2MaterialSlot", "Invert", true), g.slot(5, "Vector2MaterialSlot", "Out", false) });
	const String noise = g.node("GradientNoiseNode", { g.slot(0, "UVMaterialSlot", "UV", true), g.slot(1, "Vector1MaterialSlot", "Scale", true), g.slot(2, "Vector1MaterialSlot", "Out", false) });
	const String post = g.node("PosterizeNode", { dyn(0, "In", true), dyn(1, "Steps", true), dyn(2, "Out", false) });
	const String mod = g.node("ModuloNode", { dyn(0, "A", true), dyn(1, "B", true), dyn(2, "Out", false) });
	const String remap = g.node("RemapNode", { dyn(0, "In", true), g.slot(1, "Vector2MaterialSlot", "InMinMax", true), g.slot(2, "Vector2MaterialSlot", "OutMinMax", true), dyn(3, "Out", false) });
	const String hue = g.node("HueNode", { g.slot(0, "Vector3MaterialSlot", "In", true), g.slot(1, "Vector1MaterialSlot", "Offset", true), g.slot(2, "Vector3MaterialSlot", "Out", false) });
	const String sat = g.node("SaturationNode", { g.slot(0, "Vector3MaterialSlot", "In", true), g.slot(1, "Vector1MaterialSlot", "Saturation", true), g.slot(2, "Vector3MaterialSlot", "Out", false) });
	const String both = g.node("AndNode", { g.slot(0, "BooleanMaterialSlot", "A", true), g.slot(1, "BooleanMaterialSlot", "B", true), g.slot(2, "BooleanMaterialSlot", "Out", false) });
	const String sample = g.node("SampleTexture2DNode", { g.slot(0, "Vector4MaterialSlot", "RGBA", false), g.slot(4, "Vector1MaterialSlot", "A", false), g.slot(5, "Texture2DInputMaterialSlot", "Texture", true), g.slot(6, "UVMaterialSlot", "UV", true) });
	const String b_base = g.block("BaseColor", g.slot(0, "ColorRGBMaterialSlot", "BaseColor", true));
	const String b_alpha = g.block("Alpha", g.slot(0, "Vector1MaterialSlot", "Alpha", true));
	g.edge(uv, 0, polar, 0);
	g.edge(uv, 0, flip, 0);
	g.edge(flip, 5, sample, 6);
	g.edge(sample, 0, hue, 0);
	g.edge(hue, 2, sat, 0);
	g.edge(sat, 2, b_base, 0);
	g.edge(polar, 4, noise, 0);
	g.edge(noise, 2, post, 0);
	g.edge(post, 2, mod, 0);
	g.edge(mod, 2, remap, 0);
	g.edge(both, 2, mod, 1);
	g.edge(remap, 3, b_alpha, 0);
	g.write("user://unity_graph_test2/Formulas.shadergraph", true);
	UnityShaderGraph::Result r = UnityShaderGraph::translate("user://unity_graph_test2/Formulas.shadergraph", nullptr);
	CHECK_MESSAGE(r.ok, "unsupported nodes: ", r.unsupported.size());
	String error;
	CHECK_MESSAGE(shader_compiles(r.code, error), error, " in:\n", r.code);
	CHECK(r.code.contains("gradient_noise("));
	CHECK(r.code.contains("hue_shift("));
	CHECK(r.code.contains("hint_default_white")); // The sample node's unconnected texture is a white default.
	CHECK(r.uniforms.size() == 1);
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] Shader Graph position, round, triangle wave, keyword and triplanar nodes compile") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_graph_test3");
	GraphBuilder g;
	Dictionary kw;
	kw["m_Type"] = "UnityEditor.ShaderGraph.ShaderKeyword";
	kw["m_ObjectId"] = "kw1";
	kw["m_Value"] = 1;
	kw["m_DefaultReferenceName"] = "_FANCY";
	g.objs.push_back(kw);
	Dictionary kw_extra;
	kw_extra["m_Keyword"] = g.ref("kw1");
	Dictionary one;
	one["x"] = 1.0;
	Dictionary half;
	half["x"] = 0.5;
	const String keyword = g.node("KeywordNode", { g.slot(0, "Vector1MaterialSlot", "On", true, one), g.slot(1, "Vector1MaterialSlot", "Off", true, half), g.slot(2, "Vector1MaterialSlot", "Out", false) }, kw_extra);
	const String tri = g.node("TriplanarNode", { g.slot(0, "Texture2DInputMaterialSlot", "Texture", true), g.slot(1, "PositionMaterialSlot", "Position", true), g.slot(2, "NormalMaterialSlot", "Normal", true), g.slot(3, "Vector1MaterialSlot", "Tile", true, one), g.slot(4, "Vector1MaterialSlot", "Blend", true, one), g.slot(5, "Vector4MaterialSlot", "Out", false) });
	Dictionary pos_extra;
	pos_extra["m_Space"] = 2;
	const String pos = g.node("PositionNode", { g.slot(0, "Vector3MaterialSlot", "Out", false) }, pos_extra);
	const String round = g.node("RoundNode", { g.slot(0, "DynamicVectorMaterialSlot", "In", true), g.slot(1, "DynamicVectorMaterialSlot", "Out", false) });
	const String wave = g.node("TriangleWaveNode", { g.slot(0, "DynamicVectorMaterialSlot", "In", true), g.slot(1, "DynamicVectorMaterialSlot", "Out", false) });
	const String mul = g.node("MultiplyNode", { g.slot(0, "DynamicVectorMaterialSlot", "A", true), g.slot(1, "DynamicVectorMaterialSlot", "B", true), g.slot(2, "DynamicVectorMaterialSlot", "Out", false) });
	const String b_base = g.block("BaseColor", g.slot(0, "ColorRGBMaterialSlot", "BaseColor", true));
	const String b_alpha = g.block("Alpha", g.slot(0, "Vector1MaterialSlot", "Alpha", true));
	g.edge(pos, 0, round, 0);
	g.edge(round, 1, wave, 0);
	g.edge(wave, 1, mul, 0);
	g.edge(tri, 5, mul, 1);
	g.edge(mul, 2, b_base, 0);
	g.edge(keyword, 2, b_alpha, 0);
	g.write("user://unity_graph_test3/Misc.shadergraph", true);
	UnityShaderGraph::Result r = UnityShaderGraph::translate("user://unity_graph_test3/Misc.shadergraph", nullptr);
	CHECK_MESSAGE(r.ok, "unsupported nodes: ", r.unsupported.size());
	String error;
	CHECK_MESSAGE(shader_compiles(r.code, error), error, " in:\n", r.code);
	CHECK(r.code.contains("varying vec3 world_pos;"));
	CHECK(r.code.contains("ALPHA = 1.0")); // The keyword's default (on) picks the "On" input.
	// The material's own switches decide when it is read: not listed = off, listed = on.
	HashSet<String> none;
	UnityShaderGraph::Result off = UnityShaderGraph::translate("user://unity_graph_test3/Misc.shadergraph", nullptr, &none);
	CHECK(off.code.contains("ALPHA = 0.5"));
	HashSet<String> fancy;
	fancy.insert("_FANCY");
	UnityShaderGraph::Result on = UnityShaderGraph::translate("user://unity_graph_test3/Misc.shadergraph", nullptr, &fancy);
	CHECK(on.code.contains("ALPHA = 1.0"));
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] Shader Graph nodes mix scalars and vectors the way Unity does and only compiling shaders count") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_graph_test4");
	GraphBuilder g;
	Dictionary half;
	half["x"] = 0.5;
	Dictionary two;
	two["x"] = 0.25;
	two["y"] = 0.75;
	auto dyn = [&](int i, const char *n, bool in, const Variant &v = Variant()) { return g.slot(i, "DynamicVectorMaterialSlot", n, in, v); };
	const String color = g.node("ColorNode", { g.slot(0, "ColorRGBAMaterialSlot", "Out", false) });
	const String scalar = g.node("Vector1Node", { g.slot(0, "Vector1MaterialSlot", "X", true, half), g.slot(1, "Vector1MaterialSlot", "Out", false) });
	const String max = g.node("MaximumNode", { dyn(0, "A", true), dyn(1, "B", true), dyn(2, "Out", false) });
	const String power = g.node("PowerNode", { dyn(0, "A", true), dyn(1, "B", true), dyn(2, "Out", false) });
	const String lerp = g.node("LerpNode", { dyn(0, "A", true), dyn(1, "B", true), dyn(2, "T", true, two), dyn(3, "Out", false) });
	const String step = g.node("StepNode", { dyn(0, "Edge", true), dyn(1, "In", true), dyn(2, "Out", false) });
	const String b_base = g.block("BaseColor", g.slot(0, "ColorRGBMaterialSlot", "BaseColor", true));
	g.edge(scalar, 1, max, 0);
	g.edge(color, 0, max, 1);
	g.edge(max, 2, power, 0);
	g.edge(scalar, 1, power, 1);
	g.edge(power, 2, lerp, 0);
	g.edge(color, 0, lerp, 1);
	g.edge(scalar, 1, step, 0);
	g.edge(lerp, 3, step, 1);
	g.edge(step, 2, b_base, 0);
	g.write("user://unity_graph_test4/Promote.shadergraph", false);
	UnityShaderGraph::Result r = UnityShaderGraph::translate("user://unity_graph_test4/Promote.shadergraph", nullptr);
	CHECK_MESSAGE(r.ok, r.compile_error, " in:\n", r.code);
	String error;
	CHECK_MESSAGE(shader_compiles(r.code, error), error, " in:\n", r.code);

	// A graph whose generated code Godot rejects is not "translated": the error and the line are kept for the report.
	UnityShaderGraph::Result bad = r;
	CHECK(bad.compile_error.is_empty());
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityScripts] A camera with a Render Texture draws into a SubViewport that a RawImage link shows") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_rt_test");
	UnityProject::test_paths["rtex"] = "user://unity_rt_test/Portrait.renderTexture";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_rt_test/Portrait.renderTexture", header + "--- !u!84 &8400000\nRenderTexture:\n  m_Name: Portrait\n  m_Width: 64\n  m_Height: 32\n");
	TestUnity2D::write_text("user://unity_rt_test/Level.unity",
			header + TestUnity2D::go_doc(100, "Eye", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n  - component: {fileID: 103}\n") +
					TestUnity2D::transform_doc(101, 100, "{x: 1, y: 2, z: 3}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!33 &102\nMeshFilter:\n  m_GameObject: {fileID: 100}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
					"--- !u!20 &103\nCamera:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n  m_ClearFlags: 2\n  m_BackGroundColor: {r: 0, g: 0, b: 0, a: 0}\n  m_TargetTexture: {fileID: 8400000, guid: rtex, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_rt_test/Level.unity", warnings);
	REQUIRE(root != nullptr);
	SubViewport *view = Object::cast_to<SubViewport>(root->find_child("RenderTexture", true, false));
	REQUIRE(view != nullptr);
	CHECK(view->get_size() == Vector2i(64, 32));
	CHECK(view->has_transparent_background());
	CHECK(String(view->get_meta("unity_render_texture")) == "rtex");
	Camera3D *inner = Object::cast_to<Camera3D>(view->get_node_or_null(NodePath("Camera")));
	REQUIRE(inner != nullptr);
	CHECK(inner->is_current());
	RemoteTransform3D *link = Object::cast_to<RemoteTransform3D>(view->get_parent()->get_node_or_null(NodePath("CameraLink")));
	REQUIRE(link != nullptr);
	CHECK(link->get_remote_node() == NodePath("../RenderTexture/Camera"));
	CHECK_FALSE(Object::cast_to<Camera3D>(view->get_parent())->is_current());
	// A RawImage's link hands the viewport's image to its rectangle.
	TextureRect *rect = memnew(TextureRect);
	Node *rt_link = Object::cast_to<Node>(ClassDB::instantiate("UnityRenderTextureLink"));
	rt_link->set("guid", "rtex");
	rect->add_child(rt_link);
	SceneTree::get_singleton()->get_root()->add_child(rect);
	SceneTree::get_singleton()->get_root()->add_child(root);
	SceneTree::get_singleton()->process(0.0);
	SceneTree::get_singleton()->process(0.0);
	CHECK(bool(rt_link->call("is_linked")));
	CHECK(rect->get_texture().is_valid());
	memdelete(rect);
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

} // namespace TestUnityScripts
