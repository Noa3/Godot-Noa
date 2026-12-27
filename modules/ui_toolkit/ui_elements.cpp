/**************************************************************************/
/*  ui_elements.cpp                                                       */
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

#include "ui_elements.h"

#include "ui_style_engine.h"

#include "core/object/class_db.h"
#include "scene/gui/base_button.h"

using namespace UITK;

void UIElements::set_element_type(Control *p_element, const String &p_type) {
	ERR_FAIL_NULL(p_element);
	Element::set_type(p_element, p_type);
}

String UIElements::get_element_type(Control *p_element) {
	ERR_FAIL_NULL_V(p_element, String());
	return Element::get_type(p_element);
}

PackedStringArray UIElements::get_class_list(Control *p_element) {
	ERR_FAIL_NULL_V(p_element, PackedStringArray());
	return Element::get_classes(p_element);
}

void UIElements::set_element_name(Control *p_element, const String &p_name) {
	ERR_FAIL_NULL(p_element);
	Element::set_name(p_element, p_name);
}

String UIElements::get_element_name(Control *p_element) {
	ERR_FAIL_NULL_V(p_element, String());
	return Element::get_name(p_element);
}

void UIElements::add_to_class_list(Control *p_element, const String &p_class) {
	ERR_FAIL_NULL(p_element);
	Element::add_class(p_element, p_class);
}

void UIElements::remove_from_class_list(Control *p_element, const String &p_class) {
	ERR_FAIL_NULL(p_element);
	Element::remove_class(p_element, p_class);
}

bool UIElements::class_list_contains(Control *p_element, const String &p_class) {
	ERR_FAIL_NULL_V(p_element, false);
	return Element::has_class(p_element, p_class);
}

void UIElements::toggle_in_class_list(Control *p_element, const String &p_class) {
	ERR_FAIL_NULL(p_element);
	if (Element::has_class(p_element, p_class)) {
		Element::remove_class(p_element, p_class);
	} else {
		Element::add_class(p_element, p_class);
	}
}

void UIElements::set_style_property(Control *p_element, const String &p_property, const String &p_value) {
	ERR_FAIL_NULL(p_element);
	Element::set_inline_property(p_element, p_property, p_value);
}

void UIElements::set_inline_style(Control *p_element, const String &p_style) {
	ERR_FAIL_NULL(p_element);
	Element::set_inline_style(p_element, p_style);
}

void UIElements::add_style_sheet(Control *p_element, const Ref<StyleSheet> &p_sheet) {
	ERR_FAIL_NULL(p_element);
	Element::add_style_sheet(p_element, p_sheet);
}

void UIElements::set_enabled(Control *p_element, bool p_enabled) {
	ERR_FAIL_NULL(p_element);
	if (BaseButton *b = Object::cast_to<BaseButton>(p_element)) {
		b->set_disabled(!p_enabled);
	}
	Element::set_state_bit(p_element, STATE_DISABLED, !p_enabled);
	StyleEngine::restyle(p_element);
}

Control *UIElements::query(Control *p_root, const String &p_selector) {
	ERR_FAIL_NULL_V(p_root, nullptr);
	return StyleEngine::query(p_root, p_selector);
}

TypedArray<Control> UIElements::query_all(Control *p_root, const String &p_selector) {
	ERR_FAIL_NULL_V(p_root, TypedArray<Control>());
	return StyleEngine::query_all(p_root, p_selector);
}

void UIElements::restyle(Control *p_element) {
	ERR_FAIL_NULL(p_element);
	StyleEngine::restyle(p_element);
}

void UIElements::_bind_methods() {
	ClassDB::bind_static_method("UIElements", D_METHOD("set_element_type", "element", "type"), &UIElements::set_element_type);
	ClassDB::bind_static_method("UIElements", D_METHOD("get_element_type", "element"), &UIElements::get_element_type);
	ClassDB::bind_static_method("UIElements", D_METHOD("get_class_list", "element"), &UIElements::get_class_list);
	ClassDB::bind_static_method("UIElements", D_METHOD("set_element_name", "element", "name"), &UIElements::set_element_name);
	ClassDB::bind_static_method("UIElements", D_METHOD("get_element_name", "element"), &UIElements::get_element_name);
	ClassDB::bind_static_method("UIElements", D_METHOD("add_to_class_list", "element", "class_name"), &UIElements::add_to_class_list);
	ClassDB::bind_static_method("UIElements", D_METHOD("remove_from_class_list", "element", "class_name"), &UIElements::remove_from_class_list);
	ClassDB::bind_static_method("UIElements", D_METHOD("class_list_contains", "element", "class_name"), &UIElements::class_list_contains);
	ClassDB::bind_static_method("UIElements", D_METHOD("toggle_in_class_list", "element", "class_name"), &UIElements::toggle_in_class_list);
	ClassDB::bind_static_method("UIElements", D_METHOD("set_style_property", "element", "property", "value"), &UIElements::set_style_property);
	ClassDB::bind_static_method("UIElements", D_METHOD("set_inline_style", "element", "style"), &UIElements::set_inline_style);
	ClassDB::bind_static_method("UIElements", D_METHOD("add_style_sheet", "element", "style_sheet"), &UIElements::add_style_sheet);
	ClassDB::bind_static_method("UIElements", D_METHOD("set_enabled", "element", "enabled"), &UIElements::set_enabled);
	ClassDB::bind_static_method("UIElements", D_METHOD("query", "root", "selector"), &UIElements::query);
	ClassDB::bind_static_method("UIElements", D_METHOD("query_all", "root", "selector"), &UIElements::query_all);
	ClassDB::bind_static_method("UIElements", D_METHOD("restyle", "element"), &UIElements::restyle);
}
