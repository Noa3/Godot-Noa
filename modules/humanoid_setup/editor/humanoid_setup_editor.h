/**************************************************************************/
/*  humanoid_setup_editor.h                                               */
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

#ifdef TOOLS_ENABLED

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"

class BoneMap;
class Button;
class Label;
class Skeleton3D;

// Adds a "Set Up Humanoid" button to the skeleton page of the Advanced Import Settings.
// One click makes a BoneMap with the humanoid profile and guesses the bones from their names,
// instead of creating the map, picking the profile and starting the auto mapping by hand.
class HumanoidSetupInspectorPlugin : public EditorInspectorPlugin {
	GDCLASS(HumanoidSetupInspectorPlugin, EditorInspectorPlugin);

public:
	struct Result {
		int mapped = 0;
		int total = 0;
		PackedStringArray missing;
	};

	// Counts how many profile bones the map has a skeleton bone for.
	static Result evaluate(const Ref<BoneMap> &p_bone_map);
	static String describe(const Result &p_result);

	virtual bool can_handle(Object *p_object) override;
	virtual void parse_begin(Object *p_object) override;
};

class HumanoidSetupButton : public VBoxContainer {
	GDCLASS(HumanoidSetupButton, VBoxContainer);

	ObjectID data_object;
	Label *status_label = nullptr;
	Button *button = nullptr;

	void _pressed();

public:
	void setup(Object *p_data, const Ref<BoneMap> &p_current);
};

class HumanoidSetupEditorPlugin : public EditorPlugin {
	GDCLASS(HumanoidSetupEditorPlugin, EditorPlugin);

public:
	static void register_classes();

	virtual String get_plugin_name() const override { return "HumanoidSetup"; }
	HumanoidSetupEditorPlugin();
};

#endif // TOOLS_ENABLED
