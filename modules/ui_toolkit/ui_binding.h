/**************************************************************************/
/*  ui_binding.h                                                          */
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

#include "core/object/object.h"
#include "core/object/ref_counted.h"
#include "scene/gui/control.h"

// Runtime data binding, same idea as Unity 6's runtime binding system: an element has a data source (a Dictionary, an
// Object or an Array) and bindings that connect a property of the element to a path in that source.
//
//   <ui:VisualElement data-source-path="player">
//     <ui:Label><Bindings><ui:DataBinding property="text" data-source-path="name"/></Bindings></ui:Label>
//   </ui:VisualElement>
//
// The data source is found on the element or the closest ancestor that has one; `data-source-path` values of the
// elements in between are joined (`player` + `name` = `player.name`). Paths use dots and `[index]`.
// Changes are detected once per frame, so no change signals are needed on the data.
namespace UITK {
namespace Binding {

enum Mode {
	MODE_TWO_WAY,
	MODE_TO_TARGET,
	MODE_TO_SOURCE,
	MODE_TO_TARGET_ONCE,
};

Mode mode_from_string(const String &p_mode);

void set_data_source(Control *p_element, const Variant &p_source);
Variant get_data_source(const Control *p_element);
bool has_data_source(const Control *p_element);
void set_data_source_path(Control *p_element, const String &p_path);
String get_data_source_path(const Control *p_element);

// Adds a binding of p_property of p_element to p_path. The converters are optional: `func(value) -> value`.
void add_binding(Control *p_element, const String &p_property, const String &p_path, Mode p_mode = MODE_TWO_WAY, const Callable &p_to_target = Callable(), const Callable &p_to_source = Callable());
void clear_bindings(Control *p_element);
int get_binding_count(const Control *p_element);
// Same, for an element that may already be gone.
int get_binding_count(ObjectID p_element_id);

// Runs one update pass now. Normally it runs every frame by itself. p_root limits it to an element and its children.
void update(Control *p_root = nullptr);

// Reads and writes values by path. Exposed for tests and scripts.
bool get_path_value(const Variant &p_root, const String &p_path, Variant &r_value);
bool set_path_value(const Variant &p_root, const String &p_path, const Variant &p_value);

// Frees everything at shutdown.
void cleanup();

} //namespace Binding
} //namespace UITK

// Script access to the binding functions.
class UIBinding : public Object {
	GDCLASS(UIBinding, Object);

protected:
	static void _bind_methods();

public:
	enum BindingMode {
		TWO_WAY = UITK::Binding::MODE_TWO_WAY,
		TO_TARGET = UITK::Binding::MODE_TO_TARGET,
		TO_SOURCE = UITK::Binding::MODE_TO_SOURCE,
		TO_TARGET_ONCE = UITK::Binding::MODE_TO_TARGET_ONCE,
	};

	static void set_data_source(Control *p_element, const Variant &p_source);
	static Variant get_data_source(Control *p_element);
	static void set_data_source_path(Control *p_element, const String &p_path);
	static String get_data_source_path(Control *p_element);
	static void add_binding(Control *p_element, const String &p_property, const String &p_path, BindingMode p_mode, const Callable &p_to_target, const Callable &p_to_source);
	static void clear_bindings(Control *p_element);
	static void update(Control *p_root);
};

VARIANT_ENUM_CAST(UIBinding::BindingMode);
