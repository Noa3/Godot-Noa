/**************************************************************************/
/*  unity_ui_converter.h                                                  */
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

#include "core/io/resource.h"
#include "core/object/ref_counted.h"
#include "core/string/ustring.h"
#include "core/variant/dictionary.h"
#include "scene/main/node.h"

// Converts the serialized data of Unity's UI Toolkit components: UIDocument (a MonoBehaviour that points to a
// .uxml file and a PanelSettings asset) and PanelSettings assets. The Godot side is the ui_toolkit module, which is
// looked up by class name, so unity_import also builds without it (the component is then reported and skipped).
// The .uxml and .uss files themselves need no conversion: the ui_toolkit loader reads them as they are.
class UnityUIConverter {
public:
	// The built-in UIDocument script has no project file, so the component is recognised by its fields.
	static String source_key(const Dictionary &p_data);
	static String panel_key(const Dictionary &p_data);
	static bool is_ui_document(const Dictionary &p_data);
	static bool is_panel_settings(const Dictionary &p_data);
	// True when the classes needed to represent the result exist in this build.
	static bool is_available();

	// Returns a PanelSettings resource, or null when ui_toolkit is not in the build. p_theme_path is the project path of
	// the theme style sheet (.tss) or empty.
	static Ref<Resource> convert_panel_settings(const Dictionary &p_data, const String &p_theme_path, Vector<String> &r_warnings);
	// Returns a UIDocument node, or null when ui_toolkit is not in the build.
	static Node *convert_ui_document(const Dictionary &p_data, const String &p_uxml_path, const Ref<Resource> &p_panel_settings, Vector<String> &r_warnings);
};
