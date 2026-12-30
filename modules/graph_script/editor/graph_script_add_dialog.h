/**************************************************************************/
/*  graph_script_add_dialog.h                                             */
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

#include "../graph_script_nodes.h"

#include "scene/gui/dialogs.h"

class Label;
class LineEdit;
class Tree;
class TreeItem;

// The Add menu of the graph: a searchable tree of statements to insert, grouped by
// category, with the description from the function's doc comment.
class GraphScriptAddDialog : public ConfirmationDialog {
	GDCLASS(GraphScriptAddDialog, ConfirmationDialog);

	LineEdit *search = nullptr;
	Tree *tree = nullptr;
	Label *info = nullptr;
	Vector<GraphScriptNodeEntry> entries;
	Callable picked_callback; // Called with (code: String, custom: bool).

	TreeItem *_get_folder(const String &p_path, TreeItem *p_root, HashMap<String, TreeItem *> &r_folders);
	void _update_tree();
	void _search_changed(const String &p_text);
	void _search_submitted(const String &p_text);
	void _item_selected();
	void _confirmed();
	const GraphScriptNodeEntry *_get_selected_entry() const;

public:
	void set_picked_callback(const Callable &p_callback) { picked_callback = p_callback; }
	// The indices of p_entries in the order the menus show them: what is at hand first
	// ("This Function", then the common methods, the basics, this script), then the rest by
	// category, each category in the order its entries were made in.
	static Vector<int> get_menu_order(const Vector<GraphScriptNodeEntry> &p_entries);
	// What the menus show about an entry: the signature and the description.
	static String get_entry_info(const GraphScriptNodeEntry &p_entry);
	// p_title replaces the default title (used when the menu was opened from a wire).
	void popup_entries(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_title = String());

	GraphScriptAddDialog();
};
