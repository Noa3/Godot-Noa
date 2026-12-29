/**************************************************************************/
/*  godot_noa_build_inspector_dialog.cpp                                  */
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

#include "godot_noa_build_inspector_dialog.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"
#include "core/string/translation_server.h"
#include "editor/editor_interface.h"
#include "editor/editor_node.h"
#include "editor/export/editor_export.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/gui/editor_toaster.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tree.h"
#include "scene/main/scene_tree.h"
#include "servers/display/display_server.h"

namespace {

Vector<uint8_t> _key_from_environment() {
	Vector<uint8_t> key;
	const String hex = OS::get_singleton()->get_environment("GODOT_SCRIPT_ENCRYPTION_KEY");
	if (hex.length() == 64 && hex.is_valid_hex_number(false)) {
		key.resize(32);
		for (int i = 0; i < 32; i++) {
			key.write[i] = hex.substr(i * 2, 2).hex_to_int();
		}
	}
	return key;
}

String _share_text(int64_t p_part, int64_t p_whole) {
	if (p_whole <= 0) {
		return String();
	}
	return vformat("%.1f%%", 100.0 * double(p_part) / double(p_whole));
}

} //namespace

// ---------------------------------------------------------------------------------------------------------------------
// Window

void GodotNoaBuildInspectorDialog::_bind_methods() {
}

int GodotNoaBuildInspectorDialog::_selected_entry() const {
	TreeItem *item = tree->get_selected();
	if (!item) {
		return -1;
	}
	return item->get_metadata(0);
}

bool GodotNoaBuildInspectorDialog::_matches(const GodotNoaBuildInspector::Entry &p_entry, const String &p_filter) const {
	if (p_filter.is_empty()) {
		return true;
	}
	return p_entry.path.to_lower().contains(p_filter) || p_entry.source.to_lower().contains(p_filter) || GodotNoaBuildInspector::category_name(p_entry.category).to_lower().contains(p_filter);
}

void GodotNoaBuildInspectorDialog::_sort(Vector<int> &r_indexes) const {
	struct Compare {
		const GodotNoaBuildInspector::Build *build;
		int column;
		bool ascending;
		bool operator()(int p_a, int p_b) const {
			const GodotNoaBuildInspector::Entry &a = build->entries[p_a];
			const GodotNoaBuildInspector::Entry &b = build->entries[p_b];
			int result = 0;
			switch (column) {
				case COLUMN_NAME:
					result = a.path == b.path ? 0 : (a.path < b.path ? -1 : 1);
					break;
				case COLUMN_UNPACKED:
					result = a.unpacked == b.unpacked ? 0 : (a.unpacked < b.unpacked ? -1 : 1);
					break;
				case COLUMN_TYPE: {
					const String ta = GodotNoaBuildInspector::category_name(a.category);
					const String tb = GodotNoaBuildInspector::category_name(b.category);
					result = ta == tb ? 0 : (ta < tb ? -1 : 1);
				} break;
				case COLUMN_SOURCE:
					result = a.source == b.source ? 0 : (a.source < b.source ? -1 : 1);
					break;
				default:
					result = a.stored == b.stored ? 0 : (a.stored < b.stored ? -1 : 1);
					break;
			}
			if (result == 0) {
				return a.path < b.path;
			}
			return ascending ? result < 0 : result > 0;
		}
	};
	Compare cmp;
	cmp.build = &build;
	cmp.column = sort_column;
	cmp.ascending = sort_ascending;
	r_indexes.sort_custom<Compare>(cmp);
}

void GodotNoaBuildInspectorDialog::_add_file_item(TreeItem *p_parent, int p_index) {
	const GodotNoaBuildInspector::Entry &e = build.entries[p_index];
	TreeItem *item = tree->create_item(p_parent);
	item->set_metadata(0, p_index);
	item->set_text(0, e.path);
	item->set_tooltip_text(0, e.path);
	if (!e.hints.is_empty()) {
		item->set_icon(0, get_editor_theme_icon(SNAME("NodeInfo")));
	}
	item->set_text(COLUMN_SIZE, String::humanize_size(e.stored));
	item->set_text_alignment(COLUMN_SIZE, HORIZONTAL_ALIGNMENT_RIGHT);
	item->set_text(COLUMN_SHARE, _share_text(e.stored, build.file_size));
	item->set_text_alignment(COLUMN_SHARE, HORIZONTAL_ALIGNMENT_RIGHT);
	item->set_text(COLUMN_UNPACKED, String::humanize_size(e.unpacked));
	item->set_text_alignment(COLUMN_UNPACKED, HORIZONTAL_ALIGNMENT_RIGHT);
	item->set_text(COLUMN_TYPE, GodotNoaBuildInspector::category_name(e.category));
	item->set_text(COLUMN_SOURCE, e.source);
	item->set_tooltip_text(COLUMN_SOURCE, e.source);
}

void GodotNoaBuildInspectorDialog::_fill_tree() {
	tree->clear();
	TreeItem *root = tree->create_item();
	if (!has_build) {
		return;
	}
	const String filter = filter_edit->get_text().strip_edges().to_lower();
	Vector<int> shown;
	int64_t shown_bytes = 0;
	for (int i = 0; i < build.entries.size(); i++) {
		if (_matches(build.entries[i], filter)) {
			shown.push_back(i);
			shown_bytes += build.entries[i].stored;
		}
	}

	const int grouping = grouping_button->get_selected_id();
	if (grouping == GROUP_FILES) {
		_sort(shown);
		for (int idx : shown) {
			_add_file_item(root, idx);
		}
	} else {
		// Groups, each with the sum of its files; the groups use the same sort column where it makes sense.
		HashMap<String, Vector<int>> groups;
		for (int idx : shown) {
			const GodotNoaBuildInspector::Entry &e = build.entries[idx];
			String key;
			if (grouping == GROUP_TYPE) {
				key = GodotNoaBuildInspector::category_name(e.category);
			} else if (e.engine) {
				key = TTR("(program and platform files)");
			} else {
				const Vector<String> parts = e.path.trim_prefix("res://").split("/");
				key = "res://";
				for (int i = 0; i < parts.size() - 1 && i < 2; i++) {
					key += parts[i] + "/";
				}
			}
			groups[key].push_back(idx);
		}
		struct Row {
			String name;
			int64_t stored = 0;
			int64_t unpacked = 0;
			Vector<int> files;
		};
		Vector<Row> rows;
		for (KeyValue<String, Vector<int>> &kv : groups) {
			Row r;
			r.name = kv.key;
			for (int idx : kv.value) {
				r.stored += build.entries[idx].stored;
				r.unpacked += build.entries[idx].unpacked;
			}
			_sort(kv.value);
			r.files = kv.value;
			rows.push_back(r);
		}
		const int column = sort_column;
		const bool ascending = sort_ascending;
		struct RowCompare {
			int column;
			bool ascending;
			bool operator()(const Row &p_a, const Row &p_b) const {
				int result = 0;
				if (column == COLUMN_NAME || column == COLUMN_TYPE || column == COLUMN_SOURCE) {
					result = p_a.name == p_b.name ? 0 : (p_a.name < p_b.name ? -1 : 1);
				} else if (column == COLUMN_UNPACKED) {
					result = p_a.unpacked == p_b.unpacked ? 0 : (p_a.unpacked < p_b.unpacked ? -1 : 1);
				} else {
					result = p_a.stored == p_b.stored ? 0 : (p_a.stored < p_b.stored ? -1 : 1);
				}
				if (result == 0) {
					return p_a.name < p_b.name;
				}
				return ascending ? result < 0 : result > 0;
			}
		};
		RowCompare cmp;
		cmp.column = column;
		cmp.ascending = ascending;
		rows.sort_custom<RowCompare>(cmp);
		String biggest_group;
		int64_t biggest_bytes = -1;
		for (const Row &r : rows) {
			if (r.stored > biggest_bytes) {
				biggest_bytes = r.stored;
				biggest_group = r.name;
			}
		}
		for (const Row &r : rows) {
			TreeItem *group_item = tree->create_item(root);
			group_item->set_metadata(0, -1);
			group_item->set_text(0, vformat("%s (%d)", r.name, r.files.size()));
			group_item->set_custom_bg_color(0, get_theme_color(SNAME("dark_color_2"), SNAME("Editor")));
			group_item->set_text(COLUMN_SIZE, String::humanize_size(r.stored));
			group_item->set_text_alignment(COLUMN_SIZE, HORIZONTAL_ALIGNMENT_RIGHT);
			group_item->set_text(COLUMN_SHARE, _share_text(r.stored, build.file_size));
			group_item->set_text_alignment(COLUMN_SHARE, HORIZONTAL_ALIGNMENT_RIGHT);
			group_item->set_text(COLUMN_UNPACKED, String::humanize_size(r.unpacked));
			group_item->set_text_alignment(COLUMN_UNPACKED, HORIZONTAL_ALIGNMENT_RIGHT);
			for (int idx : r.files) {
				_add_file_item(group_item, idx);
			}
			group_item->set_collapsed(filter.is_empty() && rows.size() > 1 && r.name != biggest_group);
		}
	}

	int64_t potential = 0;
	for (const GodotNoaBuildInspector::HintSummary &h : GodotNoaBuildInspector::summarize_hints(build)) {
		potential = MAX(potential, h.saves);
	}
	String text = vformat(TTR("%d of %d files, %s"), shown.size(), build.entries.size(), String::humanize_size(shown_bytes));
	summary->set_text(text);
	_show_overview();
	_update_buttons();
}

void GodotNoaBuildInspectorDialog::_update_buttons() {
	const int idx = _selected_entry();
	bool can_show = false;
	if (idx >= 0 && idx < build.entries.size()) {
		const GodotNoaBuildInspector::Entry &e = build.entries[idx];
		can_show = !e.engine && (!e.source.is_empty() || (e.path.begins_with("res://") && !e.path.begins_with("res://.godot/")));
	}
	show_button->set_disabled(!can_show);
	copy_button->set_disabled(!has_build);
	json_button->set_disabled(!has_build);
	reload_button->set_disabled(build_path.is_empty());
}

void GodotNoaBuildInspectorDialog::_show_overview() {
	details->clear();
	if (!has_build) {
		return;
	}
	String head = vformat(TTR("%s: %s. Game data %s, program and platform files %s."), GodotNoaBuildInspector::kind_name(build.kind), build.size_summary(), String::humanize_size(build.game_stored()), String::humanize_size(build.engine_size));
	if (!build.warnings.is_empty()) {
		head += " " + build.warnings[0];
	}
	details->add_text(head);
	for (int i = 1; i < build.warnings.size(); i++) {
		details->add_newline();
		details->add_text(build.warnings[i]);
	}
	const Vector<GodotNoaBuildInspector::HintSummary> hints = GodotNoaBuildInspector::summarize_hints(build);
	if (!hints.is_empty()) {
		details->add_newline();
		details->add_newline();
		details->push_bold();
		details->add_text(TTR("What could help (advice only, nothing is changed):"));
		details->pop();
		for (const GodotNoaBuildInspector::HintSummary &h : hints) {
			details->add_newline();
			details->add_text("- " + h.text + " " + vformat(TTR("Applies to %d files"), h.files));
			if (h.saves > 0) {
				details->add_text(", " + vformat(TTR("up to %s less"), String::humanize_size(h.saves)));
			}
			details->add_text(". " + h.option);
		}
	}
}

void GodotNoaBuildInspectorDialog::show_empty_state() {
	details->clear();
	details->add_text(TTR("No build is open. Click \"Open Build...\" and pick an exported .pck, .zip, .apk or program, or export a preset and press \"Inspect Size...\" in the export dialog. The list shows the biggest files first, where each one comes from, and what could make the build smaller."));
}

void GodotNoaBuildInspectorDialog::_refresh() {
	_fill_tree();
}

void GodotNoaBuildInspectorDialog::_on_column_title(int p_column, int p_mouse_button) {
	if (p_mouse_button != int(MouseButton::LEFT)) {
		return;
	}
	if (p_column == sort_column) {
		sort_ascending = !sort_ascending;
	} else {
		sort_column = p_column;
		// Names and types read best from A to Z, sizes from the biggest.
		sort_ascending = p_column == COLUMN_NAME || p_column == COLUMN_TYPE || p_column == COLUMN_SOURCE;
	}
	// A column that shows the share sorts like the size.
	_fill_tree();
}

void GodotNoaBuildInspectorDialog::_on_selected() {
	_update_buttons();
	details->clear();
	const int idx = _selected_entry();
	if (!has_build) {
		return;
	}
	if (idx < 0 || idx >= build.entries.size()) {
		_show_overview();
		return;
	}
	const GodotNoaBuildInspector::Entry &e = build.entries[idx];
	details->push_bold();
	details->add_text(e.path);
	details->pop();
	details->add_newline();
	if (!e.container.is_empty()) {
		details->add_text(vformat(TTR("In the pack %s"), e.container));
		details->add_newline();
	}
	if (e.engine) {
		details->add_text(vformat(TTR("%s of the program and platform files. These are the engine and its libraries, not the game's data. Slim export templates (Export preset > Godot Noa) leave out engine parts the project does not use."), String::humanize_size(e.stored)));
		return;
	}
	String sizes = vformat(TTR("Size in the build: %s (%s of the build)."), String::humanize_size(e.stored), _share_text(e.stored, build.file_size));
	if (e.compressed && e.stored < e.unpacked) {
		sizes += " " + vformat(TTR("Compressed from %s (%s)."), String::humanize_size(e.unpacked), _share_text(e.stored, e.unpacked));
	} else if (e.unpacked != e.stored) {
		sizes += " " + vformat(TTR("Unpacked: %s."), String::humanize_size(e.unpacked));
	}
	if (e.encrypted) {
		sizes += " " + TTR("Encrypted.");
	}
	details->add_text(sizes);
	details->add_newline();
	if (!e.info.is_empty()) {
		details->add_text(e.info);
		details->add_newline();
	}
	if (!e.import_type.is_empty()) {
		details->add_text(vformat(TTR("Imported as %s."), e.import_type));
		details->add_newline();
	}
	if (!e.source.is_empty()) {
		details->add_text(TTR("Source file: "));
		details->push_meta(e.source);
		details->add_text(e.source);
		details->pop();
		if (e.source_size >= 0) {
			details->add_text(" (" + String::humanize_size(e.source_size) + ")");
		}
		details->add_newline();
		if (e.used_by_count > 0) {
			details->add_text(vformat(TTR("Used by %d files:"), e.used_by_count));
			details->add_newline();
			for (int i = 0; i < e.used_by.size() && i < 12; i++) {
				details->add_text("  ");
				details->push_meta(e.used_by[i]);
				details->add_text(e.used_by[i]);
				details->pop();
				details->add_newline();
			}
			if (e.used_by_count > 12) {
				details->add_text(vformat(TTR("  and %d more"), e.used_by_count - 12));
				details->add_newline();
			}
		} else if (build.project_info) {
			details->add_text(TTR("No scene or resource of the project refers to this file."));
			details->add_newline();
		}
	}
	if (e.duplicate_group >= 0) {
		const GodotNoaBuildInspector::DuplicateGroup &g = build.duplicates[e.duplicate_group];
		details->add_text(vformat(TTR("Same content as %d other files:"), g.paths.size() - 1));
		details->add_newline();
		for (int i = 0; i < g.paths.size() && i < 8; i++) {
			if (g.paths[i] != e.path) {
				details->add_text("  " + g.paths[i]);
				details->add_newline();
			}
		}
	}
	if (!e.hints.is_empty()) {
		details->add_newline();
		details->push_bold();
		details->add_text(TTR("What could help (advice only, nothing is changed):"));
		details->pop();
		details->add_newline();
		for (const GodotNoaBuildInspector::Hint &h : e.hints) {
			details->add_text("- " + h.text);
			details->add_newline();
			details->push_color(Color(0.7, 0.7, 0.7));
			details->add_text("  " + vformat(TTR("Where: %s"), h.option));
			if (h.saves > 0) {
				details->add_text(" " + vformat(TTR("(up to %s less)"), String::humanize_size(h.saves)));
			}
			details->pop();
			details->add_newline();
		}
	}
}

void GodotNoaBuildInspectorDialog::_details_link(const Variant &p_meta) {
	const String path = p_meta;
	if (path.begins_with("res://")) {
		EditorInterface::get_singleton()->select_file(path);
	}
}

void GodotNoaBuildInspectorDialog::_show_in_filesystem() {
	const int idx = _selected_entry();
	if (idx < 0 || idx >= build.entries.size()) {
		return;
	}
	const GodotNoaBuildInspector::Entry &e = build.entries[idx];
	const String path = e.source.is_empty() ? e.path : e.source;
	if (path.begins_with("res://")) {
		EditorInterface::get_singleton()->select_file(path);
	}
}

void GodotNoaBuildInspectorDialog::_copy_report() {
	DisplayServer::get_singleton()->clipboard_set(GodotNoaBuildInspector::to_text(build, 40));
	EditorToaster::get_singleton()->popup_str(TTR("The report was copied."), EditorToaster::SEVERITY_INFO);
}

void GodotNoaBuildInspectorDialog::_save_json(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	if (f.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Can't write %s."), p_path));
		return;
	}
	f->store_string(GodotNoaBuildInspector::to_json(build, 200));
}

void GodotNoaBuildInspectorDialog::_reload() {
	if (!build_path.is_empty()) {
		open_build(build_path, preset_options);
	}
}

void GodotNoaBuildInspectorDialog::_open_file_selected(const String &p_path) {
	preset_options = Dictionary();
	if (open_build(p_path) == OK) {
		EditorSettings::get_singleton()->set_project_metadata("godot_noa_build_inspector", "last_build", p_path);
	}
	popup_dialog();
}

Error GodotNoaBuildInspectorDialog::open_build(const String &p_export_path, const Dictionary &p_preset_options) {
	build_path = p_export_path;
	preset_options = p_preset_options;
	has_build = false;
	GodotNoaBuildInspector::Build result;
	Error err = OK;
	{
		EditorProgress progress("build_inspector", TTR("Reading the build"), 3);
		progress.step(TTR("Reading the build"), 1);
		err = GodotNoaBuildInspectorPlugin::run_report(p_export_path, p_preset_options, _key_from_environment(), result);
	}
	build = result;
	has_build = err == OK;
	path_edit->set_text(p_export_path);
	if (!has_build) {
		tree->clear();
		tree->create_item();
		summary->set_text(String());
		details->clear();
		for (const String &w : build.warnings) {
			details->add_text(w);
			details->add_newline();
		}
		if (build.warnings.is_empty()) {
			details->add_text(vformat(TTR("Can't read %s."), p_export_path));
		}
		_update_buttons();
		return err;
	}
	_fill_tree();
	return OK;
}

void GodotNoaBuildInspectorDialog::popup_dialog() {
	popup_centered_clamped(Size2(1100, 760) * EDSCALE);
}

GodotNoaBuildInspectorDialog::GodotNoaBuildInspectorDialog() {
	set_title(TTR("Build Size Inspector"));
	set_ok_button_text(TTR("Close"));
	set_exclusive(false);

	VBoxContainer *vb = memnew(VBoxContainer);
	add_child(vb);

	HBoxContainer *top = memnew(HBoxContainer);
	vb->add_child(top);
	path_edit = memnew(LineEdit);
	path_edit->set_editable(false);
	path_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	path_edit->set_placeholder(TTR("No build opened"));
	top->add_child(path_edit);
	Button *open = memnew(Button);
	open->set_text(TTR("Open Build..."));
	open->set_tooltip_text(TTR("Read an exported build: a .pck or .zip, an .apk, a program with the pack inside, or the .html of a web export."));
	top->add_child(open);
	reload_button = memnew(Button);
	reload_button->set_text(TTR("Reload"));
	reload_button->set_tooltip_text(TTR("Read the build again, for example after a new export."));
	reload_button->connect(SceneStringName(pressed), callable_mp(this, &GodotNoaBuildInspectorDialog::_reload));
	top->add_child(reload_button);

	HBoxContainer *bar = memnew(HBoxContainer);
	vb->add_child(bar);
	Label *group_label = memnew(Label);
	group_label->set_text(TTR("Group by:"));
	bar->add_child(group_label);
	grouping_button = memnew(OptionButton);
	grouping_button->add_item(TTR("Files"), GROUP_FILES);
	grouping_button->add_item(TTR("Type"), GROUP_TYPE);
	grouping_button->add_item(TTR("Folder"), GROUP_FOLDER);
	grouping_button->connect("item_selected", callable_mp(this, &GodotNoaBuildInspectorDialog::_fill_tree).unbind(1));
	bar->add_child(grouping_button);
	filter_edit = memnew(LineEdit);
	filter_edit->set_placeholder(TTR("Filter by name or type"));
	filter_edit->set_clear_button_enabled(true);
	filter_edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	filter_edit->connect(SceneStringName(text_changed), callable_mp(this, &GodotNoaBuildInspectorDialog::_fill_tree).unbind(1));
	bar->add_child(filter_edit);
	summary = memnew(Label);
	bar->add_child(summary);

	VSplitContainer *split = memnew(VSplitContainer);
	split->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	vb->add_child(split);

	tree = memnew(Tree);
	tree->set_columns(COLUMN_MAX);
	tree->set_hide_root(true);
	tree->set_column_titles_visible(true);
	tree->set_column_title(COLUMN_NAME, TTR("File"));
	tree->set_column_title(COLUMN_SIZE, TTR("In the build"));
	tree->set_column_title(COLUMN_SHARE, TTR("Share"));
	tree->set_column_title(COLUMN_UNPACKED, TTR("Unpacked"));
	tree->set_column_title(COLUMN_TYPE, TTR("Type"));
	tree->set_column_title(COLUMN_SOURCE, TTR("Source file"));
	tree->set_column_title_tooltip_text(COLUMN_SIZE, TTR("Click a title to sort. What the file takes in the build (compressed, if it is compressed)."));
	tree->set_column_expand(COLUMN_SIZE, false);
	tree->set_column_expand(COLUMN_SHARE, false);
	tree->set_column_expand(COLUMN_UNPACKED, false);
	tree->set_column_expand(COLUMN_TYPE, false);
	tree->set_column_custom_minimum_width(COLUMN_SIZE, 100 * EDSCALE);
	tree->set_column_custom_minimum_width(COLUMN_SHARE, 70 * EDSCALE);
	tree->set_column_custom_minimum_width(COLUMN_UNPACKED, 100 * EDSCALE);
	tree->set_column_custom_minimum_width(COLUMN_TYPE, 150 * EDSCALE);
	tree->set_column_expand_ratio(COLUMN_NAME, 3);
	tree->set_column_expand_ratio(COLUMN_SOURCE, 2);
	tree->set_column_clip_content(COLUMN_NAME, true);
	tree->set_column_clip_content(COLUMN_SOURCE, true);
	tree->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	tree->set_custom_minimum_size(Size2(0, 240) * EDSCALE);
	tree->connect("item_selected", callable_mp(this, &GodotNoaBuildInspectorDialog::_on_selected));
	tree->connect("item_activated", callable_mp(this, &GodotNoaBuildInspectorDialog::_show_in_filesystem));
	tree->connect("column_title_clicked", callable_mp(this, &GodotNoaBuildInspectorDialog::_on_column_title));
	split->add_child(tree);

	details = memnew(RichTextLabel);
	details->set_custom_minimum_size(Size2(0, 230) * EDSCALE);
	details->set_selection_enabled(true);
	details->set_meta_underline(true);
	details->connect("meta_clicked", callable_mp(this, &GodotNoaBuildInspectorDialog::_details_link));
	split->add_child(details);

	HBoxContainer *buttons = memnew(HBoxContainer);
	vb->add_child(buttons);
	show_button = memnew(Button);
	show_button->set_text(TTR("Show in FileSystem"));
	show_button->set_tooltip_text(TTR("Select the source file of this entry in the FileSystem dock."));
	show_button->connect(SceneStringName(pressed), callable_mp(this, &GodotNoaBuildInspectorDialog::_show_in_filesystem));
	buttons->add_child(show_button);
	copy_button = memnew(Button);
	copy_button->set_text(TTR("Copy Report"));
	copy_button->connect(SceneStringName(pressed), callable_mp(this, &GodotNoaBuildInspectorDialog::_copy_report));
	buttons->add_child(copy_button);
	json_button = memnew(Button);
	json_button->set_text(TTR("Save as JSON..."));
	json_button->set_tooltip_text(TTR("The same data for scripts and AI agents. The command line option --inspect-build and the MCP tool inspect_build give it too."));
	buttons->add_child(json_button);

	open_dialog = memnew(EditorFileDialog);
	open_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	open_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	open_dialog->add_filter("*.pck,*.zip,*.apk,*.exe,*.x86_64,*.html", TTR("Builds"));
	open_dialog->add_filter("*", TTR("All Files"));
	open_dialog->connect("file_selected", callable_mp(this, &GodotNoaBuildInspectorDialog::_open_file_selected));
	add_child(open_dialog);
	open->connect(SceneStringName(pressed), callable_mp((FileDialog *)open_dialog, &FileDialog::popup_file_dialog));

	json_dialog = memnew(EditorFileDialog);
	json_dialog->set_access(EditorFileDialog::ACCESS_FILESYSTEM);
	json_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	json_dialog->add_filter("*.json", TTR("JSON"));
	json_dialog->connect("file_selected", callable_mp(this, &GodotNoaBuildInspectorDialog::_save_json));
	add_child(json_dialog);
	json_button->connect(SceneStringName(pressed), callable_mp((FileDialog *)json_dialog, &FileDialog::popup_file_dialog));
}

// ---------------------------------------------------------------------------------------------------------------------
// Plugin, command line

namespace {

List<String> _cli_all_args() {
	List<String> args = OS::get_singleton()->get_cmdline_args();
	for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
		args.push_back(arg);
	}
	return args;
}

// "--name=value" or "--name value".
String _cli_value(const String &p_name, bool &r_present) {
	r_present = false;
	const List<String> args = _cli_all_args();
	for (List<String>::ConstIterator it = args.begin(); it != args.end(); ++it) {
		if (it->begins_with(p_name + "=")) {
			r_present = true;
			return it->substr(p_name.length() + 1);
		}
		if (*it == p_name) {
			r_present = true;
			List<String>::ConstIterator next = it;
			++next;
			if (next != args.end() && !next->begins_with("-")) {
				return *next;
			}
			ERR_PRINT(vformat("Build Size Inspector: %s needs a value, for example %s=<value>.", p_name, p_name));
			return String();
		}
	}
	return String();
}

} //namespace

Error GodotNoaBuildInspectorPlugin::run_report(const String &p_export_path, const Dictionary &p_preset_options, const Vector<uint8_t> &p_key, GodotNoaBuildInspector::Build &r_build) {
	GodotNoaBuildInspector::Options options;
	options.key = p_key;
	options.preset_options = p_preset_options;
	const String main = GodotNoaBuildInspector::resolve_export(p_export_path, options.program_files);
	GodotNoaBuildInspector::collect_references(options.references);
	return GodotNoaBuildInspector::inspect(main, options, r_build);
}

bool GodotNoaBuildInspectorPlugin::_open_last_export() {
	EditorExport *editor_export = EditorExport::get_singleton();
	// The build that was inspected last, if it is still there.
	const String last = EditorSettings::get_singleton()->get_project_metadata("godot_noa_build_inspector", "last_build", "");
	Dictionary options;
	String path;
	if (!last.is_empty() && FileAccess::exists(last)) {
		path = last;
	}
	// Else the newest result of the export presets.
	uint64_t newest = 0;
	for (int i = 0; editor_export && i < editor_export->get_export_preset_count(); i++) {
		Ref<EditorExportPreset> preset = editor_export->get_export_preset(i);
		const String export_path = preset.is_valid() ? preset->get_export_path() : String();
		if (export_path.is_empty() || !FileAccess::exists(export_path)) {
			continue;
		}
		if (path == export_path) {
			options = GodotNoaBuildInspector::preset_options(preset);
			break;
		}
		const uint64_t time = FileAccess::get_modified_time(export_path);
		if (path.is_empty() && time >= newest) {
			newest = time;
			options = GodotNoaBuildInspector::preset_options(preset);
			path = export_path;
		}
	}
	if (path.is_empty()) {
		return false;
	}
	return dialog->open_build(path, options) == OK;
}

void GodotNoaBuildInspectorPlugin::_open() {
	if (!dialog->has_loaded_build() && dialog->get_path().is_empty()) {
		if (!_open_last_export()) {
			dialog->show_empty_state();
		}
	}
	dialog->popup_dialog();
}

void GodotNoaBuildInspectorPlugin::inspect_export(const String &p_export_path, const Ref<EditorExportPreset> &p_preset) {
	if (dialog->open_build(p_export_path, GodotNoaBuildInspector::preset_options(p_preset)) == OK) {
		EditorSettings::get_singleton()->set_project_metadata("godot_noa_build_inspector", "last_build", p_export_path);
	}
	dialog->popup_dialog();
}

void GodotNoaBuildInspectorPlugin::_cli_poll() {
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	const bool busy = !efs || efs->is_scanning() || efs->is_importing() || !efs->get_filesystem();
	idle_polls = busy ? 0 : idle_polls + 1;
	if (idle_polls >= 2) {
		if (!window_path.is_empty()) {
			inspect_export(window_path);
			window_path = String();
		} else {
			_cli_run();
		}
		return;
	}
	SceneTree::get_singleton()->create_timer(0.5)->connect("timeout", callable_mp(this, &GodotNoaBuildInspectorPlugin::_cli_poll));
}

void GodotNoaBuildInspectorPlugin::_cli_run() {
	bool present = false;
	const String path = _cli_value("--inspect-build", present);
	if (path.is_empty()) {
		SceneTree::get_singleton()->quit(1);
		return;
	}
	GodotNoaBuildInspector::Build build;
	const Error err = run_report(path, Dictionary(), _key_from_environment(), build);
	if (err != OK) {
		for (const String &w : build.warnings) {
			print_line("Build Size Inspector: " + w);
		}
		ERR_PRINT(vformat("Build Size Inspector: can't read %s.", path));
		SceneTree::get_singleton()->quit(1);
		return;
	}
	bool top_present = false;
	const int top = _cli_value("--inspect-build-top", top_present).to_int();
	print_line(GodotNoaBuildInspector::to_text(build, top_present && top > 0 ? top : 15));

	bool report_present = false;
	const String report = _cli_value("--inspect-build-report", report_present);
	int code = 0;
	if (report_present) {
		Ref<FileAccess> f = report.is_empty() ? Ref<FileAccess>() : FileAccess::open(report, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_string(GodotNoaBuildInspector::to_json(build, top_present && top > 0 ? top : 100));
		} else {
			ERR_PRINT(vformat("Build Size Inspector: could not write the report to %s.", report));
			code = 1;
		}
	}
	SceneTree::get_singleton()->quit(code);
}

GodotNoaBuildInspectorPlugin::GodotNoaBuildInspectorPlugin() {
	singleton = this;
	dialog = memnew(GodotNoaBuildInspectorDialog);
	EditorNode::get_singleton()->get_gui_base()->add_child(dialog);
	add_tool_menu_item(TTRC("Build Size Inspector..."), callable_mp(this, &GodotNoaBuildInspectorPlugin::_open));

	bool present = false;
	(void)_cli_value("--inspect-build", present);
	// --inspect-build-window=<file> opens the window on a build once the editor is up (used by the click tests).
	bool window_present = false;
	window_path = _cli_value("--inspect-build-window", window_present);
	if (present || (window_present && !window_path.is_empty())) {
		SceneTree::get_singleton()->create_timer(1.0)->connect("timeout", callable_mp(this, &GodotNoaBuildInspectorPlugin::_cli_poll));
	}
}

GodotNoaBuildInspectorPlugin::~GodotNoaBuildInspectorPlugin() {
	remove_tool_menu_item(TTRC("Build Size Inspector..."));
	if (singleton == this) {
		singleton = nullptr;
	}
}
