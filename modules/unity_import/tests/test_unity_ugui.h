/**************************************************************************/
/*  test_unity_ugui.h                                                     */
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
#include "../unity_project.h"
#include "../unity_scene_converter.h"
#include "test_unity_2d.h"

#include "scene/2d/camera_2d.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/world_environment.h"
#include "scene/animation/animation_player.h"
#include "scene/animation/animation_tree.h"
#include "scene/gui/button.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/label.h"
#include "scene/gui/nine_patch_rect.h"
#include "scene/gui/option_button.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/camera_attributes.h"
#include "scene/resources/font.h"
#include "scene/resources/image_texture.h"
#include "tests/test_macros.h"

namespace TestUnityUGUI {

inline String rect_doc(int64_t p_id, int64_t p_go, const String &p_amin, const String &p_amax, const String &p_pos, const String &p_size, const String &p_pivot, int64_t p_father, const String &p_children) {
	return vformat("--- !u!224 &%d\nRectTransform:\n  m_GameObject: {fileID: %d}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: %d}\n  m_Children: %s\n  m_AnchorMin: %s\n  m_AnchorMax: %s\n  m_AnchoredPosition: %s\n  m_SizeDelta: %s\n  m_Pivot: %s\n", p_id, p_go, p_father, p_children, p_amin, p_amax, p_pos, p_size, p_pivot);
}

TEST_CASE("[SceneTree][UnityUGUI] A Canvas becomes a CanvasLayer with anchored Controls") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	UnityProject::test_paths["ssss"] = "res://Assets/Menu.cs";
	TestUnity2D::write_text("user://unity_ui_test/Menu.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}\n  - {fileID: 31}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n  m_SortingOrder: 3\n" +
					TestUnity2D::go_doc(20, "Panel", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: -40, y: -20}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: fe87c0e1cc204ed48ad3b37840f39efc, type: 3}\n  m_Color: {r: 1, g: 0, b: 0, a: 0.5}\n  m_Sprite: {fileID: 0}\n  m_Type: 0\n  m_RaycastTarget: 1\n" +
					TestUnity2D::go_doc(30, "Play", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n  - component: {fileID: 33}\n  - component: {fileID: 34}\n  - component: {fileID: 35}\n") +
					rect_doc(31, 30, "{x: 0.5, y: 0}", "{x: 0.5, y: 0}", "{x: 10, y: 30}", "{x: 160, y: 40}", "{x: 0, y: 0}", 11, "[]") +
					"--- !u!114 &32\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: fe87c0e1cc204ed48ad3b37840f39efc, type: 3}\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Sprite: {fileID: 0}\n  m_Type: 0\n  m_RaycastTarget: 1\n"
					"--- !u!114 &33\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 4e29b1a8efbd4b44bb3f3716e73f07ff, type: 3}\n  m_Interactable: 1\n  m_OnClick:\n    m_PersistentCalls:\n      m_Calls:\n      - m_Target: {fileID: 35}\n        m_MethodName: StartGame\n        m_Mode: 1\n        m_Arguments: {m_IntArgument: 0}\n        m_CallState: 2\n"
					"--- !u!114 &34\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n  title: Menu\n"
					"--- !u!114 &35\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: ssss, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Menu.unity", warnings);
	REQUIRE(root != nullptr);
	CanvasLayer *layer = Object::cast_to<CanvasLayer>(root->get_node_or_null(NodePath("Canvas")));
	REQUIRE(layer != nullptr);
	CHECK(layer->get_layer() == 3);
	ColorRect *panel = Object::cast_to<ColorRect>(layer->get_node_or_null(NodePath("Panel")));
	REQUIRE(panel != nullptr);
	CHECK(panel->get_color().is_equal_approx(Color(1, 0, 0, 0.5)));
	// Stretched in both directions with a margin of 20 / 10 pixels (sizeDelta -40 / -20).
	CHECK(panel->get_anchor(SIDE_LEFT) == 0);
	CHECK(panel->get_anchor(SIDE_RIGHT) == 1);
	CHECK(panel->get_offset(SIDE_LEFT) == 20);
	CHECK(panel->get_offset(SIDE_RIGHT) == -20);
	CHECK(panel->get_offset(SIDE_TOP) == 10);
	CHECK(panel->get_offset(SIDE_BOTTOM) == -10);
	Button *play = Object::cast_to<Button>(layer->get_node_or_null(NodePath("Play")));
	REQUIRE(play != nullptr);
	// Anchored at the bottom center; pivot bottom-left; y up becomes y down.
	CHECK(play->get_anchor(SIDE_LEFT) == 0.5);
	CHECK(play->get_anchor(SIDE_TOP) == 1);
	CHECK(play->get_anchor(SIDE_BOTTOM) == 1);
	CHECK(play->get_offset(SIDE_LEFT) == 10);
	CHECK(play->get_offset(SIDE_RIGHT) == 170);
	CHECK(play->get_offset(SIDE_BOTTOM) == -30);
	CHECK(play->get_offset(SIDE_TOP) == -70);
	REQUIRE(play->has_meta("unity_ui"));
	Dictionary ui = play->get_meta("unity_ui");
	Dictionary info = ui["Button"];
	Array calls = info["calls"];
	REQUIRE(calls.size() == 1);
	Dictionary call = calls[0];
	CHECK(String(call["method"]) == "StartGame");
	Dictionary target = Dictionary(call["target"]);
	CHECK(String(target["__ref"]) == "scene");
	CHECK(int64_t(target["id"]) == 35);
	// The scripts on the same object stay scripts; the Image and Button components are not listed as scripts.
	Array scripts = play->get_meta("unity_components");
	CHECK(scripts.size() == 2);
	CHECK(layer->is_visible());
	memdelete(root);

	// A Canvas component that is switched off keeps its layer hidden (Canvas.enabled shows it).
	const String off_text = FileAccess::get_file_as_string("user://unity_ui_test/Menu.unity").replace("m_RenderMode: 0\n  m_SortingOrder: 3\n", "m_Enabled: 0\n  m_RenderMode: 0\n  m_SortingOrder: 3\n");
	TestUnity2D::write_text("user://unity_ui_test/MenuOff.unity", off_text);
	Node *off_root = UnitySceneConverter::convert_file("user://unity_ui_test/MenuOff.unity", warnings);
	REQUIRE(off_root != nullptr);
	CanvasLayer *off_layer = Object::cast_to<CanvasLayer>(off_root->get_node_or_null(NodePath("Canvas")));
	REQUIRE(off_layer != nullptr);
	CHECK_FALSE(off_layer->is_visible());
	memdelete(off_root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityUGUI] 3D objects below a Screen Space - Camera or World Space canvas move into the canvas space") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	for (int mode = 1; mode <= 2; mode++) {
		TestUnity2D::write_text("user://unity_ui_test/Portrait.unity",
				String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
						TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
						rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 41}") +
						vformat("--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: %d\n  m_PlaneDistance: 100\n  m_Camera: {fileID: 777}\n", mode) +
						TestUnity2D::go_doc(40, "Model", "  - component: {fileID: 41}\n  - component: {fileID: 42}\n  - component: {fileID: 43}\n") +
						"--- !u!4 &41\nTransform:\n  m_GameObject: {fileID: 40}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 100, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Father: {fileID: 11}\n  m_Children: []\n"
						"--- !u!33 &42\nMeshFilter:\n  m_GameObject: {fileID: 40}\n  m_Mesh: {fileID: 10202, guid: 0000000000000000e000000000000000, type: 0}\n"
						"--- !u!23 &43\nMeshRenderer:\n  m_GameObject: {fileID: 40}\n  m_Enabled: 1\n  m_Materials: []\n");
		Vector<String> warnings;
		Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Portrait.unity", warnings);
		REQUIRE(root != nullptr);
		CanvasLayer *layer = Object::cast_to<CanvasLayer>(root->get_node_or_null(NodePath("Canvas")));
		REQUIRE(layer != nullptr);
		Node3D *holder = Object::cast_to<Node3D>(layer->get_node_or_null(NodePath("CanvasSpace")));
		REQUIRE(holder != nullptr);
		Dictionary info = holder->get_meta("unity_canvas_space");
		CHECK(int(info["mode"]) == mode);
		CHECK(double(info["plane_distance"]) == doctest::Approx(100.0));
		CHECK(int64_t(info["camera"]) == 777);
		Node3D *model = Object::cast_to<Node3D>(holder->get_node_or_null(NodePath("Model")));
		REQUIRE(model != nullptr);
		CHECK(model->get_position().x == doctest::Approx(100.0));
		memdelete(root);
	}
}

TEST_CASE("[SceneTree][UnityUGUI] Layout groups, fitters, layout elements and the canvas scaler keep their settings") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	TestUnity2D::write_text("user://unity_ui_test/Layout.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n"
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 0cd44c1031e13a943bb63640046fad76, type: 3}\n  m_UiScaleMode: 1\n  m_ReferenceResolution: {x: 1920, y: 1080}\n  m_ScreenMatchMode: 0\n  m_MatchWidthOrHeight: 1\n" +
					TestUnity2D::go_doc(20, "List", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n  - component: {fileID: 23}\n  - component: {fileID: 24}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 30649d3a9faa99c48a7b1166b86bf2a0, type: 3}\n  m_Padding: {m_Left: 5, m_Right: 6, m_Top: 7, m_Bottom: 8}\n  m_ChildAlignment: 4\n  m_Spacing: 12\n  m_ChildForceExpandWidth: 0\n  m_ChildControlHeight: 0\n"
					"--- !u!114 &23\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 3245ec927659c4140ac4f8d17403cc18, type: 3}\n  m_HorizontalFit: 2\n  m_VerticalFit: 1\n"
					"--- !u!114 &24\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 306cc8c2b49d7114eaa3623786fc2126, type: 3}\n  m_MinWidth: 30\n  m_MinHeight: -1\n  m_PreferredWidth: -1\n  m_PreferredHeight: 70\n  m_FlexibleWidth: 1\n  m_FlexibleHeight: -1\n  m_IgnoreLayout: 0\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Layout.unity", warnings);
	REQUIRE(root != nullptr);
	CanvasLayer *layer = Object::cast_to<CanvasLayer>(root->get_node_or_null(NodePath("Canvas")));
	REQUIRE(layer != nullptr);
	REQUIRE(layer->has_meta("unity_canvas_scaler"));
	Dictionary scaler = layer->get_meta("unity_canvas_scaler");
	CHECK(int(scaler["mode"]) == 1);
	CHECK(Vector2(scaler["reference_resolution"]) == Vector2(1920, 1080));
	CHECK(double(scaler["match"]) == 1.0);
	Control *list = Object::cast_to<Control>(layer->get_node_or_null(NodePath("List")));
	REQUIRE(list != nullptr);
	Dictionary ui = list->get_meta("unity_ui");
	Dictionary l = ui["Layout"];
	CHECK(String(l["type"]) == "Horizontal");
	CHECK(int(l["spacing"]) == 12);
	CHECK(int(l["alignment"]) == 4);
	CHECK(!bool(l["expand_w"]));
	CHECK(bool(l["expand_h"]));
	CHECK(!bool(l["control_h"]));
	CHECK(int(Dictionary(l["padding"])["m_Top"]) == 7);
	CHECK(int(Dictionary(ui["Fitter"])["horizontal"]) == 2);
	Dictionary e = ui["LayoutElement"];
	CHECK(double(e["MinWidth"]) == 30.0);
	CHECK(double(e["PreferredHeight"]) == 70.0);
	CHECK(double(e["PreferredWidth"]) == -1.0);
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] ScrollRect, Scrollbar and Dropdown keep their settings and references") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	TestUnity2D::write_text("user://unity_ui_test/Scroll.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}\n  - {fileID: 41}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n" +
					TestUnity2D::go_doc(20, "View", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "\n  - {fileID: 31}") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Content: {fileID: 31}\n  m_Horizontal: 0\n  m_Vertical: 1\n  m_MovementType: 2\n  m_Elasticity: 0.3\n  m_Inertia: 0\n  m_DecelerationRate: 0.5\n  m_ScrollSensitivity: 25\n  m_Viewport: {fileID: 0}\n  m_HorizontalScrollbar: {fileID: 0}\n  m_VerticalScrollbar: {fileID: 0}\n  m_VerticalScrollbarVisibility: 2\n" + TestUnity2D::go_doc(30, "Content", "  - component: {fileID: 31}\n") +
					rect_doc(31, 30, "{x: 0, y: 1}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 400}", "{x: 0, y: 1}", 21, "[]") +
					TestUnity2D::go_doc(40, "Quality", "  - component: {fileID: 41}\n  - component: {fileID: 42}\n") +
					rect_doc(41, 40, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 160, y: 30}", "{x: 0, y: 0}", 11, "[]") +
					"--- !u!114 &42\nMonoBehaviour:\n  m_GameObject: {fileID: 40}\n  m_Enabled: 1\n  m_Template: {fileID: 0}\n  m_CaptionText: {fileID: 0}\n  m_Value: 2\n  m_Options:\n    m_Options:\n    - m_Text: Low\n    - m_Text: Medium\n    - m_Text: High\n  m_OnValueChanged:\n    m_PersistentCalls:\n      m_Calls: []\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Scroll.unity", warnings);
	REQUIRE(root != nullptr);
	Control *view = Object::cast_to<Control>(root->find_child("View", true, false));
	REQUIRE(view != nullptr);
	Dictionary ui = view->get_meta("unity_ui");
	REQUIRE(ui.has("Scroll"));
	Dictionary s = ui["Scroll"];
	CHECK(!bool(s["horizontal"]));
	CHECK(bool(s["vertical"]));
	CHECK(int(s["movement_type"]) == 2);
	CHECK(!bool(s["inertia"]));
	CHECK(double(s["sensitivity"]) == 25.0);
	CHECK(double(s["elasticity"]) == doctest::Approx(0.3));
	CHECK(int(s["vertical_visibility"]) == 2);
	CHECK(String(s["content"]) == "Content");
	OptionButton *quality = Object::cast_to<OptionButton>(root->find_child("Quality", true, false));
	REQUIRE(quality != nullptr);
	CHECK(quality->get_item_count() == 3);
	CHECK(quality->get_item_text(1) == "Medium");
	CHECK(quality->get_selected() == 2);
	CHECK(Dictionary(Dictionary(quality->get_meta("unity_ui"))["Dropdown"]).has("options"));
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] A scene with uGUI and a UI Toolkit UIDocument imports both") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	TestUnity2D::write_text("user://unity_ui_test/Both.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n" +
					TestUnity2D::go_doc(20, "Play", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0.5, y: 0.5}", "{x: 0.5, y: 0.5}", "{x: 0, y: 0}", "{x: 100, y: 30}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Interactable: 1\n  m_OnClick:\n    m_PersistentCalls:\n      m_Calls: []\n" +
					TestUnity2D::go_doc(30, "Document", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					TestUnity2D::transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &32\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_PanelSettings: {fileID: 11400000, guid: bbbb, type: 2}\n  m_ParentUI: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_SortingOrder: 7\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Both.unity", warnings);
	REQUIRE(root != nullptr);
	CHECK(Object::cast_to<Button>(root->find_child("Play", true, false)) != nullptr);
	if (ClassDB::can_instantiate("UIDocument")) {
		Node *holder = root->find_child("Document", true, false);
		REQUIRE(holder != nullptr);
		bool found = holder->get_class() == "UIDocument";
		for (int i = 0; i < holder->get_child_count(); i++) {
			found = found || holder->get_child(i)->get_class() == "UIDocument";
		}
		CHECK(found);
	}
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] A native UIDocument (Unity 6) becomes a UIDocument, in a scene and inside a prefab instance") {
	UnityImportReport::reset_for_tests();
	UnityProject::test_paths["pppp"] = "user://unity_ui_test/Menu.prefab";
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	const String native_doc = "--- !u!1931382934 &32\nUIDocument:\n  m_ObjectHideFlags: 0\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_PanelSettings: {fileID: 11400000, guid: bbbb, type: 2}\n  m_ParentUI: {fileID: 0}\n  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n  m_SortingOrder: 3\n";
	TestUnity2D::write_text("user://unity_ui_test/Menu.prefab",
			header + TestUnity2D::go_doc(30, "MenuDocument", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					TestUnity2D::transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") + native_doc);
	TestUnity2D::write_text("user://unity_ui_test/Native.unity",
			header + TestUnity2D::go_doc(30, "Direct", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n") +
					TestUnity2D::transform_doc(31, 30, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") + native_doc +
					"--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: pppp, type: 3}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Native.unity", warnings);
	REQUIRE(root != nullptr);
	if (ClassDB::can_instantiate("UIDocument")) {
		int count = 0;
		LocalVector<Node *> stack;
		stack.push_back(root);
		while (!stack.is_empty()) {
			Node *n = stack[stack.size() - 1];
			stack.resize(stack.size() - 1);
			count += n->get_class() == "UIDocument" ? 1 : 0;
			for (int i = 0; i < n->get_child_count(); i++) {
				stack.push_back(n->get_child(i));
			}
		}
		CHECK(count == 2); // One directly in the scene, one from the prefab instance.
	}
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityUGUI] Scripts of Unity's own packages are named, not reported as missing") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_pkg_test");
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	TestUnity2D::write_text("user://unity_pkg_test/Level.unity",
			header + TestUnity2D::go_doc(10, "Rig", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n  - component: {fileID: 13}\n  - component: {fileID: 14}\n  - component: {fileID: 15}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &15\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 62899f850307741f2a39c98a8b639597, type: 3}\n  m_DefaultActionMap: Player\n  m_NotificationBehavior: 3\n"
					"--- !u!114 &12\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 72ece51f2901e7445ab60da3685d6b5f, type: 3}\n  m_DefaultBlend: 1\n"
					"--- !u!114 &13\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 474bcb49853aa07438625e644c072ee6, type: 3}\n  m_UsePipelineSettings: 1\n"
					"--- !u!114 &14\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 0000000000000000000000000000aaaa, type: 3}\n  speed: 1\n");
	UnityImportReport::begin_file("res://Level.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_pkg_test/Level.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	const String md = UnityImportReport::build_markdown(true);
	CHECK(md.contains("package script CinemachineBrain (attached as a class of the compatibility layer)"));
	CHECK(md.contains("package script com.unity.render-pipelines.universal UniversalAdditionalLightData"));
	// PlayerInput has a class of the same name in the compatibility layer: it is attached with its serialized fields.
	CHECK(md.contains("package script PlayerInput (attached as a class of the compatibility layer)"));
	Node *rig = root->find_child("Rig", true, false);
	REQUIRE(rig != nullptr);
	REQUIRE(rig->has_meta("unity_components"));
	bool found_input = false;
	for (const Variant &v : Array(rig->get_meta("unity_components"))) {
		const Dictionary info = v;
		if (String(info.get("script", "")) == "PlayerInput.cs") {
			found_input = true;
			CHECK(String(Dictionary(info.get("fields", Dictionary())).get("m_DefaultActionMap", "")) == "Player");
		}
	}
	CHECK(found_input);
	memdelete(root);
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityUGUI] A global Volume applies bloom, tone mapper and color adjustments to the environment") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_vol_test");
	UnityProject::test_paths["vprf"] = "user://unity_vol_test/Profile.asset";
	const String header = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
	auto effect = [](int p_id, const String &p_guid, const String &p_fields) {
		return vformat("--- !u!114 &%d\nMonoBehaviour:\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: %s, type: 3}\n%s", p_id, p_guid, p_fields);
	};
	TestUnity2D::write_text("user://unity_vol_test/Profile.asset",
			header + effect(1, "0b2db86121404754db890f4c8dfe81b2", "  threshold: {m_OverrideState: 1, m_Value: 1.1}\n  intensity: {m_OverrideState: 1, m_Value: 0.6}\n") +
					effect(2, "97c23e3b12dc18c42a140437e53d3951", "  mode: {m_OverrideState: 1, m_Value: 2}\n") +
					effect(3, "66f335fb1ffd8684294ad653bf1c7564", "  postExposure: {m_OverrideState: 1, m_Value: 1}\n  contrast: {m_OverrideState: 1, m_Value: 20}\n  saturation: {m_OverrideState: 0, m_Value: 50}\n") +
					effect(4, "899c54efeace73346a0a16faa3afe726", "  intensity: {m_OverrideState: 1, m_Value: 0.4}\n  smoothness: {m_OverrideState: 1, m_Value: 0.5}\n  rounded: {m_OverrideState: 1, m_Value: 1}\n") +
					effect(5, "81180773991d8724ab7f2d216912b564", "  intensity: {m_OverrideState: 1, m_Value: 0.3}\n") +
					effect(6, "29fa0085f50d5e54f8144f766051a691", "  intensity: {m_OverrideState: 1, m_Value: 0.2}\n  type: {m_OverrideState: 1, m_Value: 4}\n") +
					effect(7, "c01700fd266d6914ababb731e09af2eb", "  mode: {m_OverrideState: 1, m_Value: 1}\n  gaussianStart: {m_OverrideState: 1, m_Value: 20}\n  gaussianEnd: {m_OverrideState: 1, m_Value: 50}\n  gaussianMaxRadius: {m_OverrideState: 1, m_Value: 1.5}\n"));
	TestUnity2D::write_text("user://unity_vol_test/Level.unity",
			header + "--- !u!104 &2\nRenderSettings:\n  m_AmbientSkyColor: {r: 0.2, g: 0.2, b: 0.2, a: 1}\n" +
					TestUnity2D::go_doc(10, "Post", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
					"--- !u!114 &12\nMonoBehaviour:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 172515602e62fb746b5d573b38a5fe58, type: 3}\n  m_IsGlobal: 1\n  priority: 0\n  weight: 1\n  sharedProfile: {fileID: 11400000, guid: vprf, type: 2}\n");
	UnityImportReport::begin_file("res://Level.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_vol_test/Level.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	WorldEnvironment *we = Object::cast_to<WorldEnvironment>(root->find_child("WorldEnvironment", true, false));
	REQUIRE(we != nullptr);
	Ref<Environment> env = we->get_environment();
	REQUIRE(env.is_valid());
	CHECK(env->is_glow_enabled());
	CHECK(env->get_glow_intensity() == doctest::Approx(0.6));
	CHECK(env->get_glow_hdr_bleed_threshold() == doctest::Approx(1.1));
	CHECK(env->get_tonemapper() == Environment::TONE_MAPPER_ACES);
	CHECK(env->get_tonemap_exposure() == doctest::Approx(2.0));
	CHECK(env->is_adjustment_enabled());
	CHECK(env->get_adjustment_contrast() == doctest::Approx(1.2));
	CHECK(env->get_adjustment_saturation() == doctest::Approx(1.0)); // Not overridden: untouched.
	const String md = UnityImportReport::build_markdown(true);
	// Depth of field becomes the far blur of the camera attributes.
	Ref<CameraAttributesPractical> attrs = Ref<CameraAttributesPractical>(we->get_camera_attributes());
	REQUIRE(attrs.is_valid());
	CHECK(attrs->is_dof_blur_far_enabled());
	CHECK(attrs->get_dof_blur_far_distance() == doctest::Approx(20.0));
	CHECK(attrs->get_dof_blur_far_transition() == doctest::Approx(30.0));
	CHECK(attrs->get_dof_blur_amount() == doctest::Approx(0.15));
	if (ClassDB::class_exists("PostProcessVolume3D")) {
		// With the post_process module: vignette, chromatic aberration and film grain go into a PostProcessVolume3D.
		Node *pv = root->find_child("PostProcessVolume", true, false);
		REQUIRE(pv != nullptr);
		Ref<Resource> profile = pv->get("profile");
		REQUIRE(profile.is_valid());
		Ref<Resource> vig = profile->call("get_override", "PostProcessVignette");
		REQUIRE(vig.is_valid());
		CHECK((float)vig->get("intensity") == doctest::Approx(0.4));
		CHECK((float)vig->get("smoothness") == doctest::Approx(0.5));
		CHECK((float)vig->get("roundness") == doctest::Approx(1.0));
		Ref<Resource> grain = profile->call("get_override", "PostProcessFilmGrain");
		REQUIRE(grain.is_valid());
		CHECK((float)grain->get("size") == doctest::Approx(2.0));
		CHECK(md.contains("Volume Vignette -> PostProcessVignette"));
	} else {
		CHECK(md.contains("Vignette (post_process module not built in"));
	}
	memdelete(root);
	UnityProject::test_paths.clear();
	UnityImportReport::reset_for_tests();
}

// A URP camera stack: the base camera lists an overlay camera, a Screen Space - Camera canvas renders through that overlay.
static String stack_scene(bool p_with_sprite, bool p_clear_depth_off = false) {
	const String urp = "a79441f348de89743a2939f4d699eac1";
	auto camera = [&](int p_go, const String &p_name, int p_mask) {
		return TestUnity2D::go_doc(p_go, p_name, "  - component: {fileID: " + itos(p_go + 1) + "}\n  - component: {fileID: " + itos(p_go + 2) + "}\n  - component: {fileID: " + itos(p_go + 3) + "}\n") +
				TestUnity2D::transform_doc(p_go + 1, p_go, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
				"--- !u!20 &" + itos(p_go + 2) + "\nCamera:\n  m_GameObject: {fileID: " + itos(p_go) + "}\n  m_Enabled: 1\n  m_ClearFlags: 2\n  m_BackGroundColor: {r: 0, g: 0, b: 0, a: 1}\n  m_Depth: " + itos(p_go) +
				"\n  m_CullingMask:\n    m_Bits: " + itos(p_mask) + "\n  orthographic: 1\n  orthographic size: 5\n";
	};
	String s = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
	if (p_with_sprite) {
		s += TestUnity2D::go_doc(10, "Sprite", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
				TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
				"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n";
	}
	// Base camera (go 60, camera 62, URP data 63) with the overlay (camera 42) in its stack; overlay (go 40, URP data 43) sees layer 5 only.
	s += camera(60, "Main Camera", -33) +
			"--- !u!114 &63\nMonoBehaviour:\n  m_GameObject: {fileID: 60}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " + urp + ", type: 3}\n  m_CameraType: 0\n  m_Cameras:\n  - {fileID: 42}\n";
	s += camera(40, "Portrait Camera", 32) +
			"--- !u!114 &43\nMonoBehaviour:\n  m_GameObject: {fileID: 40}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " + urp + ", type: 3}\n  m_CameraType: 1\n  m_ClearDepth: " + (p_clear_depth_off ? "0" : "1") + "\n  m_RenderShadows: 0\n";
	// The canvas of the portrait camera (Screen Space - Camera) with a control on layer 5, and a Screen Space - Overlay canvas with a control on layer 5.
	auto ui_go = [](int64_t p_id, const String &p_name, const String &p_components) {
		return vformat("--- !u!1 &%d\nGameObject:\n  m_Component:\n%s  m_Layer: 5\n  m_Name: %s\n", p_id, p_components, p_name);
	};
	s += ui_go(20, "Portrait Canvas", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
			rect_doc(21, 20, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 26}") +
			"--- !u!223 &22\nCanvas:\n  m_GameObject: {fileID: 20}\n  m_RenderMode: 1\n  m_SortingOrder: 100\n  m_Camera: {fileID: 42}\n" +
			ui_go(25, "Face", "  - component: {fileID: 26}\n") +
			rect_doc(26, 25, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 21, "[]") +
			ui_go(70, "HUD Canvas", "  - component: {fileID: 71}\n  - component: {fileID: 72}\n") +
			rect_doc(71, 70, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 76}") +
			"--- !u!223 &72\nCanvas:\n  m_GameObject: {fileID: 70}\n  m_RenderMode: 0\n  m_SortingOrder: 10\n" +
			ui_go(75, "Hud Face", "  - component: {fileID: 76}\n") +
			rect_doc(76, 75, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 71, "[]");
	return s;
}

static void check_stack(Node *p_root, bool p_2d) {
	Node *base = p_root->find_child("Main Camera", true, false);
	Node *overlay_cam = p_root->find_child("Portrait Camera", true, false);
	REQUIRE(base != nullptr);
	REQUIRE(overlay_cam != nullptr);
	// The overlay camera is never the view of the scene.
	if (p_2d) {
		Camera2D *o2 = Object::cast_to<Camera2D>(overlay_cam);
		REQUIRE(o2 != nullptr);
		CHECK_FALSE(o2->is_enabled());
	} else {
		CHECK_FALSE(Object::cast_to<Camera3D>(overlay_cam)->is_current());
	}
	if (!ClassDB::class_exists("CameraStack")) {
		return;
	}
	Node *stack = base->get_node_or_null(NodePath("CameraStack"));
	REQUIRE(stack != nullptr);
	TypedArray<Resource> overlays = stack->get("overlays");
	REQUIRE(overlays.size() == 1);
	Ref<Resource> ov = overlays[0];
	CHECK(stack->get_node(ov->get("camera")) == overlay_cam);
	CHECK(bool(ov->get("render_shadows")) == false);
	if (p_2d) {
		CHECK(uint32_t(int64_t(ov->get("canvas_cull_mask"))) == 32u);
		CHECK(uint32_t(int64_t(stack->get("base_canvas_cull_mask"))) == 0xFFFFFFDFu);
	}
	TypedArray<NodePath> layers = ov->get("canvas_layers");
	REQUIRE(layers.size() == 1);
	CanvasLayer *canvas = Object::cast_to<CanvasLayer>(stack->get_node(layers[0]));
	REQUIRE(canvas != nullptr);
	CHECK(canvas->get_layer() == 100);
	// The Controls of a canvas bound to a camera are filtered by that camera's mask (layer 5 here); those of a Screen Space - Overlay canvas
	// are drawn whatever a camera's mask says (first layer). The Unity layer stays 5 for scripts.
	Control *face = Object::cast_to<Control>(p_root->find_child("Face", true, false));
	Control *hud = Object::cast_to<Control>(p_root->find_child("Hud Face", true, false));
	REQUIRE(face != nullptr);
	REQUIRE(hud != nullptr);
	CHECK(face->get_visibility_layer() == 32u);
	CHECK(hud->get_visibility_layer() == 1u);
	CHECK(int(face->get_meta("unity_layer", -1)) == 5);
	CHECK(int(hud->get_meta("unity_layer", -1)) == 5);
}

TEST_CASE("[SceneTree][UnityUGUI] A URP camera stack becomes a CameraStack, a camera canvas goes to its overlay (3D scene)") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	TestUnity2D::write_text("user://unity_ui_test/Stack3D.unity", stack_scene(false));
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Stack3D.unity", warnings);
	REQUIRE(root != nullptr);
	check_stack(root, false);
	memdelete(root);
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityUGUI] A URP camera stack becomes a CameraStack, a camera canvas goes to its overlay (2D scene)") {
	TestUnity2D::prepare_sprite_sheet();
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	TestUnity2D::write_text("user://unity_ui_test/Stack2D.unity", stack_scene(true, true));
	UnityImportReport::begin_file("res://Stack2D.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Stack2D.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	check_stack(root, true);
	CHECK(UnityImportReport::build_markdown(true).contains("Clear Depth off"));
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityUGUI] A TextMeshPro text without line spacing has no extra line spacing") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_tmp_test");
	TestUnity2D::write_text("user://unity_tmp_test/Plain.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n  m_SortingOrder: 1\n" +
					TestUnity2D::go_doc(20, "Line", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: f4688fdb7df04437aeb418b961361dc5, type: 3}\n"
					"  m_text: Hello\n  m_fontSize: 42\n  m_fontColor: {r: 1, g: 1, b: 1, a: 1}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_tmp_test/Plain.unity", warnings);
	REQUIRE(root != nullptr);
	Label *line = Object::cast_to<Label>(root->find_child("Line", true, false));
	REQUIRE(line != nullptr);
	CHECK(line->get_theme_constant("line_spacing") == 0); // Godot's default of 3 px per line is not Unity's.
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] TextMeshPro style, overflow, margins, spacing, material look and auto sizing") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_tmp_test");
	UnityProject::test_paths["tmpm"] = "user://unity_tmp_test/Look.mat";
	TestUnity2D::write_text("user://unity_tmp_test/Look.mat",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!21 &2100000\nMaterial:\n  m_Name: Look\n  m_ShaderKeywords: OUTLINE_ON UNDERLAY_ON\n  m_SavedProperties:\n    m_Floats:\n    - _OutlineWidth: 0.2\n    - _UnderlayOffsetX: 1\n    - _UnderlayOffsetY: -1\n    m_Colors:\n    - _OutlineColor: {r: 1, g: 0, b: 0, a: 1}\n    - _UnderlayColor: {r: 0, g: 0, b: 0, a: 0.5}\n");
	TestUnity2D::write_text("user://unity_tmp_test/Tmp.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n  m_SortingOrder: 1\n" +
					TestUnity2D::go_doc(20, "Title", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: f4688fdb7df04437aeb418b961361dc5, type: 3}\n"
					"  m_text: Hello\n  m_fontSize: 30\n  m_fontStyle: 3\n  m_overflowMode: 1\n  m_TextWrappingMode: 0\n  m_margin: {x: 4, y: 2, z: 6, w: 8}\n"
					"  m_characterSpacing: 10\n  m_lineSpacing: 20\n  m_enableAutoSizing: 1\n  m_fontSizeMin: 10\n  m_fontSizeMax: 40\n"
					"  m_sharedMaterial: {fileID: 2100000, guid: tmpm, type: 2}\n  m_fontColor: {r: 1, g: 1, b: 1, a: 1}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_tmp_test/Tmp.unity", warnings);
	REQUIRE(root != nullptr);
	Label *title = Object::cast_to<Label>(root->find_child("Title", true, false));
	REQUIRE(title != nullptr);
	CHECK(title->get_autowrap_mode() == TextServer::AUTOWRAP_OFF); // m_TextWrappingMode 0.
	CHECK(title->get_text_overrun_behavior() == TextServer::OVERRUN_TRIM_ELLIPSIS);
	CHECK(title->get_theme_constant("outline_size") > 0);
	CHECK(title->get_theme_color("font_outline_color") == Color(1, 0, 0, 1));
	CHECK(title->get_theme_constant("shadow_offset_x") > 0);
	CHECK(title->get_theme_constant("shadow_offset_y") > 0); // Unity's y is up.
	Ref<StyleBox> box = title->get_theme_stylebox("normal");
	REQUIRE(box.is_valid());
	CHECK(box->get_content_margin(SIDE_LEFT) == 4);
	CHECK(box->get_content_margin(SIDE_BOTTOM) == 8);
	CHECK(title->get_theme_constant("line_spacing") == 6);
	Ref<FontVariation> variation = title->get_theme_font("font");
	REQUIRE(variation.is_valid());
	CHECK(variation->get_variation_embolden() > 0);
	Node *fit = title->get_node_or_null(NodePath("TextFit"));
	REQUIRE(fit != nullptr);
	CHECK(int(fit->get("min_size")) == 10);
	CHECK(int(fit->get("max_size")) == 40);
	memdelete(root);
	UnityProject::test_paths.clear();
}

TEST_CASE("[SceneTree][UnityUGUI] A nested Canvas with Override Sorting draws at its own order") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_sort_test");
	TestUnity2D::write_text("user://unity_sort_test/Sort.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n  m_SortingOrder: 1\n" +
					TestUnity2D::go_doc(20, "Popup", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!223 &22\nCanvas:\n  m_GameObject: {fileID: 20}\n  m_RenderMode: 0\n  m_OverrideSorting: 1\n  m_SortingOrder: 7\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_sort_test/Sort.unity", warnings);
	REQUIRE(root != nullptr);
	Control *popup = Object::cast_to<Control>(root->find_child("Popup", true, false));
	REQUIRE(popup != nullptr);
	CHECK(popup->get_z_index() == 7);
	CHECK_FALSE(popup->is_z_relative());
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] A sliced image of size 0 stays 0 (no minimum size from the borders)") {
	Ref<Image> img = Image::create_empty(16, 16, false, Image::FORMAT_RGBA8);
	Ref<ImageTexture> tex = ImageTexture::create_from_image(img);
	NinePatchRect *np = memnew(NinePatchRect);
	np->set_texture(tex);
	np->set_patch_margin(SIDE_LEFT, 6);
	np->set_patch_margin(SIDE_RIGHT, 6);
	np->set_patch_margin(SIDE_TOP, 6);
	np->set_patch_margin(SIDE_BOTTOM, 6);
	CHECK(np->get_combined_minimum_size() == Size2(12, 12));
	np->set_shrink_to_fit(true);
	CHECK(np->get_minimum_size() == Size2());
	Control *parent = memnew(Control);
	SceneTree::get_singleton()->get_root()->add_child(parent);
	parent->add_child(np);
	np->set_anchors_and_offsets_preset(Control::PRESET_TOP_LEFT);
	np->set_size(Size2(0, 130));
	CHECK(np->get_size() == Size2(0, 130));
	np->set_size(Size2(600, 130));
	CHECK(np->get_size() == Size2(600, 130));
	memdelete(parent);
}

// The LactoEscape shape: the overlay camera sits below a portrait object below a holder object of a Canvas, and a second
// Screen Space - Camera canvas renders through it.
TEST_CASE("[SceneTree][UnityUGUI] An overlay camera below a UI object stays in the stack, its camera canvas goes to it (2D scene)") {
	TestUnity2D::prepare_sprite_sheet();
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	const String urp = "a79441f348de89743a2939f4d699eac1";
	String s = String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
	s += TestUnity2D::go_doc(10, "Sprite", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
			TestUnity2D::transform_doc(11, 10, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!212 &12\nSpriteRenderer:\n  m_GameObject: {fileID: 10}\n  m_Enabled: 1\n  m_Sprite: {fileID: 100, guid: aaaa, type: 3}\n";
	// Base camera with the overlay in its stack.
	s += TestUnity2D::go_doc(60, "Main Camera", "  - component: {fileID: 61}\n  - component: {fileID: 62}\n  - component: {fileID: 63}\n") +
			TestUnity2D::transform_doc(61, 60, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 0, "[]") +
			"--- !u!20 &62\nCamera:\n  m_GameObject: {fileID: 60}\n  m_Enabled: 1\n  m_ClearFlags: 2\n  m_BackGroundColor: {r: 0, g: 0, b: 0, a: 1}\n  m_Depth: 10\n  m_CullingMask:\n    m_Bits: 4294967263\n  orthographic: 1\n  orthographic size: 5\n"
			"--- !u!114 &63\nMonoBehaviour:\n  m_GameObject: {fileID: 60}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
			urp + ", type: 3}\n  m_CameraType: 0\n  m_Cameras:\n  - {fileID: 132}\n";
	// Canvas "HUD" (Screen Space - Overlay) > Holder (RectTransform) > Portrait (Transform) > Lacto Camera (overlay).
	s += TestUnity2D::go_doc(100, "HUD", "  - component: {fileID: 101}\n  - component: {fileID: 102}\n") +
			rect_doc(101, 100, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 111}") +
			"--- !u!223 &102\nCanvas:\n  m_GameObject: {fileID: 100}\n  m_RenderMode: 0\n" +
			TestUnity2D::go_doc(110, "Holder", "  - component: {fileID: 111}\n") +
			rect_doc(111, 110, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 101, "\n  - {fileID: 121}") +
			TestUnity2D::go_doc(120, "Portrait", "  - component: {fileID: 121}\n") +
			TestUnity2D::transform_doc(121, 120, "{x: 0, y: 0, z: 0}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 111, "\n  - {fileID: 131}") +
			TestUnity2D::go_doc(130, "Lacto Camera", "  - component: {fileID: 131}\n  - component: {fileID: 132}\n  - component: {fileID: 133}\n") +
			TestUnity2D::transform_doc(131, 130, "{x: 0, y: 0, z: -10}", "{x: 0, y: 0, z: 0, w: 1}", "{x: 1, y: 1, z: 1}", 121, "[]") +
			"--- !u!20 &132\nCamera:\n  m_GameObject: {fileID: 130}\n  m_Enabled: 1\n  m_ClearFlags: 4\n  m_Depth: 20\n  m_CullingMask:\n    m_Bits: 32\n  orthographic: 1\n  orthographic size: 5\n"
			"--- !u!114 &133\nMonoBehaviour:\n  m_GameObject: {fileID: 130}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " +
			urp + ", type: 3}\n  m_CameraType: 1\n  m_ClearDepth: 1\n";
	// Canvas "Portrait Canvas" (Screen Space - Camera) rendered by the Lacto Camera.
	s += TestUnity2D::go_doc(20, "Portrait Canvas", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
			rect_doc(21, 20, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "[]") +
			"--- !u!223 &22\nCanvas:\n  m_GameObject: {fileID: 20}\n  m_RenderMode: 1\n  m_SortingOrder: 100\n  m_Camera: {fileID: 132}\n";
	TestUnity2D::write_text("user://unity_ui_test/StackBelowUI.unity", s);
	UnityImportReport::begin_file("res://StackBelowUI.unity");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/StackBelowUI.unity", warnings);
	UnityImportReport::end_file();
	REQUIRE(root != nullptr);
	Node *base = root->find_child("Main Camera", true, false);
	Camera2D *lacto = Object::cast_to<Camera2D>(root->find_child("Lacto Camera", true, false));
	REQUIRE(base != nullptr);
	REQUIRE(lacto != nullptr); // kept below the UI object, not dropped
	CHECK_FALSE(lacto->is_enabled());
	if (ClassDB::class_exists("CameraStack")) {
		Node *stack = base->get_node_or_null(NodePath("CameraStack"));
		REQUIRE(stack != nullptr);
		TypedArray<Resource> overlays = stack->get("overlays");
		REQUIRE(overlays.size() == 1);
		Ref<Resource> ov = overlays[0];
		CHECK(stack->get_node(ov->get("camera")) == lacto);
		CHECK(uint32_t(int64_t(ov->get("canvas_cull_mask"))) == 32u);
		TypedArray<NodePath> layers = ov->get("canvas_layers");
		REQUIRE(layers.size() == 1);
		CanvasLayer *canvas = Object::cast_to<CanvasLayer>(stack->get_node(layers[0]));
		REQUIRE(canvas != nullptr);
		CHECK(canvas->get_layer() == 100);
	}
	memdelete(root);
	Unity2DConverter::test_textures.clear();
	UnityImportReport::reset_for_tests();
}

TEST_CASE("[SceneTree][UnityUGUI] A graphic below a button passes the click on, a graphic outside of buttons still blocks") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	const String image_script = "  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: fe87c0e1cc204ed48ad3b37840f39efc, type: 3}\n  m_Color: {r: 1, g: 1, b: 1, a: 1}\n  m_Sprite: {fileID: 0}\n  m_Type: 0\n  m_RaycastTarget: 1\n";
	TestUnity2D::write_text("user://unity_ui_test/Pass.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}\n  - {fileID: 31}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n" +
					TestUnity2D::go_doc(20, "Backdrop", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!114 &22\nMonoBehaviour:\n  m_GameObject: {fileID: 20}\n" + image_script +
					TestUnity2D::go_doc(30, "Continue", "  - component: {fileID: 31}\n  - component: {fileID: 32}\n  - component: {fileID: 33}\n") +
					rect_doc(31, 30, "{x: 0.5, y: 0}", "{x: 0.5, y: 0}", "{x: 10, y: 30}", "{x: 160, y: 40}", "{x: 0, y: 0}", 11, "\n  - {fileID: 41}") +
					"--- !u!114 &32\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n" + image_script +
					"--- !u!114 &33\nMonoBehaviour:\n  m_GameObject: {fileID: 30}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: 4e29b1a8efbd4b44bb3f3716e73f07ff, type: 3}\n  m_Interactable: 1\n  m_OnClick:\n    m_PersistentCalls:\n      m_Calls: []\n" +
					TestUnity2D::go_doc(40, "Arrow Overlay", "  - component: {fileID: 41}\n  - component: {fileID: 42}\n") +
					rect_doc(41, 40, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 31, "[]") +
					"--- !u!114 &42\nMonoBehaviour:\n  m_GameObject: {fileID: 40}\n" + image_script);
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Pass.unity", warnings);
	REQUIRE(root != nullptr);
	Control *arrow = Object::cast_to<Control>(root->find_child("Arrow Overlay", true, false));
	Control *backdrop = Object::cast_to<Control>(root->find_child("Backdrop", true, false));
	REQUIRE(arrow != nullptr);
	REQUIRE(backdrop != nullptr);
	CHECK(arrow->get_mouse_filter() == Control::MOUSE_FILTER_PASS);
	CHECK(backdrop->get_mouse_filter() == Control::MOUSE_FILTER_STOP);
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] The Animator of a panel under a Canvas hides it from the first frame (default state)") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	Unity2DConverter::test_guid_paths["c0c0"] = "user://unity_ui_test/Panel.controller";
	Unity2DConverter::test_guid_paths["a0a0"] = "user://unity_ui_test/Hidden.anim";
	TestUnity2D::write_text("user://unity_ui_test/Hidden.anim",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: Hidden\n"
			"  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n    attribute: m_Alpha\n    path: \n    classID: 225\n"
			"  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n    attribute: m_LocalScale.x\n    path: \n    classID: 224\n"
			"  m_AnimationClipSettings:\n    m_StopTime: 0\n    m_LoopTime: 0\n");
	TestUnity2D::write_text("user://unity_ui_test/Panel.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Panel\n"
			"  m_AnimatorParameters: []\n  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: 1100}\n"
			"--- !u!1107 &1100\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - serializedVersion: 1\n    m_State: {fileID: 1101}\n    m_Position: {x: 10, y: 20, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: 1101}\n"
			"--- !u!1102 &1101\nAnimatorState:\n  m_Name: Hidden\n  m_Speed: 1\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: a0a0, type: 2}\n");
	TestUnity2D::write_text("user://unity_ui_test/Animated.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n" +
					TestUnity2D::go_doc(20, "Item Panel", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n  - component: {fileID: 23}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!225 &22\nCanvasGroup:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Alpha: 1\n"
					"--- !u!95 &23\nAnimator:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Controller: {fileID: 9100000, guid: c0c0, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Animated.unity", warnings);
	REQUIRE(root != nullptr);
	Control *panel = Object::cast_to<Control>(root->find_child("Item Panel", true, false));
	REQUIRE(panel != nullptr);
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(panel->find_child("AnimationPlayer", false, false));
	REQUIRE(player != nullptr);
	AnimationTree *tree = Object::cast_to<AnimationTree>(panel->find_child("AnimationTree", false, false));
	REQUIRE(tree != nullptr);
	Ref<Animation> hidden = player->get_animation("Hidden");
	REQUIRE(hidden.is_valid());
	CHECK(hidden->find_track(NodePath(".:modulate:a"), Animation::TYPE_VALUE) >= 0);
	SceneTree::get_singleton()->get_root()->add_child(root);
	tree->advance(0.1);
	CHECK(panel->get_modulate().a == doctest::Approx(0.0));
	CHECK(panel->get_scale().x == doctest::Approx(0.0));
	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

TEST_CASE("[SceneTree][UnityUGUI] An Animator Override Controller uses the states of its base controller with the replaced clips") {
	UnityImportReport::reset_for_tests();
	DirAccess::make_dir_recursive_absolute("user://unity_ui_test");
	Unity2DConverter::test_guid_paths["c1c1"] = "user://unity_ui_test/Base.controller";
	Unity2DConverter::test_guid_paths["c2c2"] = "user://unity_ui_test/Over.overrideController";
	Unity2DConverter::test_guid_paths["a1a1"] = "user://unity_ui_test/Shown.anim";
	Unity2DConverter::test_guid_paths["b1b1"] = "user://unity_ui_test/Concealed.anim";
	const String clip_head = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!74 &7400000\nAnimationClip:\n  m_Name: ";
	const String clip_tail = "  m_AnimationClipSettings:\n    m_StopTime: 0\n    m_LoopTime: 0\n";
	TestUnity2D::write_text("user://unity_ui_test/Shown.anim", clip_head + "Shown\n  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 1}\n    attribute: m_Alpha\n    path: \n    classID: 225\n" + clip_tail);
	TestUnity2D::write_text("user://unity_ui_test/Concealed.anim", clip_head + "Concealed\n  m_FloatCurves:\n  - curve:\n      m_Curve:\n      - {time: 0, value: 0}\n    attribute: m_Alpha\n    path: \n    classID: 225\n" + clip_tail);
	TestUnity2D::write_text("user://unity_ui_test/Base.controller",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!91 &9100000\nAnimatorController:\n  m_Name: Base\n"
			"  m_AnimatorParameters: []\n  m_AnimatorLayers:\n  - serializedVersion: 5\n    m_Name: Base Layer\n    m_StateMachine: {fileID: -6718000000000000001}\n"
			"--- !u!1107 &-6718000000000000001\nAnimatorStateMachine:\n  m_Name: Base Layer\n  m_ChildStates:\n  - serializedVersion: 1\n    m_State: {fileID: -6718000000000000002}\n    m_Position: {x: 10, y: 20, z: 0}\n"
			"  m_ChildStateMachines: []\n  m_AnyStateTransitions: []\n  m_EntryTransitions: []\n  m_DefaultState: {fileID: -6718000000000000002}\n"
			"--- !u!1102 &-6718000000000000002\nAnimatorState:\n  m_Name: Idle\n  m_Speed: 1\n  m_Transitions: []\n  m_Motion: {fileID: 7400000, guid: a1a1, type: 2}\n");
	TestUnity2D::write_text("user://unity_ui_test/Over.overrideController",
			"%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!221 &22100000\nAnimatorOverrideController:\n  m_Name: Over\n  m_Controller: {fileID: 9100000, guid: c1c1, type: 2}\n"
			"  m_Clips:\n  - m_OriginalClip: {fileID: 7400000, guid: a1a1, type: 2}\n    m_OverrideClip: {fileID: 7400000, guid: b1b1, type: 2}\n");
	TestUnity2D::write_text("user://unity_ui_test/Override.unity",
			String("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n") +
					TestUnity2D::go_doc(10, "Canvas", "  - component: {fileID: 11}\n  - component: {fileID: 12}\n") +
					rect_doc(11, 10, "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0, y: 0}", 0, "\n  - {fileID: 21}") +
					"--- !u!223 &12\nCanvas:\n  m_GameObject: {fileID: 10}\n  m_RenderMode: 0\n" +
					TestUnity2D::go_doc(20, "Over Panel", "  - component: {fileID: 21}\n  - component: {fileID: 22}\n  - component: {fileID: 23}\n") +
					rect_doc(21, 20, "{x: 0, y: 0}", "{x: 1, y: 1}", "{x: 0, y: 0}", "{x: 0, y: 0}", "{x: 0.5, y: 0.5}", 11, "[]") +
					"--- !u!225 &22\nCanvasGroup:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Alpha: 1\n"
					"--- !u!95 &23\nAnimator:\n  m_GameObject: {fileID: 20}\n  m_Enabled: 1\n  m_Controller: {fileID: 22100000, guid: c2c2, type: 2}\n");
	Vector<String> warnings;
	Node *root = UnitySceneConverter::convert_file("user://unity_ui_test/Override.unity", warnings);
	REQUIRE(root != nullptr);
	Control *panel = Object::cast_to<Control>(root->find_child("Over Panel", true, false));
	REQUIRE(panel != nullptr);
	AnimationPlayer *player = Object::cast_to<AnimationPlayer>(panel->find_child("AnimationPlayer", false, false));
	AnimationTree *tree = Object::cast_to<AnimationTree>(panel->find_child("AnimationTree", false, false));
	REQUIRE(player != nullptr);
	REQUIRE(tree != nullptr);
	CHECK(player->has_animation("Concealed"));
	CHECK_FALSE(player->has_animation("Shown"));
	SceneTree::get_singleton()->get_root()->add_child(root);
	tree->advance(0.1);
	CHECK(panel->get_modulate().a == doctest::Approx(0.0));
	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

} // namespace TestUnityUGUI
