/**************************************************************************/
/*  unity_ui_converter.cpp                                                */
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

#include "unity_ui_converter.h"

#include "unity_yaml.h"

#include "core/io/resource_loader.h"
#include "core/object/class_db.h"

// The UIDocument component and Unity 6.3's PanelRenderer keep the UXML file and the panel settings under slightly different names.
String UnityUIConverter::source_key(const Dictionary &p_data) {
	for (const char *key : { "sourceAsset", "uxml", "m_Uxml", "m_SourceAsset", "m_VisualTreeAsset" }) {
		if (p_data.has(key)) {
			return key;
		}
	}
	return "sourceAsset";
}

String UnityUIConverter::panel_key(const Dictionary &p_data) {
	for (const char *key : { "m_PanelSettings", "panelSettings", "m_PanelSettingsAsset" }) {
		if (p_data.has(key)) {
			return key;
		}
	}
	return "m_PanelSettings";
}

bool UnityUIConverter::is_ui_document(const Dictionary &p_data) {
	return p_data.has(source_key(p_data)) && p_data.has(panel_key(p_data));
}

bool UnityUIConverter::is_panel_settings(const Dictionary &p_data) {
	return p_data.has("m_ScaleMode") && p_data.has("m_ReferenceResolution");
}

bool UnityUIConverter::is_available() {
	return ClassDB::can_instantiate("UIDocument") && ClassDB::can_instantiate("PanelSettings");
}

Ref<Resource> UnityUIConverter::convert_panel_settings(const Dictionary &p_data, const String &p_theme_path, Vector<String> &r_warnings) {
	if (!ClassDB::can_instantiate("PanelSettings")) {
		return Ref<Resource>();
	}
	Ref<Resource> settings = Ref<Resource>(Object::cast_to<Resource>(ClassDB::instantiate("PanelSettings")));
	ERR_FAIL_COND_V(settings.is_null(), Ref<Resource>());

	// Unity: 0 ConstantPixelSize, 1 ConstantPhysicalSize, 2 ScaleWithScreenSize.
	const int unity_mode = UnityYAML::to_int(p_data.get("m_ScaleMode", 0));
	if (unity_mode == 2) {
		settings->set("scale_mode", 1);
	} else if (unity_mode == 1) {
		settings->set("scale_mode", 2);
		settings->set("reference_dpi", UnityYAML::to_float(p_data.get("m_ReferenceDpi", 96.0), 96.0));
		settings->set("fallback_dpi", UnityYAML::to_float(p_data.get("m_FallbackDpi", 96.0), 96.0));
	} else {
		settings->set("scale_mode", 0);
		settings->set("scale", UnityYAML::to_float(p_data.get("m_Scale", 1.0), 1.0));
	}
	const Variant resolution = p_data.get("m_ReferenceResolution", Variant());
	if (resolution.get_type() == Variant::DICTIONARY) {
		const Vector2 r = UnityYAML::to_vector2(resolution, Vector2(1200, 800));
		settings->set("reference_resolution", Vector2i(int(r.x), int(r.y)));
	}
	// Unity: 0 MatchWidthOrHeight, 1 Shrink, 2 Expand (same order as ours).
	settings->set("screen_match_mode", CLAMP((int)UnityYAML::to_int(p_data.get("m_ScreenMatchMode", 0)), 0, 2));
	settings->set("match", UnityYAML::to_float(p_data.get("m_Match", 0.0)));
	// The panel's own sorting order decides between panels; the document's order only inside its panel.
	settings->set_meta("unity_sorting_order", (int)UnityYAML::to_float(p_data.get("m_SortingOrder", 0.0)));

	if (!p_theme_path.is_empty()) {
		Ref<Resource> theme = ResourceLoader::exists(p_theme_path) ? ResourceLoader::load(p_theme_path, "StyleSheet") : Ref<Resource>();
		if (theme.is_valid()) {
			settings->set("theme_style_sheet", theme);
		} else {
			r_warnings.push_back("The theme style sheet " + p_theme_path + " of a PanelSettings asset could not be loaded; the built-in default theme is used.");
		}
	}
	if (UnityYAML::to_int(p_data.get("m_RenderMode", 0)) != 0) {
		r_warnings.push_back("PanelSettings render mode 'World Space' is not converted yet; the UI is drawn on the screen.");
	}
	const Variant target = p_data.get("m_TargetTexture", Variant());
	if (target.get_type() == Variant::DICTIONARY && UnityYAML::to_int(Dictionary(target).get("fileID", 0)) != 0) {
		r_warnings.push_back("PanelSettings renders into a Render Texture; this is not converted yet, the UI is drawn on the screen.");
	}
	return settings;
}

Node *UnityUIConverter::convert_ui_document(const Dictionary &p_data, const String &p_uxml_path, const Ref<Resource> &p_panel_settings, Vector<String> &r_warnings) {
	if (!ClassDB::can_instantiate("UIDocument")) {
		return nullptr;
	}
	Node *doc = Object::cast_to<Node>(ClassDB::instantiate("UIDocument"));
	ERR_FAIL_NULL_V(doc, nullptr);
	if (!p_uxml_path.is_empty()) {
		Ref<Resource> tree = ResourceLoader::exists(p_uxml_path) ? ResourceLoader::load(p_uxml_path, "VisualTreeAsset") : Ref<Resource>();
		if (tree.is_valid()) {
			doc->set("visual_tree_asset", tree);
		} else {
			r_warnings.push_back("The UXML file " + p_uxml_path + " of a UIDocument could not be loaded. Check the file for errors.");
		}
	} else {
		r_warnings.push_back("A UIDocument has no source asset (UXML file) assigned.");
	}
	if (p_panel_settings.is_valid()) {
		doc->set("panel_settings", p_panel_settings);
	} else {
		r_warnings.push_back("A UIDocument has no PanelSettings; Unity draws nothing in that case, here the default settings are used.");
	}
	int panel_order = 0;
	if (p_panel_settings.is_valid() && p_panel_settings->has_meta("unity_sorting_order")) {
		panel_order = p_panel_settings->get_meta("unity_sorting_order");
	}
	// Panels first, the document order within a panel.
	doc->set("sorting_order", panel_order * 1000 + (int)CLAMP(UnityYAML::to_int(p_data.get("m_SortingOrder", 0)), (int64_t)-999, (int64_t)999));
	const Variant parent = p_data.get("m_ParentUI", Variant());
	if (parent.get_type() == Variant::DICTIONARY && UnityYAML::to_int(Dictionary(parent).get("fileID", 0)) != 0) {
		r_warnings.push_back("A UIDocument is nested below another UIDocument (Parent UI). It is converted as a separate document.");
	}
	return doc;
}
