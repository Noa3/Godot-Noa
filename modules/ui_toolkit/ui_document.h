/**************************************************************************/
/*  ui_document.h                                                         */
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

#include "uss_sheet.h"
#include "visual_element.h"
#include "visual_tree_asset.h"

#include "core/io/resource.h"
#include "scene/gui/control.h"

// Same role as Unity's PanelSettings: how a UIDocument is scaled and which theme style sheet it starts from.
class PanelSettings : public Resource {
	GDCLASS(PanelSettings, Resource);

public:
	enum ScaleMode {
		SCALE_CONSTANT_PIXEL_SIZE,
		SCALE_WITH_SCREEN_SIZE,
		SCALE_CONSTANT_PHYSICAL_SIZE,
	};
	enum ScreenMatchMode {
		MATCH_WIDTH_OR_HEIGHT,
		MATCH_SHRINK,
		MATCH_EXPAND,
	};

private:
	ScaleMode scale_mode = SCALE_CONSTANT_PIXEL_SIZE;
	float scale = 1.0f;
	Vector2i reference_resolution = Vector2i(1200, 800);
	ScreenMatchMode screen_match_mode = MATCH_WIDTH_OR_HEIGHT;
	float match = 0.0f;
	float reference_dpi = 96.0f;
	float fallback_dpi = 96.0f;
	bool use_safe_area = false;
	Ref<StyleSheet> theme_style_sheet;

protected:
	static void _bind_methods();

public:
	void set_scale_mode(ScaleMode p_mode);
	ScaleMode get_scale_mode() const { return scale_mode; }
	void set_scale(float p_scale);
	float get_scale() const { return scale; }
	void set_reference_resolution(const Vector2i &p_resolution);
	Vector2i get_reference_resolution() const { return reference_resolution; }
	void set_screen_match_mode(ScreenMatchMode p_mode);
	ScreenMatchMode get_screen_match_mode() const { return screen_match_mode; }
	void set_match(float p_match);
	float get_match() const { return match; }
	void set_reference_dpi(float p_dpi);
	float get_reference_dpi() const { return reference_dpi; }
	void set_fallback_dpi(float p_dpi);
	float get_fallback_dpi() const { return fallback_dpi; }
	// Keeps the UI out of display cutouts and system bars (phones, TVs with overscan).
	void set_use_safe_area(bool p_enable);
	bool get_use_safe_area() const { return use_safe_area; }
	void set_theme_style_sheet(const Ref<StyleSheet> &p_sheet);
	Ref<StyleSheet> get_theme_style_sheet() const { return theme_style_sheet; }

	// The factor applied to the UI for a given viewport size.
	float compute_scale(const Size2 &p_viewport_size) const;
};

VARIANT_ENUM_CAST(PanelSettings::ScaleMode);
VARIANT_ENUM_CAST(PanelSettings::ScreenMatchMode);

// Same role as Unity's UIDocument component: shows a UXML file as part of the scene.
class UIDocument : public Control {
	GDCLASS(UIDocument, Control);

	Ref<VisualTreeAsset> visual_tree_asset;
	Ref<PanelSettings> panel_settings;
	VisualElement *root = nullptr;
	ObjectID root_id; // a script can free the root (RemoveFromHierarchy); the id tells whether the pointer is still good
	bool _root_alive() const { return root != nullptr && ObjectDB::get_instance(root_id) == root; }
	void _free_root();
	bool rebuild_queued = false;
	int sorting_order = 0;
	Variant data_source;

	void _queue_rebuild();
	void _do_rebuild();
	void _update_scale();
	Rect2 _get_safe_margins() const;
	bool navigation_focus = true;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	static Ref<StyleSheet> get_default_theme();
	// Frees shared data at shutdown.
	static void cleanup();

	void set_visual_tree_asset(const Ref<VisualTreeAsset> &p_asset);
	Ref<VisualTreeAsset> get_visual_tree_asset() const { return visual_tree_asset; }
	void set_panel_settings(const Ref<PanelSettings> &p_settings);
	Ref<PanelSettings> get_panel_settings() const { return panel_settings; }

	// The element built from the UXML file. Null until the document is in the tree.
	VisualElement *get_root_visual_element() const { return _root_alive() ? root : nullptr; }
	void rebuild();
	// Unity's sorting order: documents with a higher value are drawn above. Uses the node's Z index.
	void set_sorting_order(int p_order);
	int get_sorting_order() const { return sorting_order; }
	// The object the bindings of this document read from and write to (see UIBinding).
	void set_data_source(const Variant &p_source);
	Variant get_data_source() const { return data_source; }

	// Keyboard and gamepad: when nothing is focused, the first press of a navigation key (arrows, Tab, d-pad, accept)
	// focuses the first focusable element of this document, like Unity's navigation does. Focus then moves by position.
	void set_navigation_focus(bool p_enable) { navigation_focus = p_enable; }
	bool get_navigation_focus() const { return navigation_focus; }
	// Focuses the first focusable element (null when there is none).
	Control *focus_first();
	virtual void unhandled_input(const Ref<InputEvent> &p_event) override;

	UIDocument();
};
