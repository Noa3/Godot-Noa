/**************************************************************************/
/*  light_overview_panel.h                                                */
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

class CheckBox;
class ColorPickerButton;
class LineEdit;
class OptionButton;
class SpinBox;
class Tree;
class TreeItem;
class Label;

// Window > Light Overview (Project > Tools > Light Overview): all lights, reflection probes and emissive
// materials of the edited scene in one table. Search, sort by clicking a column title, edit a cell, or
// change one property of all selected rows at once. Every change is one undo step.
class LightOverviewPanel : public EditorDock {
	GDCLASS(LightOverviewPanel, EditorDock);

	enum Column {
		COL_NAME,
		COL_TYPE,
		COL_ENABLED,
		COL_ENERGY,
		COL_COLOR,
		COL_SHADOW,
		COL_RANGE,
		COL_MAX,
	};

	LineEdit *search = nullptr;
	OptionButton *filter = nullptr;
	Tree *tree = nullptr;
	Label *status = nullptr;
	OptionButton *bulk_column = nullptr;
	CheckBox *bulk_check = nullptr;
	SpinBox *bulk_number = nullptr;
	ColorPickerButton *bulk_color = nullptr;
	CheckBox *bulk_multiply = nullptr;
	bool rebuilding = false;
	bool refresh_queued = false;
	int sort_column = COL_NAME;
	bool sort_ascending = true;

	static const char *_column_key(int p_column);
	Array _selected_objects() const;
	void _rebuild();
	void _queue_refresh();
	void _item_edited();
	void _column_title_clicked(int p_column, int p_button);
	void _item_activated();
	void _bulk_column_changed(int p_index);
	void _apply_bulk();
	void _select_all();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	LightOverviewPanel();
};

class LightOverviewPlugin : public EditorPlugin {
	GDCLASS(LightOverviewPlugin, EditorPlugin);

	LightOverviewPanel *panel = nullptr;
	void _open();

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "GodotNoaLightOverview"; }
	LightOverviewPlugin();
	~LightOverviewPlugin();
};

#endif // TOOLS_ENABLED
