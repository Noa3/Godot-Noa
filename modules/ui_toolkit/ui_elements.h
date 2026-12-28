/**************************************************************************/
/*  ui_elements.h                                                         */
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

#include "core/object/ref_counted.h"
#include "scene/gui/control.h"

// Static helpers for scripts: class lists, names, inline styles and queries on any Control (a Label or a Button has no
// VisualElement methods). Same names as Unity's VisualElement API where one exists.
class UIElements : public Object {
	GDCLASS(UIElements, Object);

protected:
	static void _bind_methods();

public:
	static void set_element_type(Control *p_element, const String &p_type);
	static String get_element_type(Control *p_element);
	static PackedStringArray get_class_list(Control *p_element);
	static void set_element_name(Control *p_element, const String &p_name);
	static String get_element_name(Control *p_element);
	static void add_to_class_list(Control *p_element, const String &p_class);
	static void remove_from_class_list(Control *p_element, const String &p_class);
	static bool class_list_contains(Control *p_element, const String &p_class);
	static void toggle_in_class_list(Control *p_element, const String &p_class);
	static void set_style_property(Control *p_element, const String &p_property, const String &p_value);
	static void set_inline_style(Control *p_element, const String &p_style);
	static void add_style_sheet(Control *p_element, const Ref<class StyleSheet> &p_sheet);
	static void set_enabled(Control *p_element, bool p_enabled);
	static Control *query(Control *p_root, const String &p_selector);
	static TypedArray<Control> query_all(Control *p_root, const String &p_selector);
	static void restyle(Control *p_element);
};
