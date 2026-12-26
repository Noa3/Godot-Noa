/**************************************************************************/
/*  animator_parameters.h                                                 */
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

#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class AnimationTree;
class LineEdit;
class VBoxContainer;

// A parameter list for AnimationTree nodes, like the Parameters tab of an animator window: every
// parameter of the tree (conditions, blend positions, ...) in one searchable place with a matching
// editor for its type. Values follow the tree while the game or preview runs.
class AnimatorParametersPanel : public EditorDock {
	GDCLASS(AnimatorParametersPanel, EditorDock);

	ObjectID tree_id;
	LineEdit *search = nullptr;
	VBoxContainer *rows = nullptr;
	String signature; // Names and types of the parameters shown; the list is rebuilt when it changes.
	double refresh_timer = 0.0;

	struct Row {
		String path;
		Variant::Type type;
		Control *control = nullptr;
	};
	Vector<Row> shown;

	AnimationTree *_get_tree() const;
	String _make_signature() const;
	void _rebuild();
	void _refresh_values();
	void _set_parameter(const String &p_path, const Variant &p_value);
	void _bool_toggled(bool p_pressed, const String &p_path);
	void _number_changed(double p_value, const String &p_path, int p_type);
	void _trigger(const String &p_path);
	void _search_changed(const String &p_text);

protected:
	void _notification(int p_what);

public:
	void edit(AnimationTree *p_tree);
	AnimatorParametersPanel();
};

class AnimatorParametersPlugin : public EditorPlugin {
	GDCLASS(AnimatorParametersPlugin, EditorPlugin);

	AnimatorParametersPanel *panel = nullptr;

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "GodotNoaAnimatorParameters"; }
	virtual void edit(Object *p_object) override;
	virtual bool handles(Object *p_object) const override;
	virtual void make_visible(bool p_visible) override;
	AnimatorParametersPlugin();
};

#endif // TOOLS_ENABLED
