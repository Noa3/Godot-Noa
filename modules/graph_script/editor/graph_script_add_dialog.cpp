/**************************************************************************/
/*  graph_script_add_dialog.cpp                                           */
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

#include "graph_script_add_dialog.h"

#include "core/object/callable_mp.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/tree.h"

namespace {
int category_rank(const GraphScriptNodeEntry &p_entry) {
	if ((p_entry.engine && p_entry.category == "Common") || p_entry.category == "This Function") {
		return 0; // What is at hand comes first.
	}
	if (p_entry.category == "Basics") {
		return 1;
	}
	if (p_entry.category == "This Script") {
		return 2;
	}
	return p_entry.engine ? 3 : 4;
}

struct EntryOrder {
	const Vector<GraphScriptNodeEntry> *entries;
	explicit EntryOrder(const Vector<GraphScriptNodeEntry> *p_entries) :
			entries(p_entries) {}
	bool operator()(int p_a, int p_b) const {
		const GraphScriptNodeEntry &a = (*entries)[p_a];
		const GraphScriptNodeEntry &b = (*entries)[p_b];
		const int ra = category_rank(a);
		const int rb = category_rank(b);
		if (ra != rb) {
			return ra < rb;
		}
		if (ra <= 0 || ra == 3) {
			return p_a < p_b; // Class members and the common ones keep the order they were made in.
		}
		if (a.category != b.category) {
			return a.category.naturalnocasecmp_to(b.category) < 0;
		}
		return p_a < p_b; // Keep the order of the script inside a category.
	}
};
} // namespace

Vector<int> GraphScriptAddDialog::get_menu_order(const Vector<GraphScriptNodeEntry> &p_entries) {
	Vector<int> order;
	for (int i = 0; i < p_entries.size(); i++) {
		order.push_back(i);
	}
	order.sort_custom<EntryOrder>(EntryOrder(&p_entries));
	return order;
}

String GraphScriptAddDialog::get_entry_info(const GraphScriptNodeEntry &p_entry) {
	String text = p_entry.signature.is_empty() ? p_entry.name : p_entry.signature;
	text += "\n" + p_entry.category + (p_entry.source_path.is_empty() ? String() : " - " + p_entry.source_path);
	if (!p_entry.description.is_empty()) {
		text += "\n\n" + p_entry.description;
	}
	if (!p_entry.code.is_empty()) {
		text += "\n\n" + TTR("Adds:") + " " + p_entry.code.replace("\n", " ");
	}
	return text;
}

TreeItem *GraphScriptAddDialog::_get_folder(const String &p_path, TreeItem *p_root, HashMap<String, TreeItem *> &r_folders) {
	if (p_path.is_empty()) {
		return p_root;
	}
	TreeItem **found = r_folders.getptr(p_path);
	if (found) {
		return *found;
	}
	const int slash = p_path.rfind_char('/');
	TreeItem *parent = _get_folder(slash >= 0 ? p_path.substr(0, slash) : String(), p_root, r_folders);
	TreeItem *item = tree->create_item(parent);
	item->set_text(0, slash >= 0 ? p_path.substr(slash + 1) : p_path);
	item->set_selectable(0, false);
	r_folders[p_path] = item;
	return item;
}

void GraphScriptAddDialog::_update_tree() {
	tree->clear();
	TreeItem *root = tree->create_item();

	Vector<String> words;
	for (const String &w : search->get_text().to_lower().split(" ", false)) {
		words.push_back(w);
	}

	Vector<int> order;
	for (int i = 0; i < entries.size(); i++) {
		const GraphScriptNodeEntry &e = entries[i];
		const String haystack = (e.name + " " + e.category + " " + e.description).to_lower();
		bool match = true;
		for (const String &w : words) {
			if (!haystack.contains(w)) {
				match = false;
				break;
			}
		}
		if (match) {
			order.push_back(i);
		}
	}
	order.sort_custom<EntryOrder>(EntryOrder(&entries));

	HashMap<String, TreeItem *> folders;
	TreeItem *first = nullptr;
	for (int index : order) {
		const GraphScriptNodeEntry &e = entries[index];
		TreeItem *parent = _get_folder(e.category, root, folders);
		TreeItem *item = tree->create_item(parent);
		item->set_text(0, e.name);
		item->set_metadata(0, index);
		item->set_tooltip_text(0, e.signature.is_empty() ? e.description : e.signature);
		if (!first) {
			first = item;
		}
	}
	// With a search everything is open, otherwise only the basics and this script.
	for (const KeyValue<String, TreeItem *> &kv : folders) {
		const bool open = !words.is_empty() || kv.key == "Basics" || kv.key == "This Script" || kv.key == "Common" || kv.key == "This Function";
		kv.value->set_collapsed(!open);
	}
	if (first) {
		first->select(0);
	}
	_item_selected();
}

const GraphScriptNodeEntry *GraphScriptAddDialog::_get_selected_entry() const {
	TreeItem *item = tree->get_selected();
	if (!item || item->get_metadata(0).get_type() != Variant::INT) {
		return nullptr;
	}
	const int index = item->get_metadata(0);
	return index >= 0 && index < entries.size() ? &entries[index] : nullptr;
}

void GraphScriptAddDialog::_item_selected() {
	const GraphScriptNodeEntry *entry = _get_selected_entry();
	get_ok_button()->set_disabled(entry == nullptr);
	if (!entry) {
		info->set_text(TTR("Type to search. Your own functions appear here too: functions of this script, of autoloads and static functions of scripts with a class_name."));
		return;
	}
	const String text = get_entry_info(*entry);
	info->set_text(text);
}

void GraphScriptAddDialog::_search_changed(const String &p_text) {
	_update_tree();
}

void GraphScriptAddDialog::_search_submitted(const String &p_text) {
	if (_get_selected_entry()) {
		_confirmed();
		hide();
	}
}

void GraphScriptAddDialog::_confirmed() {
	const GraphScriptNodeEntry *entry = _get_selected_entry();
	if (entry && picked_callback.is_valid()) {
		picked_callback.call(entry->code, entry->custom);
	}
}

void GraphScriptAddDialog::popup_entries(const Vector<GraphScriptNodeEntry> &p_entries, const String &p_title) {
	entries = p_entries;
	set_title(p_title.is_empty() ? TTR("Add to Function") : p_title);
	search->set_text(String());
	_update_tree();
	popup_centered(Size2(560, 460) * EDSCALE);
	search->grab_focus();
}

GraphScriptAddDialog::GraphScriptAddDialog() {
	set_title(TTR("Add to Function"));
	set_ok_button_text(TTR("Add"));
	connect("confirmed", callable_mp(this, &GraphScriptAddDialog::_confirmed));

	VBoxContainer *vbox = memnew(VBoxContainer);
	add_child(vbox);

	search = memnew(LineEdit);
	search->set_placeholder(TTR("Search name, category or description"));
	search->set_clear_button_enabled(true);
	search->connect("text_changed", callable_mp(this, &GraphScriptAddDialog::_search_changed));
	search->connect("text_submitted", callable_mp(this, &GraphScriptAddDialog::_search_submitted));
	vbox->add_child(search);

	tree = memnew(Tree);
	tree->set_hide_root(true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_custom_minimum_size(Size2(0, 240) * EDSCALE);
	tree->connect("item_selected", callable_mp(this, &GraphScriptAddDialog::_item_selected));
	tree->connect("item_activated", callable_mp(this, &GraphScriptAddDialog::_search_submitted).bind(String()));
	vbox->add_child(tree);

	info = memnew(Label);
	info->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
	info->set_custom_minimum_size(Size2(0, 110) * EDSCALE);
	vbox->add_child(info);
}
