/**************************************************************************/
/*  graph_search_popup.h                                                  */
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

// A quick search popup for graph editors: type a few letters, move with the arrow keys, press
// Enter. It knows nothing about VisualShader. The owner fills it with a list of entries and
// listens to entry_chosen. Each entry may say which kinds of ports it has, so the owner can
// narrow the list to what fits the wire that was dragged into empty space.

#include "core/templates/vector.h"
#include "scene/gui/popup.h"

class Label;
class LineEdit;
class Tree;
class TreeItem;

class GraphSearchPopup : public PopupPanel {
	GDCLASS(GraphSearchPopup, PopupPanel);

public:
	static constexpr uint32_t MASK_KNOWN = 0x80000000u;

	struct Entry {
		int id = -1;
		String name;
		String category;
		String description;
		Ref<Texture2D> icon;
		// One bit per kind of port, the numbering is up to the owner. Set MASK_KNOWN as well
		// when the ports are known: an entry that is known to have no matching port is hidden by
		// the type filter. 0 means "not specified", which always passes.
		uint32_t input_mask = 0;
		uint32_t output_mask = 0;
	};

private:
	LineEdit *search = nullptr;
	Tree *results = nullptr;
	Label *description = nullptr;
	Label *empty_label = nullptr;
	Label *header = nullptr;
	Vector<String> expanded_categories;

	Vector<Entry> entries;
	uint32_t required_input_mask = 0;
	uint32_t required_output_mask = 0;
	Vector<int> recent;
	bool chosen = false;

	struct Match {
		int index = 0;
		int score = 0;
	};
	struct Comparator {
		_FORCE_INLINE_ bool operator()(const Match &p_a, const Match &p_b) const {
			return p_a.score == p_b.score ? p_a.index < p_b.index : p_a.score > p_b.score;
		}
	};

	bool _passes_type_filter(const Entry &p_entry) const;
	static int _score(const Entry &p_entry, const Vector<String> &p_tokens);
	void _rebuild();
	void _search_changed(const String &p_text);
	void _search_gui_input(const Ref<InputEvent> &p_event);
	void _item_selected();
	void _item_activated();
	void _choose_selected();
	void _move_selection(bool p_down);
	void _popup_hidden();
	TreeItem *_first_selectable() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	void clear_entries();
	void add_entry(int p_id, const String &p_name, const String &p_category, const String &p_description = String(), const Ref<Texture2D> &p_icon = Ref<Texture2D>(), uint32_t p_input_mask = 0, uint32_t p_output_mask = 0);
	// Only entries with a port in the mask are listed. 0 lifts the filter.
	// A node that gets a wire from an output needs a matching input, and the other way round.
	void set_type_filter(uint32_t p_required_input_mask, uint32_t p_required_output_mask);
	// A line above the search field that says what the choice is for ("Add after this Statement").
	// Empty hides it. Kept until it is set again.
	void set_header(const String &p_text);
	// Categories that start open when the list is shown without a search text (the others start
	// closed). The names are full category paths, "Basics" or "Gameplay/Health".
	void set_expanded_categories(const Vector<String> &p_categories);
	// Opens the popup near p_screen_position, with the search field focused.
	void popup_at(const Point2i &p_screen_position);

	int get_entry_count() const { return entries.size(); }
	// Ids of the entries that are listed for the current text, best match first. For tests.
	Vector<int> get_result_ids() const;
	void set_search_text(const String &p_text);

	GraphSearchPopup();
};
