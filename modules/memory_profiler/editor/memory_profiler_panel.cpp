/**************************************************************************/
/*  memory_profiler_panel.cpp                                             */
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

#include "memory_profiler_panel.h"

#include "core/object/callable_mp.h"
#include "core/os/time.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/tab_container.h"
#include "scene/gui/tree.h"

String MemoryProfilerPanel::_format_bytes(int64_t p_bytes) const {
	if (p_bytes == 0) {
		return "0";
	}
	return String::humanize_size(p_bytes < 0 ? 0 : (uint64_t)p_bytes);
}

String MemoryProfilerPanel::_format_delta(int64_t p_bytes) const {
	if (p_bytes == 0) {
		return String();
	}
	return (p_bytes > 0 ? "+" : "-") + String::humanize_size((uint64_t)(p_bytes > 0 ? p_bytes : -p_bytes));
}

String MemoryProfilerPanel::_change_text(MemorySnapshot::Change p_change) const {
	switch (p_change) {
		case MemorySnapshot::CHANGE_NEW:
			return TTR("New");
		case MemorySnapshot::CHANGE_REMOVED:
			return TTR("Removed");
		case MemorySnapshot::CHANGE_GREW:
			return TTR("Grew");
		case MemorySnapshot::CHANGE_SHRANK:
			return TTR("Shrank");
		default:
			return String();
	}
}

Vector<MemorySnapshot::Difference> MemoryProfilerPanel::_make_entries(const MemorySnapshot &p_snapshot, const MemorySnapshot *p_baseline) const {
	if (p_baseline != nullptr) {
		return MemorySnapshot::compare(*p_baseline, p_snapshot);
	}
	struct Order {
		bool operator()(const MemorySnapshot::Difference &p_a, const MemorySnapshot::Difference &p_b) const {
			return (p_a.cpu_after + p_a.gpu_after) > (p_b.cpu_after + p_b.gpu_after);
		}
	};
	Vector<MemorySnapshot::Difference> entries;
	for (const MemorySnapshot::Row &row : p_snapshot.rows) {
		MemorySnapshot::Difference d;
		d.name = p_snapshot.get_string(row.name);
		d.type = p_snapshot.get_string(row.type);
		d.kind = row.kind;
		d.count_after = row.count;
		d.cpu_after = row.cpu_bytes;
		d.gpu_after = row.gpu_bytes;
		d.count_before = row.count;
		d.cpu_before = row.cpu_bytes;
		d.gpu_before = row.gpu_bytes;
		entries.push_back(d);
	}
	entries.sort_custom<Order>();
	return entries;
}

void MemoryProfilerPanel::_fill_summary(const MemorySnapshot &p_snapshot, const MemorySnapshot *p_baseline) {
	summary->clear();
	struct Metric {
		const char *key;
		const char *label;
		bool bytes;
	};
	static const Metric metrics[] = {
		{ "static_memory", "Memory in use (engine, static)", true },
		{ "static_peak", "Peak memory", true },
		{ "cpu_attributed", "  of that held by resources (estimate)", true },
		{ "texture_mem", "Texture memory (GPU)", true },
		{ "buffer_mem", "Buffer memory (GPU)", true },
		{ "video_mem", "Video memory in total (GPU)", true },
		{ "objects", "Objects", false },
		{ "resources", "Resources", false },
		{ "nodes", "Nodes", false },
		{ "orphan_nodes", "Nodes in no tree", false },
	};
	String text = "[table=3]";
	text += vformat("[cell][b]%s[/b][/cell][cell][b]%s[/b][/cell][cell][b]%s[/b][/cell]", TTR("Measure"), TTR("Now"), p_baseline ? TTR("Change") : String());
	for (const Metric &metric : metrics) {
		const int64_t now = p_snapshot.get_total(metric.key);
		String delta_text;
		if (p_baseline) {
			const int64_t delta = now - p_baseline->get_total(metric.key);
			if (delta != 0) {
				delta_text = metric.bytes ? _format_delta(delta) : vformat("%+d", delta);
			}
		}
		text += vformat("[cell]%s   [/cell][cell]%s   [/cell][cell]%s[/cell]", TTR(metric.label), metric.bytes ? _format_bytes(now) : String::num_int64(now), delta_text);
	}
	text += "[/table]\n\n";
	const int64_t unattributed = p_snapshot.get_total("static_memory") - p_snapshot.get_total("cpu_attributed");
	text += vformat(TTR("Memory that no resource owns (scripts, nodes, caches, engine data): about %s."), _format_bytes(MAX(unattributed, (int64_t)0))) + "\n";
	text += TTR("Sizes of resources are estimates: arrays, strings and image data they hold, plus GPU memory of textures and meshes.");
	summary->append_text(text);
}

void MemoryProfilerPanel::_fill_types(const Vector<MemorySnapshot::Difference> &p_entries, bool p_comparing) {
	type_tree->clear();
	TreeItem *root = type_tree->create_item();

	struct Sum {
		int64_t count = 0;
		int64_t cpu = 0;
		int64_t gpu = 0;
		int64_t delta = 0;
	};
	static const MemorySnapshot::Kind category_of[] = { MemorySnapshot::KIND_RESOURCE, MemorySnapshot::KIND_NODES, MemorySnapshot::KIND_ORPHAN_NODES, MemorySnapshot::KIND_GPU_ONLY };
	const String category_names[] = { TTR("Resources"), TTR("Nodes in a tree"), TTR("Nodes in no tree"), TTR("GPU memory without a resource") };

	for (int c = 0; c < 4; c++) {
		HashMap<String, Sum> sums;
		Sum category_sum;
		for (const MemorySnapshot::Difference &d : p_entries) {
			MemorySnapshot::Kind kind = d.kind == MemorySnapshot::KIND_RESOURCE_GROUP ? MemorySnapshot::KIND_RESOURCE : d.kind;
			if (kind != category_of[c]) {
				continue;
			}
			Sum &sum = sums[d.type];
			sum.count += d.count_after;
			sum.cpu += d.cpu_after;
			sum.gpu += d.gpu_after;
			sum.delta += d.get_delta();
			category_sum.count += d.count_after;
			category_sum.cpu += d.cpu_after;
			category_sum.gpu += d.gpu_after;
			category_sum.delta += d.get_delta();
		}
		if (sums.is_empty()) {
			continue;
		}
		TreeItem *category = type_tree->create_item(root);
		category->set_text(TYPE_COLUMN_NAME, category_names[c]);
		category->set_text(TYPE_COLUMN_COUNT, String::num_int64(category_sum.count));
		category->set_text(TYPE_COLUMN_CPU, _format_bytes(category_sum.cpu));
		category->set_text(TYPE_COLUMN_GPU, _format_bytes(category_sum.gpu));
		category->set_text(TYPE_COLUMN_TOTAL, _format_bytes(category_sum.cpu + category_sum.gpu));
		if (p_comparing) {
			category->set_text(TYPE_COLUMN_DELTA, _format_delta(category_sum.delta));
		}
		for (int col = TYPE_COLUMN_COUNT; col < TYPE_COLUMN_MAX; col++) {
			category->set_text_alignment(col, HORIZONTAL_ALIGNMENT_RIGHT);
		}

		struct Entry {
			String type;
			Sum sum;
		};
		Vector<Entry> list;
		for (const KeyValue<String, Sum> &kv : sums) {
			list.push_back({ kv.key, kv.value });
		}
		struct Order {
			bool operator()(const Entry &p_a, const Entry &p_b) const {
				if (p_a.sum.delta != p_b.sum.delta && (p_a.sum.delta != 0 || p_b.sum.delta != 0)) {
					return p_a.sum.delta > p_b.sum.delta;
				}
				const int64_t ta = p_a.sum.cpu + p_a.sum.gpu;
				const int64_t tb = p_b.sum.cpu + p_b.sum.gpu;
				return ta != tb ? ta > tb : p_a.sum.count > p_b.sum.count;
			}
		};
		list.sort_custom<Order>();
		for (const Entry &entry : list) {
			TreeItem *item = type_tree->create_item(category);
			item->set_text(TYPE_COLUMN_NAME, entry.type);
			item->set_text(TYPE_COLUMN_COUNT, String::num_int64(entry.sum.count));
			item->set_text(TYPE_COLUMN_CPU, _format_bytes(entry.sum.cpu));
			item->set_text(TYPE_COLUMN_GPU, _format_bytes(entry.sum.gpu));
			item->set_text(TYPE_COLUMN_TOTAL, _format_bytes(entry.sum.cpu + entry.sum.gpu));
			if (p_comparing) {
				item->set_text(TYPE_COLUMN_DELTA, _format_delta(entry.sum.delta));
				if (entry.sum.delta > 0) {
					item->set_custom_color(TYPE_COLUMN_DELTA, get_theme_color(SNAME("warning_color"), SNAME("Editor")));
				}
			}
			for (int col = TYPE_COLUMN_COUNT; col < TYPE_COLUMN_MAX; col++) {
				item->set_text_alignment(col, HORIZONTAL_ALIGNMENT_RIGHT);
			}
		}
	}
}

void MemoryProfilerPanel::_fill_resources(const Vector<MemorySnapshot::Difference> &p_entries, bool p_comparing) {
	resource_tree->clear();
	TreeItem *root = resource_tree->create_item();
	const String filter = filter_edit->get_text().strip_edges().to_lower();
	const bool only_changes = changes_only->is_pressed() && p_comparing;
	int shown = 0;
	for (const MemorySnapshot::Difference &d : p_entries) {
		if (d.kind == MemorySnapshot::KIND_NODES || d.kind == MemorySnapshot::KIND_ORPHAN_NODES) {
			continue; // Nodes only have counts; they are in the type list.
		}
		if (only_changes && d.change == MemorySnapshot::CHANGE_SAME) {
			continue;
		}
		if (!filter.is_empty() && !d.name.to_lower().contains(filter) && !d.type.to_lower().contains(filter)) {
			continue;
		}
		if (shown >= MAX_ROWS_SHOWN) {
			break;
		}
		shown++;
		TreeItem *item = resource_tree->create_item(root);
		item->set_text(RESOURCE_COLUMN_NAME, d.name);
		item->set_tooltip_text(RESOURCE_COLUMN_NAME, d.name);
		item->set_text(RESOURCE_COLUMN_TYPE, d.type);
		item->set_text(RESOURCE_COLUMN_COUNT, d.change == MemorySnapshot::CHANGE_REMOVED ? String::num_int64(d.count_before) : String::num_int64(d.count_after));
		const bool removed = d.change == MemorySnapshot::CHANGE_REMOVED;
		item->set_text(RESOURCE_COLUMN_CPU, _format_bytes(removed ? d.cpu_before : d.cpu_after));
		item->set_text(RESOURCE_COLUMN_GPU, _format_bytes(removed ? d.gpu_before : d.gpu_after));
		item->set_text(RESOURCE_COLUMN_TOTAL, _format_bytes(removed ? d.cpu_before + d.gpu_before : d.cpu_after + d.gpu_after));
		if (p_comparing) {
			item->set_text(RESOURCE_COLUMN_DELTA, _format_delta(d.get_delta()));
			item->set_text(RESOURCE_COLUMN_CHANGE, _change_text(d.change));
			if (d.change == MemorySnapshot::CHANGE_NEW || d.change == MemorySnapshot::CHANGE_GREW) {
				item->set_custom_color(RESOURCE_COLUMN_DELTA, get_theme_color(SNAME("warning_color"), SNAME("Editor")));
				item->set_custom_color(RESOURCE_COLUMN_CHANGE, get_theme_color(SNAME("warning_color"), SNAME("Editor")));
			}
		}
		for (int col = RESOURCE_COLUMN_COUNT; col <= RESOURCE_COLUMN_DELTA; col++) {
			item->set_text_alignment(col, HORIZONTAL_ALIGNMENT_RIGHT);
		}
	}
}

void MemoryProfilerPanel::_refresh() {
	const int index = show_option->get_selected();
	if (index < 0 || index >= snapshots.size()) {
		summary->clear();
		type_tree->clear();
		resource_tree->clear();
		return;
	}
	const int baseline_item = compare_option->get_selected();
	const int baseline_index = baseline_item > 0 ? baseline_item - 1 : -1;
	const MemorySnapshot *baseline = (baseline_index >= 0 && baseline_index < snapshots.size() && baseline_index != index) ? &snapshots[baseline_index] : nullptr;
	const MemorySnapshot &snapshot = snapshots[index];

	_fill_summary(snapshot, baseline);
	const Vector<MemorySnapshot::Difference> entries = _make_entries(snapshot, baseline);
	_fill_types(entries, baseline != nullptr);
	_fill_resources(entries, baseline != nullptr);
	changes_only->set_disabled(baseline == nullptr);
	status_label->set_text(baseline ? vformat(TTR("%s compared with %s. Highest growth first."), snapshot_names[index], snapshot_names[baseline_index]) : snapshot_names[index]);
}

void MemoryProfilerPanel::_selection_changed(int p_index) {
	_refresh();
}

void MemoryProfilerPanel::_filter_changed() {
	_refresh();
}

void MemoryProfilerPanel::_update_buttons() {
	take_button->set_disabled(!enabled || waiting);
	clear_button->set_disabled(snapshots.is_empty());
}

void MemoryProfilerPanel::_take_pressed() {
	if (session.is_null() || !session->is_active()) {
		return;
	}
	waiting = true;
	status_label->set_text(TTR("Taking snapshot..."));
	session->send_message("memory_profiler:snapshot");
	_update_buttons();
}

void MemoryProfilerPanel::_clear_pressed() {
	snapshots.clear();
	snapshot_names.clear();
	show_option->clear();
	compare_option->clear();
	compare_option->add_item(TTR("(none)"));
	next_snapshot_number = 1;
	_refresh();
	status_label->set_text(String());
	_update_buttons();
}

void MemoryProfilerPanel::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (!p_enabled) {
		waiting = false;
	}
	_update_buttons();
}

bool MemoryProfilerPanel::handle_debug_message(const String &p_message, const Array &p_data) {
	if (p_message != "memory_profiler:snapshot") {
		return false;
	}
	waiting = false;
	ERR_FAIL_COND_V(p_data.is_empty(), true);
	MemorySnapshot snapshot;
	if (!MemorySnapshot::from_packed_bytes(p_data[0], snapshot)) {
		status_label->set_text(TTR("The snapshot could not be read."));
		_update_buttons();
		return true;
	}
	const String name = vformat(TTR("Snapshot %d (%s)"), next_snapshot_number++, Time::get_singleton()->get_time_string_from_system());
	const int previous = snapshots.size() - 1;
	snapshots.push_back(snapshot);
	snapshot_names.push_back(name);
	show_option->add_item(name);
	compare_option->add_item(name);
	show_option->select(snapshots.size() - 1);
	// Compare with the one before by default, so growth shows up right away.
	compare_option->select(previous >= 0 ? previous + 1 : 0);
	_refresh();
	_update_buttons();
	return true;
}

MemoryProfilerPanel::MemoryProfilerPanel() {
	set_name(TTRC("Memory"));

	HBoxContainer *toolbar = memnew(HBoxContainer);
	add_child(toolbar);

	take_button = memnew(Button);
	take_button->set_text(TTRC("Take Snapshot"));
	take_button->set_tooltip_text(TTRC("Measure the memory of resources and nodes of the running game."));
	take_button->connect(SceneStringName(pressed), callable_mp(this, &MemoryProfilerPanel::_take_pressed));
	toolbar->add_child(take_button);

	Label *show_label = memnew(Label);
	show_label->set_text(TTRC("Show:"));
	toolbar->add_child(show_label);
	show_option = memnew(OptionButton);
	show_option->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	show_option->set_custom_minimum_size(Size2(180 * EDSCALE, 0));
	show_option->connect(SceneStringName(item_selected), callable_mp(this, &MemoryProfilerPanel::_selection_changed));
	toolbar->add_child(show_option);

	Label *compare_label = memnew(Label);
	compare_label->set_text(TTRC("Compare with:"));
	toolbar->add_child(compare_label);
	compare_option = memnew(OptionButton);
	compare_option->set_auto_translate_mode(AUTO_TRANSLATE_MODE_DISABLED);
	compare_option->set_custom_minimum_size(Size2(180 * EDSCALE, 0));
	compare_option->add_item(TTR("(none)"));
	compare_option->connect(SceneStringName(item_selected), callable_mp(this, &MemoryProfilerPanel::_selection_changed));
	toolbar->add_child(compare_option);

	clear_button = memnew(Button);
	clear_button->set_text(TTRC("Clear"));
	clear_button->connect(SceneStringName(pressed), callable_mp(this, &MemoryProfilerPanel::_clear_pressed));
	toolbar->add_child(clear_button);

	status_label = memnew(Label);
	status_label->set_h_size_flags(SIZE_EXPAND_FILL);
	status_label->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	status_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	toolbar->add_child(status_label);

	tabs = memnew(TabContainer);
	tabs->set_theme_type_variation("TabContainerInner");
	tabs->set_v_size_flags(SIZE_EXPAND_FILL);
	add_child(tabs);

	summary = memnew(RichTextLabel);
	summary->set_use_bbcode(true);
	summary->set_selection_enabled(true);
	summary->set_name(TTRC("Summary"));
	tabs->add_child(summary);

	type_tree = memnew(Tree);
	type_tree->set_name(TTRC("By Type"));
	type_tree->set_columns(TYPE_COLUMN_MAX);
	type_tree->set_column_titles_visible(true);
	type_tree->set_column_title(TYPE_COLUMN_NAME, TTRC("Type"));
	type_tree->set_column_title(TYPE_COLUMN_COUNT, TTRC("Count"));
	type_tree->set_column_title(TYPE_COLUMN_CPU, TTRC("Main memory"));
	type_tree->set_column_title(TYPE_COLUMN_GPU, TTRC("GPU memory"));
	type_tree->set_column_title(TYPE_COLUMN_TOTAL, TTRC("Total"));
	type_tree->set_column_title(TYPE_COLUMN_DELTA, TTRC("Change"));
	type_tree->set_column_expand(TYPE_COLUMN_NAME, true);
	for (int c = TYPE_COLUMN_COUNT; c < TYPE_COLUMN_MAX; c++) {
		type_tree->set_column_expand(c, false);
		type_tree->set_column_custom_minimum_width(c, 100 * EDSCALE);
	}
	type_tree->set_hide_root(true);
	type_tree->set_select_mode(Tree::SELECT_ROW);
	tabs->add_child(type_tree);

	VBoxContainer *resources_box = memnew(VBoxContainer);
	resources_box->set_name(TTRC("Resources"));
	tabs->add_child(resources_box);

	HBoxContainer *filter_row = memnew(HBoxContainer);
	resources_box->add_child(filter_row);
	filter_edit = memnew(LineEdit);
	filter_edit->set_placeholder(TTRC("Filter by path or type"));
	filter_edit->set_clear_button_enabled(true);
	filter_edit->set_h_size_flags(SIZE_EXPAND_FILL);
	filter_edit->connect(SceneStringName(text_changed), callable_mp(this, &MemoryProfilerPanel::_filter_changed).unbind(1));
	filter_row->add_child(filter_edit);
	changes_only = memnew(CheckBox);
	changes_only->set_text(TTRC("Only changes"));
	changes_only->set_pressed(true);
	changes_only->connect(SceneStringName(pressed), callable_mp(this, &MemoryProfilerPanel::_filter_changed));
	filter_row->add_child(changes_only);

	resource_tree = memnew(Tree);
	resource_tree->set_columns(RESOURCE_COLUMN_MAX);
	resource_tree->set_column_titles_visible(true);
	resource_tree->set_column_title(RESOURCE_COLUMN_NAME, TTRC("Resource"));
	resource_tree->set_column_title(RESOURCE_COLUMN_TYPE, TTRC("Type"));
	resource_tree->set_column_title(RESOURCE_COLUMN_COUNT, TTRC("Count"));
	resource_tree->set_column_title(RESOURCE_COLUMN_CPU, TTRC("Main memory"));
	resource_tree->set_column_title(RESOURCE_COLUMN_GPU, TTRC("GPU memory"));
	resource_tree->set_column_title(RESOURCE_COLUMN_TOTAL, TTRC("Total"));
	resource_tree->set_column_title(RESOURCE_COLUMN_DELTA, TTRC("Change"));
	resource_tree->set_column_title(RESOURCE_COLUMN_CHANGE, TTRC("Status"));
	resource_tree->set_column_expand(RESOURCE_COLUMN_NAME, true);
	resource_tree->set_column_custom_minimum_width(RESOURCE_COLUMN_NAME, 260 * EDSCALE);
	resource_tree->set_column_clip_content(RESOURCE_COLUMN_NAME, true);
	for (int c = RESOURCE_COLUMN_TYPE; c < RESOURCE_COLUMN_MAX; c++) {
		resource_tree->set_column_expand(c, false);
		resource_tree->set_column_custom_minimum_width(c, (c == RESOURCE_COLUMN_TYPE ? 200 : 85) * EDSCALE);
	}
	resource_tree->set_hide_root(true);
	resource_tree->set_select_mode(Tree::SELECT_ROW);
	resource_tree->set_v_size_flags(SIZE_EXPAND_FILL);
	resources_box->add_child(resource_tree);

	set_enabled(false);
	_update_buttons();
}
