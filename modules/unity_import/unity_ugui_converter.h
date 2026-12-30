/**************************************************************************/
/*  unity_ugui_converter.h                                                */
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

#include "unity_package_scripts.h"
#include "unity_physics_converter.h"
#include "unity_yaml.h"

#include "scene/gui/control.h"

// Converts uGUI (Canvas, RectTransform, Image, Text, TextMeshPro, Button, Toggle, Slider, InputField, ...) to Control nodes.
//
// UnitySceneConverter builds the normal Node3D tree and stashes the UI components in the metadata of each node;
// convert() then replaces every UI root (an object with a RectTransform whose parent has none) by a tree of Controls
// with the same names and hierarchy, so node paths stored for scripts stay valid. A Canvas becomes a CanvasLayer,
// whose Controls anchor to the viewport. Anchors, pivots and offsets are converted exactly (Unity's y axis points up).
class UnityUGUIConverter {
public:
	enum Kind {
		NONE,
		CANVAS,
		RECT_TRANSFORM,
		CANVAS_RENDERER,
		CANVAS_GROUP,
		IMAGE,
		RAW_IMAGE,
		TEXT,
		TMP_TEXT,
		BUTTON,
		TOGGLE,
		SLIDER,
		INPUT_FIELD,
		CANVAS_SCALER,
		LAYOUT_GROUP,
		CONTENT_SIZE_FITTER,
		LAYOUT_ELEMENT,
		SCROLL_RECT,
		SCROLLBAR,
		DROPDOWN,
		MASK,
		IGNORED, // GraphicRaycaster, EventSystem, input modules, layout helpers: no counterpart needed.
		UNSUPPORTED, // ScrollRect, Dropdown, layout groups: counted in the report.
	};

	static constexpr const char *STASH_META = "_unity_ui";

	static void release_statics();
	static Kind kind_of(const UnityYAML::Document &p_doc);
	// The known Unity package script (uGUI, URP, Cinemachine, ...) that a MonoBehaviour's script GUID names, or nullptr.
	static const UnityPackageScripts::Entry *package_script_of(const Dictionary &p_data);
	// "Horizontal", "Vertical" or "Grid" for a LAYOUT_GROUP component.
	static String layout_group_type(const UnityYAML::Document &p_doc);
	static void stash(Node3D *p_node, const UnityYAML::Document &p_component);
	static bool has_ui(const Node *p_root);

	// Names of component fields that hold references to other objects (resolved to node paths by the scene converter).
	static const Vector<String> &reference_keys();

	// Replaces the UI roots below (or equal to) p_root. Returns the new root.
	static Node *convert(Node *p_root, UnityPhysicsConverter::Host *p_host);
};
