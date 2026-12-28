/**************************************************************************/
/*  test_unity_ui.h                                                       */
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

#include "../unity_ui_converter.h"
#include "../unity_yaml.h"

#include "core/io/file_access.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestUnityUI {

static Dictionary first_data(const String &p_text) {
	Vector<UnityYAML::Document> docs;
	UnityYAML::parse_documents("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" + p_text, docs);
	return docs.is_empty() ? Dictionary() : docs[0].data;
}

static const char *PANEL_YAML =
		"--- !u!114 &11400000\n"
		"MonoBehaviour:\n"
		"  m_ObjectHideFlags: 0\n"
		"  m_Script: {fileID: 19101, guid: 0000000000000000e000000000000000, type: 0}\n"
		"  m_Name: PanelSettings\n"
		"  themeUss: {fileID: -4733365628477956816, guid: aaaa, type: 3}\n"
		"  m_ScaleMode: 2\n"
		"  m_Scale: 1\n"
		"  m_ReferenceDpi: 96\n"
		"  m_ReferenceResolution: {x: 1920, y: 1080}\n"
		"  m_ScreenMatchMode: 1\n"
		"  m_Match: 0.25\n"
		"  m_SortingOrder: 0\n"
		"  m_RenderMode: 0\n"
		"  m_TargetTexture: {fileID: 0}\n";

static const char *DOCUMENT_YAML =
		"--- !u!114 &1234\n"
		"MonoBehaviour:\n"
		"  m_Script: {fileID: 19102, guid: 0000000000000000e000000000000000, type: 0}\n"
		"  m_Name: \n"
		"  m_PanelSettings: {fileID: 11400000, guid: bbbb, type: 2}\n"
		"  m_ParentUI: {fileID: 0}\n"
		"  sourceAsset: {fileID: 9197481963319205126, guid: cccc, type: 3}\n"
		"  m_SortingOrder: 7\n";

TEST_CASE("[UnityUI] Components are recognised by their fields") {
	const Dictionary panel = first_data(PANEL_YAML);
	const Dictionary doc = first_data(DOCUMENT_YAML);
	CHECK(UnityUIConverter::is_panel_settings(panel));
	CHECK_FALSE(UnityUIConverter::is_ui_document(panel));
	CHECK(UnityUIConverter::is_ui_document(doc));
	CHECK_FALSE(UnityUIConverter::is_panel_settings(doc));
	// A script of the user's own with other fields is not taken for one of them.
	CHECK_FALSE(UnityUIConverter::is_ui_document(first_data("--- !u!114 &5\nMonoBehaviour:\n  speed: 3\n")));
}

TEST_CASE("[UnityUI] PanelSettings and UIDocument are converted") {
	if (!UnityUIConverter::is_available()) {
		return; // The ui_toolkit module is not part of this build.
	}
	Vector<String> warnings;
	Ref<Resource> panel = UnityUIConverter::convert_panel_settings(first_data(PANEL_YAML), String(), warnings);
	REQUIRE(panel.is_valid());
	CHECK(int(panel->get("scale_mode")) == 1);
	CHECK(Vector2i(panel->get("reference_resolution")) == Vector2i(1920, 1080));
	CHECK(int(panel->get("screen_match_mode")) == 1);
	CHECK(float(panel->get("match")) == doctest::Approx(0.25));
	CHECK(warnings.is_empty());

	// Constant physical size keeps Unity's reference DPI.
	warnings.clear();
	Ref<Resource> physical = UnityUIConverter::convert_panel_settings(first_data("--- !u!114 &1\nMonoBehaviour:\n  m_ScaleMode: 1\n  m_Scale: 2\n  m_ReferenceDpi: 120\n  m_ReferenceResolution: {x: 800, y: 600}\n  m_RenderMode: 1\n"), String(), warnings);
	REQUIRE(physical.is_valid());
	CHECK(int(physical->get("scale_mode")) == 2);
	CHECK(float(physical->get("reference_dpi")) == doctest::Approx(120.0));
	CHECK(warnings.size() == 1); // world space

	const String uxml_path = OS::get_singleton()->get_cache_path().path_join("unity_ui_test.uxml");
	{
		Ref<FileAccess> f = FileAccess::open(uxml_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("<ui:UXML xmlns:ui=\"UnityEngine.UIElements\"><ui:Label name=\"a\" text=\"x\"/></ui:UXML>");
	}
	warnings.clear();
	Node *doc = UnityUIConverter::convert_ui_document(first_data(DOCUMENT_YAML), uxml_path, panel, warnings);
	REQUIRE(doc != nullptr);
	CHECK(doc->get_class() == "UIDocument");
	CHECK(Ref<Resource>(doc->get("visual_tree_asset")).is_valid());
	CHECK(Ref<Resource>(doc->get("panel_settings")) == panel);
	CHECK(int(doc->get("sorting_order")) == 7);
	CHECK(warnings.is_empty());
	memdelete(doc);

	// Missing pieces are reported, not hidden.
	warnings.clear();
	doc = UnityUIConverter::convert_ui_document(first_data(DOCUMENT_YAML), String(), Ref<Resource>(), warnings);
	REQUIRE(doc != nullptr);
	CHECK(warnings.size() == 2);
	memdelete(doc);
}

} // namespace TestUnityUI
