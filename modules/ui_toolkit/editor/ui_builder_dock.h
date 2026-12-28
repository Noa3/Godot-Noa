/**************************************************************************/
/*  ui_builder_dock.h                                                     */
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

#include "../ui_document.h"
#include "../visual_tree_asset.h"

#include "core/io/image.h"
#include "editor/docks/editor_dock.h"
#include "editor/plugins/editor_plugin.h"

class Button;
class CodeEdit;
class ColorPickerButton;
class EditorFileDialog;
class ItemList;
class Label;
class LineEdit;
class OptionButton;
class RichTextLabel;
class ScrollContainer;
class SubViewport;
class TabContainer;
class TextureRect;
class Timer;
class Tree;
class VBoxContainer;

// Sits above the preview image. Shows the selection and picks elements; it never lets clicks through, so the
// previewed UI is not operated while it is edited (same as Unity's UI Builder viewport).
class UIBuilderOverlay : public Control {
	GDCLASS(UIBuilderOverlay, Control);

	Rect2 selected_rect;
	Rect2 hover_rect;
	bool has_selected = false;
	bool has_hover = false;

protected:
	void _notification(int p_what);
	void gui_input(const Ref<InputEvent> &p_event) override;
	static void _bind_methods();

public:
	void set_rects(bool p_has_selected, const Rect2 &p_selected, bool p_has_hover, const Rect2 &p_hover);
};

// The UI Builder window: edits a UXML file visually (Unity's UI Builder). Left: style sheets, hierarchy, library.
// Middle: preview, UXML source, USS source. Right: inspector for attributes and style, and the rules that apply.
// Everything is written to the same text files that the game reads; there is no second format.
class UIBuilderDock : public EditorDock {
	GDCLASS(UIBuilderDock, EditorDock);

	enum FieldKind {
		FIELD_ENUM,
		FIELD_TEXT,
		FIELD_COLOR,
	};
	struct StyleField {
		const char *section;
		const char *property;
		FieldKind kind;
		const char *options; // comma separated, for FIELD_ENUM
	};
	static const StyleField style_fields[];

	enum DialogMode {
		DIALOG_OPEN,
		DIALOG_NEW,
		DIALOG_ADD_SHEET,
		DIALOG_NEW_SHEET,
	};

	Ref<VisualTreeAsset> asset;
	String asset_path;
	bool dirty = false;
	int selected = -1;
	int hovered = -1;
	bool updating = false;
	Vector<String> undo_stack;
	Vector<String> redo_stack;
	// Classes switched on or off in the preview only (the pause overlay hidden by "overlay--gone", say). Never written to
	// the file. Keyed by node index; kept while the node count stays the same, so undo and style edits do not hide it again.
	struct PreviewClasses {
		Vector<String> removed; // classes of the element that are left off in the preview
		Vector<String> added; // classes that are only there in the preview
	};
	HashMap<int, PreviewClasses> preview_classes;
	Button *reset_classes_button = nullptr;
	HashMap<String, Ref<StyleSheet>> extra_sheets; // style sheets opened without a UXML file around them
	mutable HashMap<String, Ref<StyleSheet>> held_sheets; // keeps sheets alive so the loader cache returns the same object
	String current_sheet_path;
	bool sheet_dirty = false;

	// Widgets.
	Label *title_label = nullptr;
	Button *new_button = nullptr;
	Button *open_button = nullptr;
	Button *save_button = nullptr;
	Button *sheet_add_button = nullptr;
	Button *sheet_new_button = nullptr;
	Button *sheet_remove_button = nullptr;
	Button *duplicate_button = nullptr;
	Button *delete_button = nullptr;
	Button *up_button = nullptr;
	Button *down_button = nullptr;
	Button *uss_save_button = nullptr;
	Button *undo_button = nullptr;
	Button *redo_button = nullptr;
	ItemList *sheet_list = nullptr;
	Tree *hierarchy = nullptr;
	Tree *library = nullptr;
	TabContainer *center_tabs = nullptr;
	OptionButton *size_option = nullptr;
	OptionButton *zoom_option = nullptr;
	ScrollContainer *view_scroll = nullptr;
	SubViewport *viewport = nullptr;
	UIDocument *document = nullptr;
	TextureRect *view = nullptr;
	UIBuilderOverlay *overlay = nullptr;
	CodeEdit *uxml_edit = nullptr;
	RichTextLabel *uxml_status = nullptr;
	OptionButton *uss_picker = nullptr;
	CodeEdit *uss_edit = nullptr;
	RichTextLabel *uss_status = nullptr;
	Timer *uss_timer = nullptr;
	VBoxContainer *inspector_box = nullptr;
	RichTextLabel *rules_label = nullptr;
	EditorFileDialog *file_dialog = nullptr;
	DialogMode dialog_mode = DIALOG_OPEN;

	// Model.
	const VisualTreeAsset::Node *_node(int p_index) const;
	String _node_label(int p_index) const;
	bool _is_container(const String &p_tag) const;
	int _default_parent_for_new() const;
	void _begin_edit();
	void _after_edit(bool p_rebuild_hierarchy, bool p_rebuild_inspector);
	void _mark_dirty(bool p_dirty);
	void _restore(const String &p_text);

	// Style attribute helpers.
	Vector<Pair<String, String>> _read_style(int p_node) const;
	String _get_style(int p_node, const String &p_property) const;
	void _set_style(int p_node, const String &p_property, const String &p_value);

	// Views.
	void _refresh_all();
	void _rebuild_hierarchy();
	void _rebuild_preview();
	void _rebuild_inspector();
	void _rebuild_sheets();
	void _refresh_uxml_text();
	void _update_title();
	void _update_overlay();
	void _add_sample_data();
	void _apply_preview_classes();
	void _preview_class_toggled(bool p_on, int p_node, const String &p_class);
	void _preview_class_submitted(const String &p_text, LineEdit *p_edit);
	void _preview_class_picked(int p_index, OptionButton *p_button);
	void _reset_preview_classes();
	void _select(int p_node, bool p_from_hierarchy = false);
	Control *_find_control(int p_node) const;
	int _pick(const Point2 &p_position) const;
	void _collect_controls(Control *p_control, Vector<Control *> &r_out) const;
	Size2 _preview_size() const;
	float _zoom() const;
	void _apply_zoom_and_size();

	// Callbacks.
	void _hierarchy_selected();
	void _viewport_clicked(const Point2 &p_position);
	void _viewport_hovered(const Point2 &p_position);
	void _library_activated();
	int _add_element(const String &p_tag, int p_parent, int p_position);
	void _delete_selected();
	void _duplicate_selected();
	void _move_selected(int p_direction);
	void _undo();
	void _redo();
	void _save();
	void _new_file();
	void _open_file();
	void _dialog_file_selected(const String &p_path);
	void _add_sheet_pressed();
	void _new_sheet_pressed();
	void _remove_sheet_pressed();
	void _sheet_selected(int p_index);
	void _attribute_committed(const String &p_name, LineEdit *p_edit);
	void _attribute_submitted(const String &p_text, const String &p_name, LineEdit *p_edit);
	void _add_attribute_selected(int p_index, OptionButton *p_button);
	void _style_committed(const String &p_property, const Variant &p_value);
	void _style_enum_selected(int p_index, const String &p_property, OptionButton *p_button);
	void _style_color_closed(const String &p_property, ColorPickerButton *p_button);
	void _style_text_submitted(const String &p_text, const String &p_property);
	void _style_text_focus_exited(const String &p_property, LineEdit *p_edit);
	void _remove_attribute(const String &p_name);
	void _uxml_apply();
	void _uss_picked(int p_index);
	void _uss_text_changed();
	void _uss_completion_requested();
	void _uss_apply();
	void _uss_save();
	void _load_sheet_text(const String &p_path);
	Ref<StyleSheet> _sheet_for_path(const String &p_path) const;
	Vector<String> _attached_sheet_paths() const;
	void _add_sheet_path(const String &p_path);
	String _make_relative(const String &p_path) const;
	void _update_rules();

	// Drag and drop.
	bool _resolve_drop(const Point2 &p_position, int &r_parent, int &r_position) const;
	Variant _hierarchy_drag(const Point2 &p_position, Control *p_from);
	bool _hierarchy_can_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) const;
	void _hierarchy_drop(const Point2 &p_position, const Variant &p_data, Control *p_from);
	Variant _library_drag(const Point2 &p_position, Control *p_from);
	bool _viewport_can_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) const;
	void _viewport_drop(const Point2 &p_position, const Variant &p_data, Control *p_from);

protected:
	void _notification(int p_what);
	void shortcut_input(const Ref<InputEvent> &p_event) override;
	static void _bind_methods();

public:
	// Also used by tests and scripts.
	Error open_asset(const String &p_path);
	void open_stylesheet(const String &p_path);
	int add_element(const String &p_tag, int p_parent = -1);
	void select_node(int p_node) { _select(p_node); }
	void set_preview_class(int p_node, const String &p_class, bool p_active);
	bool is_preview_class_active(int p_node, const String &p_class) const;
	void reset_preview_classes() { _reset_preview_classes(); }
	bool has_preview_classes() const { return !preview_classes.is_empty(); }
	int get_selected_node() const { return selected; }
	void set_style_property(int p_node, const String &p_property, const String &p_value);
	void set_attribute(int p_node, const String &p_name, const String &p_value);
	String get_uxml_text() const;
	Ref<Image> get_preview_image() const;
	void float_window();
	bool is_dirty() const { return dirty; }
	Error save();
	void show_tab(int p_tab);
	UIBuilderDock();
};

class UIBuilderPlugin : public EditorPlugin {
	GDCLASS(UIBuilderPlugin, EditorPlugin);

	UIBuilderDock *dock = nullptr;
	void _open();

public:
	static void register_classes();
	virtual String get_plugin_name() const override { return "UIBuilder"; }
	virtual bool handles(Object *p_object) const override;
	virtual void edit(Object *p_object) override;
	UIBuilderPlugin();
	~UIBuilderPlugin();
};

#endif // TOOLS_ENABLED
