/**************************************************************************/
/*  visual_element.h                                                      */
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

#include "ui_style.h"
#include "uss_sheet.h"

#include "scene/gui/container.h"
#include "scene/resources/style_box_flat.h"
#include "scene/resources/style_box_texture.h"
#include "scene/resources/texture.h"

// Paints the background of an element: colour and border box, background image (size, position, repeat, 9-slice).
// A VisualElement owns one; the plain Godot controls (Button, Label, ...) get one through UIBackgroundPaint::attach.
struct UIBackgroundPaint {
	Ref<StyleBoxFlat> box;
	Ref<StyleBoxTexture> sliced_box;
	Ref<Texture2D> texture;
	Color tint = Color(1, 1, 1, 1);
	UITK::BackgroundScale scale = UITK::BG_STRETCH_TO_FILL;
	Vector4 border; // border widths, used to inset the image
	UITK::BackgroundSizeMode size_mode = UITK::BGSIZE_NONE;
	UITK::Length image_size[2];
	UITK::Length position[2];
	bool repeat[2] = { false, false };

	void set_style(const UITK::UIComputedStyle &p_style);
	void draw(CanvasItem *p_item, const Rect2 &p_rect) const;
	// For tests and debugging: what is drawn where (image_rect, scale/size mode, slice values, texture size).
	Dictionary debug_info(const Rect2 &p_rect) const;
	bool has_image() const { return texture.is_valid(); }
	// Makes a plain control draw its background image below its own content (the "draw" signal runs first).
	static void attach(Control *p_control, const UITK::UIComputedStyle &p_style);

private:
	void _draw_image(CanvasItem *p_item, const Rect2 &p_inner) const;
	bool _image_geometry(const Rect2 &p_inner, Size2 &r_size, Vector2 &r_origin) const;
};

// The basic element of the UI Toolkit module, same role as Unity's VisualElement: a rectangle that can be styled with
// USS and lays out its children with flexbox (row/column, wrap, grow/shrink, align, justify, absolute positioning).
// It is a Container, so it works anywhere in Godot's UI; the other elements (Label, Button, ...) are the normal
// Godot controls, styled through the same metadata.
class VisualElement : public Container {
	GDCLASS(VisualElement, Container);

	UIBackgroundPaint background;
	bool restyle_queued = false;
	bool layout_in_progress = false;

	struct Item;
	void _layout();
	void _measure_children(Vector<Item> &r_items, Vector<Item> &r_absolute, const UITK::UIComputedStyle &p_self, float p_content_width, float p_content_height) const;
	void _do_restyle();
	void _queue_restyle();

	const UITK::UIComputedStyle &_self_style() const;
	void _fit_child(Control *p_control, const Rect2 &p_rect);
	static void _apply_transform(Control *p_control, const UITK::UIComputedStyle &p_style, const Size2 &p_size);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// Called by the style engine after the cascade ran for this element.
	void _style_changed(const UITK::UIComputedStyle &p_style);
	// Called by pseudo-class tracking (mouse over, focus, pressed) of any element below this one.
	void _element_state_changed(uint64_t p_object_id, int p_state_bit, bool p_on);
	void _element_toggled(bool p_on, uint64_t p_object_id);

	void request_layout();
	// Computed background, rect and visibility of this element, for GDScript debugging.
	Dictionary get_debug_style() const;

	// Frees shared data at shutdown.
	static void cleanup();

	virtual Size2 get_minimum_size() const override;
	Size2 get_preferred_size() const;

	void set_element_name(const String &p_name);
	String get_element_name() const;
	void set_classes(const PackedStringArray &p_classes);
	PackedStringArray get_classes() const;
	void set_inline_style(const String &p_style);
	String get_inline_style() const;
	void set_style_sheets(const TypedArray<StyleSheet> &p_sheets);
	TypedArray<StyleSheet> get_style_sheets() const;

	void add_to_class_list(const String &p_class);
	void remove_from_class_list(const String &p_class);
	bool class_list_contains(const String &p_class) const;
	void toggle_in_class_list(const String &p_class);
	Control *query(const String &p_selector);
	TypedArray<Control> query_all(const String &p_selector);
	void set_style_property(const String &p_property, const String &p_value);
	void refresh_styles();

	VisualElement();
};
