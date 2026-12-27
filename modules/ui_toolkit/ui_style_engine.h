/**************************************************************************/
/*  ui_style_engine.h                                                     */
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

#include "scene/gui/control.h"

namespace UITK {

// Frees the computed styles kept per element. Called at shutdown.
void clear_runtime_data();

// Per-element data. Every element is a plain Godot Control; USS data lives in its metadata so any Control type
// (Label, Button, ...) can be styled without a wrapper class.
namespace Element {

String get_type(const Control *p_element);
void set_type(Control *p_element, const String &p_type);

String get_name(const Control *p_element);
void set_name(Control *p_element, const String &p_name);

PackedStringArray get_classes(const Control *p_element);
void set_classes(Control *p_element, const PackedStringArray &p_classes);
bool has_class(const Control *p_element, const String &p_class);
void add_class(Control *p_element, const String &p_class);
void remove_class(Control *p_element, const String &p_class);

uint32_t get_state(const Control *p_element);
void set_state_bit(Control *p_element, uint32_t p_bit, bool p_on);

String get_inline_style(const Control *p_element);
// Replaces the inline style (a list of `property: value;` declarations). Messages carry p_source_path.
void set_inline_style(Control *p_element, const String &p_style, const String &p_source_path = String());
// Sets or replaces a single inline declaration.
void set_inline_property(Control *p_element, const String &p_property, const String &p_value);

TypedArray<StyleSheet> get_style_sheets(const Control *p_element);
void set_style_sheets(Control *p_element, const TypedArray<StyleSheet> &p_sheets);
void add_style_sheet(Control *p_element, const Ref<StyleSheet> &p_sheet);

bool is_root(const Control *p_element);
void set_root(Control *p_element, bool p_root);

Ref<UIComputedStyle> get_style(const Control *p_element);
// The style that is drawn and laid out: the computed style, or the interpolated one while a transition runs.
Ref<UIComputedStyle> get_displayed_style(const Control *p_element);
void set_displayed_style(Control *p_element, const Ref<UIComputedStyle> &p_style);
// Marks an element whose state signals are already connected (UXML-built elements).
void set_states_hooked(Control *p_element);
void set_computed_style(Control *p_element, const Ref<UIComputedStyle> &p_style);
String get_inline_style_cached(const Control *p_element);
Ref<StyleSheet> get_inline_sheet(const Control *p_element);
Control *get_parent_element(const Control *p_element);

} //namespace Element

class StyleEngine {
	struct Match {
		int specificity;
		int order;
		const Rule *rule;
		String base_dir;
	};

	static bool _matches_part(const SelectorPart &p_part, const Control *p_element);
	static bool _matches_from(const Selector &p_selector, int p_index, const Control *p_element);
	static void _collect_sheets(const Ref<StyleSheet> &p_sheet, Vector<Ref<StyleSheet>> &r_out, int p_depth);
	static void _restyle_recursive(Control *p_element, const Vector<Ref<StyleSheet>> &p_sheets, const UIComputedStyle *p_parent_style);
	static void _apply_to_control(Control *p_element, const UIComputedStyle &p_style);
	static void _ensure_state_hooks(Control *p_element);
	static void _state_changed(uint64_t p_object_id, int p_state_bit, bool p_on);
	static void _toggled(bool p_on, uint64_t p_object_id);

public:
	// Applies a style to the control without running the cascade (used while a transition runs).
	static void apply_style(Control *p_element, const UIComputedStyle &p_style) { _apply_to_control(p_element, p_style); }
	static void apply_style(Control *p_element, const Ref<UIComputedStyle> &p_style) { _apply_to_control(p_element, *p_style.ptr()); }

	static bool matches(const Selector &p_selector, const Control *p_element) { return !p_selector.parts.is_empty() && _matches_from(p_selector, p_selector.parts.size() - 1, p_element); }

	// Resolves the cascade for p_element and everything below it and applies the result to the controls.
	static void restyle(Control *p_element);

	// The rules that apply to an element, lowest precedence first, as dictionaries with the keys `selector`,
	// `specificity`, `source` ("path:line", or "inline"), `declarations` ("property: value; ...").
	// Used by the UI Builder to show where a style comes from.
	static Array get_matching_rules(Control *p_element);

	// Finds elements by a selector (same syntax as in a style sheet, without commas).
	static Control *query(Control *p_root, const String &p_selector);
	static TypedArray<Control> query_all(Control *p_root, const String &p_selector);
};

} //namespace UITK
