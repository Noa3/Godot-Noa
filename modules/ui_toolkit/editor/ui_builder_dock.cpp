/**************************************************************************/
/*  ui_builder_dock.cpp                                                   */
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

#ifdef TOOLS_ENABLED

#include "ui_builder_dock.h"

#include "../ui_elements.h"
#include "../ui_list_view.h"
#include "../ui_style_engine.h"
#include "../ui_tree_view.h"

#include "core/input/input_event.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "editor/docks/editor_dock_manager.h"
#include "editor/editor_node.h"
#include "editor/editor_string_names.h"
#include "editor/file_system/editor_file_system.h"
#include "editor/gui/editor_file_dialog.h"
#include "editor/settings/editor_settings.h"
#include "editor/themes/editor_scale.h"
#include "scene/gui/box_container.h"
#include "scene/gui/button.h"
#include "scene/gui/check_box.h"
#include "scene/gui/center_container.h"
#include "scene/gui/code_edit.h"
#include "scene/gui/color_picker.h"
#include "scene/gui/color_rect.h"
#include "scene/gui/foldable_container.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/item_list.h"
#include "scene/gui/label.h"
#include "scene/gui/line_edit.h"
#include "scene/gui/option_button.h"
#include "scene/gui/panel_container.h"
#include "scene/gui/rich_text_label.h"
#include "scene/gui/scroll_container.h"
#include "scene/gui/separator.h"
#include "scene/gui/split_container.h"
#include "scene/gui/tab_container.h"
#include "scene/gui/texture_rect.h"
#include "scene/gui/tree.h"
#include "scene/main/timer.h"
#include "scene/main/viewport.h"
#include "scene/resources/syntax_highlighter.h"

using namespace UITK;

/* UIBuilderOverlay */

void UIBuilderOverlay::set_rects(bool p_has_selected, const Rect2 &p_selected, bool p_has_hover, const Rect2 &p_hover) {
	if (p_has_selected == has_selected && p_has_hover == has_hover && p_selected == selected_rect && p_hover == hover_rect) {
		return;
	}
	has_selected = p_has_selected;
	has_hover = p_has_hover;
	selected_rect = p_selected;
	hover_rect = p_hover;
	queue_redraw();
}

void UIBuilderOverlay::_notification(int p_what) {
	if (p_what == NOTIFICATION_DRAW) {
		if (has_hover && (!has_selected || hover_rect != selected_rect)) {
			draw_rect(hover_rect, Color(0.35f, 0.6f, 1.0f, 0.9f), false, 1.0f);
		}
		if (has_selected) {
			draw_rect(selected_rect, Color(1.0f, 0.78f, 0.25f, 0.18f), true);
			draw_rect(selected_rect, Color(1.0f, 0.78f, 0.25f, 1.0f), false, 2.0f);
		}
	}
}

void UIBuilderOverlay::gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->is_pressed() && mb->get_button_index() == MouseButton::LEFT) {
		emit_signal("clicked", mb->get_position());
		accept_event();
		return;
	}
	Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid()) {
		emit_signal("hovered", mm->get_position());
	}
}

void UIBuilderOverlay::_bind_methods() {
	ADD_SIGNAL(MethodInfo("clicked", PropertyInfo(Variant::VECTOR2, "position")));
	ADD_SIGNAL(MethodInfo("hovered", PropertyInfo(Variant::VECTOR2, "position")));
}

/* UIBuilderDock */

const UIBuilderDock::StyleField UIBuilderDock::style_fields[] = {
	{ "Layout", "flex-direction", FIELD_ENUM, "row,row-reverse,column,column-reverse" },
	{ "Layout", "flex-wrap", FIELD_ENUM, "nowrap,wrap,wrap-reverse" },
	{ "Layout", "flex-grow", FIELD_TEXT, "" },
	{ "Layout", "flex-shrink", FIELD_TEXT, "" },
	{ "Layout", "flex-basis", FIELD_TEXT, "" },
	{ "Layout", "align-items", FIELD_ENUM, "flex-start,flex-end,center,stretch" },
	{ "Layout", "align-self", FIELD_ENUM, "auto,flex-start,flex-end,center,stretch" },
	{ "Layout", "justify-content", FIELD_ENUM, "flex-start,flex-end,center,space-between,space-around,space-evenly" },
	{ "Layout", "gap", FIELD_TEXT, "" },
	{ "Size", "width", FIELD_TEXT, "" },
	{ "Size", "height", FIELD_TEXT, "" },
	{ "Size", "min-width", FIELD_TEXT, "" },
	{ "Size", "min-height", FIELD_TEXT, "" },
	{ "Size", "max-width", FIELD_TEXT, "" },
	{ "Size", "max-height", FIELD_TEXT, "" },
	{ "Spacing", "margin", FIELD_TEXT, "" },
	{ "Spacing", "padding", FIELD_TEXT, "" },
	{ "Position", "position", FIELD_ENUM, "relative,absolute" },
	{ "Position", "left", FIELD_TEXT, "" },
	{ "Position", "top", FIELD_TEXT, "" },
	{ "Position", "right", FIELD_TEXT, "" },
	{ "Position", "bottom", FIELD_TEXT, "" },
	{ "Position", "z-index", FIELD_TEXT, "" },
	{ "Background", "background-color", FIELD_COLOR, "" },
	{ "Background", "background-image", FIELD_TEXT, "" },
	{ "Background", "-unity-background-scale-mode", FIELD_ENUM, "stretch-to-fill,scale-and-crop,scale-to-fit" },
	{ "Background", "-unity-background-image-tint-color", FIELD_COLOR, "" },
	{ "Background", "background-size", FIELD_TEXT, "" },
	{ "Background", "background-position", FIELD_TEXT, "" },
	{ "Background", "background-repeat", FIELD_ENUM, "no-repeat,repeat,repeat-x,repeat-y" },
	{ "Border", "border-width", FIELD_TEXT, "" },
	{ "Border", "border-color", FIELD_COLOR, "" },
	{ "Border", "border-radius", FIELD_TEXT, "" },
	{ "Text", "color", FIELD_COLOR, "" },
	{ "Text", "font-size", FIELD_TEXT, "" },
	{ "Text", "-unity-font-style", FIELD_ENUM, "normal,italic,bold,bold-and-italic" },
	{ "Text", "-unity-text-align", FIELD_ENUM, "upper-left,upper-center,upper-right,middle-left,middle-center,middle-right,lower-left,lower-center,lower-right" },
	{ "Text", "white-space", FIELD_ENUM, "normal,nowrap" },
	{ "Text", "text-overflow", FIELD_ENUM, "clip,ellipsis" },
	{ "Text", "text-shadow", FIELD_TEXT, "" },
	{ "Text", "-unity-text-outline-width", FIELD_TEXT, "" },
	{ "Text", "-unity-text-outline-color", FIELD_COLOR, "" },
	{ "Text", "letter-spacing", FIELD_TEXT, "" },
	{ "Text", "word-spacing", FIELD_TEXT, "" },
	{ "Appearance", "opacity", FIELD_TEXT, "" },
	{ "Appearance", "display", FIELD_ENUM, "flex,none" },
	{ "Appearance", "visibility", FIELD_ENUM, "visible,hidden" },
	{ "Appearance", "overflow", FIELD_ENUM, "visible,hidden" },
	{ "Transform", "translate", FIELD_TEXT, "" },
	{ "Transform", "rotate", FIELD_TEXT, "" },
	{ "Transform", "scale", FIELD_TEXT, "" },
	{ "Transform", "transform-origin", FIELD_TEXT, "" },
	{ "Transition", "transition", FIELD_TEXT, "" },
	{ "Transition", "transition-property", FIELD_TEXT, "" },
	{ "Transition", "transition-duration", FIELD_TEXT, "" },
	{ "Transition", "transition-delay", FIELD_TEXT, "" },
	{ "Transition", "transition-timing-function", FIELD_ENUM, "ease,linear,ease-in,ease-out,ease-in-out,ease-in-sine,ease-out-sine,ease-in-cubic,ease-out-cubic,ease-out-back,ease-out-elastic,ease-out-bounce" },
	{ nullptr, nullptr, FIELD_TEXT, "" },
};

static const char *const LIBRARY_CONTAINERS[] = { "VisualElement", "Box", "GroupBox", "ScrollView", "Foldout", "TwoPaneSplitView", "TabView", "RadioButtonGroup", nullptr };
static const char *const LIBRARY_CONTROLS[] = { "Label", "Button", "RepeatButton", "TextField", "IntegerField", "LongField", "FloatField", "DoubleField", "Toggle", "RadioButton", "Slider", "SliderInt", "MinMaxSlider", "ProgressBar", "DropdownField", "EnumField", "ListView", "TreeView", "Image", nullptr };

static const Vector2i PREVIEW_SIZES[] = { Vector2i(1920, 1080), Vector2i(1280, 720), Vector2i(800, 600), Vector2i(390, 844), Vector2i(844, 390) };
static const char *const PREVIEW_SIZE_NAMES[] = { "1920 x 1080", "1280 x 720", "800 x 600", "Phone portrait 390 x 844", "Phone landscape 844 x 390" };
static const float ZOOM_VALUES[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };

static String _icon_for_tag(const String &p_tag) {
	if (p_tag == "Label") {
		return "Label";
	} else if (p_tag == "Button" || p_tag == "RepeatButton") {
		return "Button";
	} else if (p_tag == "TextField") {
		return "LineEdit";
	} else if (p_tag == "IntegerField" || p_tag == "LongField" || p_tag == "FloatField" || p_tag == "DoubleField") {
		return "SpinBox";
	} else if (p_tag == "Toggle" || p_tag == "RadioButton") {
		return "CheckBox";
	} else if (p_tag == "RadioButtonGroup") {
		return "VBoxContainer";
	} else if (p_tag == "Slider" || p_tag == "SliderInt" || p_tag == "MinMaxSlider") {
		return "HSlider";
	} else if (p_tag == "EnumField") {
		return "OptionButton";
	} else if (p_tag == "TreeView") {
		return "Tree";
	} else if (p_tag == "ProgressBar") {
		return "ProgressBar";
	} else if (p_tag == "DropdownField") {
		return "OptionButton";
	} else if (p_tag == "Image") {
		return "TextureRect";
	} else if (p_tag == "ListView") {
		return "ItemList";
	} else if (p_tag == "Bindings" || p_tag == "DataBinding") {
		return "LinkButton";
	} else if (p_tag == "ScrollView") {
		return "ScrollContainer";
	} else if (p_tag == "Foldout") {
		return "FoldableContainer";
	} else if (p_tag == "TwoPaneSplitView") {
		return "HSplitContainer";
	} else if (p_tag == "TabView" || p_tag == "Tab") {
		return "TabContainer";
	} else if (p_tag == "Box" || p_tag == "GroupBox") {
		return "PanelContainer";
	} else if (p_tag == "Style") {
		return "Theme";
	} else if (p_tag == "Template" || p_tag == "Instance") {
		return "PackedScene";
	} else if (p_tag == "UXML") {
		return "CanvasLayer";
	}
	return "Control";
}

// The attributes that make sense for an element type, offered in the inspector's "Add attribute" list.
static Vector<String> _attributes_for_tag(const String &p_tag) {
	Vector<String> out;
	const auto add = [&](std::initializer_list<const char *> p_names) {
		for (const char *name : p_names) {
			out.push_back(name);
		}
	};
	if (p_tag == "Label" || p_tag == "Button" || p_tag == "RepeatButton") {
		add({ "text" });
	} else if (p_tag == "TextField") {
		add({ "label", "value", "multiline", "password", "readonly", "max-length" });
	} else if (p_tag == "IntegerField" || p_tag == "LongField" || p_tag == "FloatField" || p_tag == "DoubleField") {
		add({ "label", "value", "readonly" });
	} else if (p_tag == "Toggle" || p_tag == "RadioButton") {
		add({ "label", "value" });
	} else if (p_tag == "RadioButtonGroup") {
		add({ "choices", "value" });
	} else if (p_tag == "Slider" || p_tag == "SliderInt") {
		add({ "label", "value", "low-value", "high-value", "direction" });
	} else if (p_tag == "MinMaxSlider") {
		add({ "label", "min-value", "max-value", "low-limit", "high-limit" });
	} else if (p_tag == "ProgressBar") {
		add({ "value", "low-value", "high-value" });
	} else if (p_tag == "DropdownField" || p_tag == "EnumField") {
		add({ "label", "choices", "index" });
	} else if (p_tag == "ListView" || p_tag == "TreeView") {
		add({ "fixed-item-height", "selection-type", "show-alternating-row-backgrounds" });
		if (p_tag == "ListView") {
			add({ "item-template" });
		}
	} else if (p_tag == "ScrollView") {
		add({ "mode" });
	} else if (p_tag == "TwoPaneSplitView") {
		add({ "orientation" });
	} else if (p_tag == "Foldout") {
		add({ "text", "value" });
	} else if (p_tag == "Tab") {
		add({ "label" });
	} else if (p_tag == "Image") {
		add({ "image", "src" });
	} else if (p_tag == "Instance" || p_tag == "Template") {
		add({ "template", "src" });
	}
	if (p_tag != "Style" && p_tag != "Template" && p_tag != "UXML") {
		add({ "tooltip", "focusable", "picking-mode", "enabled", "binding-path", "data-source", "data-source-path" });
	}
	return out;
}

const VisualTreeAsset::Node *UIBuilderDock::_node(int p_index) const {
	if (asset.is_null() || p_index < 0 || p_index >= asset->get_node_count()) {
		return nullptr;
	}
	return &asset->get_nodes()[p_index];
}

String UIBuilderDock::_node_label(int p_index) const {
	const VisualTreeAsset::Node *n = _node(p_index);
	if (n == nullptr) {
		return String();
	}
	if (p_index == 0) {
		return asset_path.is_empty() ? String("UXML") : asset_path.get_file();
	}
	String text = n->tag;
	const String name = n->get_attribute("name");
	if (!name.is_empty()) {
		text += "  #" + name;
	}
	const String classes = n->get_attribute("class").strip_edges();
	if (!classes.is_empty()) {
		text += "  ." + classes.replace(" ", " .");
	}
	if (n->tag == "Style") {
		text += "  " + n->get_attribute("src").get_file();
	}
	return text;
}

bool UIBuilderDock::_is_container(const String &p_tag) const {
	return p_tag == "UXML" || p_tag == "VisualElement" || p_tag == "Box" || p_tag == "GroupBox" || p_tag == "ScrollView" || p_tag == "Foldout" || p_tag == "TwoPaneSplitView" || p_tag == "TabView" || p_tag == "Tab" || p_tag == "Toolbar" || p_tag == "PopupWindow" || p_tag == "TemplateContainer";
}

int UIBuilderDock::_default_parent_for_new() const {
	const VisualTreeAsset::Node *n = _node(selected);
	if (n == nullptr) {
		return 0;
	}
	if (_is_container(n->tag)) {
		return selected;
	}
	return n->parent >= 0 ? n->parent : 0;
}

/* Undo and dirty state */

void UIBuilderDock::_begin_edit() {
	ERR_FAIL_COND(asset.is_null());
	undo_stack.push_back(asset->serialize());
	if (undo_stack.size() > 100) {
		undo_stack.remove_at(0);
	}
	redo_stack.clear();
}

void UIBuilderDock::_mark_dirty(bool p_dirty) {
	dirty = p_dirty;
	_update_title();
}

void UIBuilderDock::_after_edit(bool p_rebuild_hierarchy, bool p_rebuild_inspector) {
	_mark_dirty(true);
	if (selected >= 0 && selected >= asset->get_node_count()) {
		selected = asset->get_node_count() - 1;
	}
	if (p_rebuild_hierarchy) {
		_rebuild_hierarchy();
	}
	if (p_rebuild_inspector) {
		_rebuild_inspector();
	}
	_rebuild_sheets();
	_rebuild_preview();
	_refresh_uxml_text();
	_update_rules();
	undo_button->set_disabled(undo_stack.is_empty());
	redo_button->set_disabled(redo_stack.is_empty());
}

void UIBuilderDock::_restore(const String &p_text) {
	const int old_count = asset->get_node_count();
	const Error err = asset->parse(p_text, asset_path);
	if (asset->get_node_count() != old_count) {
		preview_classes.clear(); // node numbers moved
	}
	if (err != OK) {
		EditorNode::get_singleton()->show_warning(TTR("The previous state could not be restored."));
	}
	if (selected >= asset->get_node_count()) {
		selected = asset->get_node_count() - 1;
	}
	_after_edit(true, true);
}

void UIBuilderDock::_undo() {
	if (asset.is_null() || undo_stack.is_empty()) {
		return;
	}
	redo_stack.push_back(asset->serialize());
	const String text = undo_stack[undo_stack.size() - 1];
	undo_stack.remove_at(undo_stack.size() - 1);
	_restore(text);
}

void UIBuilderDock::_redo() {
	if (asset.is_null() || redo_stack.is_empty()) {
		return;
	}
	undo_stack.push_back(asset->serialize());
	const String text = redo_stack[redo_stack.size() - 1];
	redo_stack.remove_at(redo_stack.size() - 1);
	_restore(text);
}

/* Style attribute helpers */

Vector<Pair<String, String>> UIBuilderDock::_read_style(int p_node) const {
	Vector<Pair<String, String>> out;
	const VisualTreeAsset::Node *n = _node(p_node);
	if (n == nullptr) {
		return out;
	}
	for (const String &piece : n->get_attribute("style").split(";")) {
		const int colon = piece.find_char(':');
		if (colon <= 0) {
			continue;
		}
		out.push_back(Pair<String, String>(piece.substr(0, colon).strip_edges(), piece.substr(colon + 1).strip_edges()));
	}
	return out;
}

String UIBuilderDock::_get_style(int p_node, const String &p_property) const {
	for (const Pair<String, String> &p : _read_style(p_node)) {
		if (p.first == p_property) {
			return p.second;
		}
	}
	return String();
}

void UIBuilderDock::_set_style(int p_node, const String &p_property, const String &p_value) {
	Vector<Pair<String, String>> style = _read_style(p_node);
	bool found = false;
	for (int i = 0; i < style.size(); i++) {
		if (style[i].first == p_property) {
			found = true;
			if (p_value.is_empty()) {
				style.remove_at(i);
			} else {
				style.write[i].second = p_value;
			}
			break;
		}
	}
	if (!found && !p_value.is_empty()) {
		style.push_back(Pair<String, String>(p_property, p_value));
	}
	String text;
	for (const Pair<String, String> &p : style) {
		text += p.first + ": " + p.second + "; ";
	}
	asset->set_node_attribute(p_node, "style", text.strip_edges());
}

/* Hierarchy, preview, inspector */

void UIBuilderDock::_update_title() {
	String text = asset.is_null() ? TTR("No UXML file open") : (asset_path.is_empty() ? TTR("Unsaved UXML") : asset_path);
	if (dirty) {
		text += " *";
	}
	title_label->set_text(text);
	save_button->set_disabled(asset.is_null());
	set_title(dirty ? TTR("UI Builder") + " *" : TTR("UI Builder"));
}

void UIBuilderDock::_rebuild_hierarchy() {
	updating = true;
	hierarchy->clear();
	if (asset.is_valid() && asset->get_node_count() > 0) {
		// Depth first; the stack keeps the tree item of every parent.
		struct Entry {
			int node;
			TreeItem *parent;
		};
		Vector<Entry> stack;
		stack.push_back({ 0, nullptr });
		TreeItem *to_select = nullptr;
		while (!stack.is_empty()) {
			const Entry e = stack[stack.size() - 1];
			stack.remove_at(stack.size() - 1);
			TreeItem *item = hierarchy->create_item(e.parent);
			item->set_text(0, _node_label(e.node));
			item->set_metadata(0, e.node);
			item->set_accept_children(true); // Needed for the tree to offer drop positions.
			item->set_icon(0, get_editor_theme_icon(_icon_for_tag(_node(e.node)->tag)));
			const String tag = _node(e.node)->tag;
			if (tag == "Style" || tag == "Template") {
				item->set_custom_color(0, get_theme_color(SNAME("font_disabled_color"), SNAME("Editor")));
			}
			if (e.node == selected) {
				to_select = item;
			}
			const Vector<int> &kids = _node(e.node)->children;
			for (int i = kids.size() - 1; i >= 0; i--) {
				stack.push_back({ kids[i], item });
			}
		}
		if (to_select != nullptr) {
			to_select->select(0);
		}
	}
	updating = false;
}

void UIBuilderDock::_rebuild_sheets() {
	sheet_list->clear();
	for (const String &path : _attached_sheet_paths()) {
		_sheet_for_path(path);
		sheet_list->add_item(path.get_file(), get_editor_theme_icon(SNAME("Theme")));
		sheet_list->set_item_tooltip(-1, path);
		sheet_list->set_item_metadata(-1, path);
	}
	// USS picker: attached sheets plus ones opened on their own.
	const String current = uss_picker->get_selected() >= 0 ? String(uss_picker->get_selected_metadata()) : String();
	uss_picker->clear();
	Vector<String> paths = _attached_sheet_paths();
	for (const KeyValue<String, Ref<StyleSheet>> &kv : extra_sheets) {
		if (!paths.has(kv.key)) {
			paths.push_back(kv.key);
		}
	}
	for (const String &path : paths) {
		uss_picker->add_item(path.get_file());
		uss_picker->set_item_metadata(-1, path);
		uss_picker->set_item_tooltip(-1, path);
		if (path == current || path == current_sheet_path) {
			uss_picker->select(uss_picker->get_item_count() - 1);
		}
	}
	if (uss_picker->get_item_count() > 0 && uss_picker->get_selected() < 0) {
		uss_picker->select(0);
	}
	if (uss_picker->get_selected() >= 0) {
		const String path = uss_picker->get_selected_metadata();
		if (path != current_sheet_path) {
			_load_sheet_text(path);
		}
	} else {
		current_sheet_path = String();
		uss_edit->set_text("");
		uss_edit->set_editable(false);
		uss_status->set_text(TTR("Add a style sheet in the StyleSheets list to edit it here."));
	}
}

void UIBuilderDock::_refresh_uxml_text() {
	if (uxml_edit->has_focus() || asset.is_null()) {
		return;
	}
	uxml_edit->set_text(asset->serialize());
	uxml_status->set_text("");
}

void UIBuilderDock::_refresh_all() {
	_update_title();
	_rebuild_hierarchy();
	_rebuild_sheets();
	_rebuild_preview();
	_rebuild_inspector();
	_refresh_uxml_text();
	_update_rules();
	undo_button->set_disabled(undo_stack.is_empty());
	redo_button->set_disabled(redo_stack.is_empty());
}

Size2 UIBuilderDock::_preview_size() const {
	const int i = CLAMP(size_option->get_selected(), 0, 4);
	return Size2(PREVIEW_SIZES[i]);
}

float UIBuilderDock::_zoom() const {
	const int selected_zoom = zoom_option->get_selected();
	if (selected_zoom <= 0) {
		// "Fit": as large as the area allows, never larger than the real size.
		const Size2 size = _preview_size();
		const Size2 available = view_scroll->get_size() - Size2(24, 24) * EDSCALE;
		if (available.x <= 0 || available.y <= 0) {
			return 0.5f;
		}
		return CLAMP(MIN(available.x / size.x, available.y / size.y), 0.1f, 1.0f);
	}
	return ZOOM_VALUES[CLAMP(selected_zoom - 1, 0, 5)];
}

void UIBuilderDock::_apply_zoom_and_size() {
	const Size2 size = _preview_size();
	viewport->set_size(Vector2i(size));
	const Size2 shown = size * _zoom();
	view->set_custom_minimum_size(shown);
	view->set_size(shown);
	overlay->set_custom_minimum_size(shown);
	overlay->set_size(shown);
	_update_overlay();
}

void UIBuilderDock::_rebuild_preview() {
	if (document == nullptr) {
		return;
	}
	if (asset.is_null()) {
		document->set_visual_tree_asset(Ref<VisualTreeAsset>());
		document->rebuild();
		return;
	}
	document->set_visual_tree_asset(asset);
	document->rebuild();
	_add_sample_data();
	_apply_preview_classes();
	// The document may rebuild once more in a deferred call; the samples are added to the new elements then.
	callable_mp(this, &UIBuilderDock::_add_sample_data).call_deferred();
	callable_mp(this, &UIBuilderDock::_apply_preview_classes).call_deferred();
	_apply_zoom_and_size();
	callable_mp(this, &UIBuilderDock::_update_overlay).call_deferred();
}

// An empty list in the preview says nothing about the layout, so lists without an item source get sample rows.
// Only in the preview; the file is not touched.
void UIBuilderDock::_add_sample_data() {
	if (document == nullptr || document->get_root_visual_element() == nullptr) {
		return;
	}
	Vector<Control *> all;
	_collect_controls(document->get_root_visual_element(), all);
	for (Control *c : all) {
		if (TreeView *tree = Object::cast_to<TreeView>(c)) {
			if (tree->get_root_items().is_empty() && tree->get_make_item().is_null() && tree->get_item_template().is_null()) {
				Array roots;
				for (int i = 1; i <= 3; i++) {
					Array children;
					for (int j = 1; j <= 2; j++) {
						Dictionary child;
						child["data"] = vformat("Item %d.%d", i, j);
						children.push_back(child);
					}
					Dictionary root;
					root["data"] = vformat("Group %d", i);
					root["children"] = children;
					roots.push_back(root);
				}
				tree->set_root_items(roots);
				tree->expand_item(1);
			}
			continue;
		}
		ListView *list = Object::cast_to<ListView>(c);
		if (list != nullptr && list->get_items_source().is_empty() && list->get_item_template().is_null()) {
			Array items;
			for (int i = 1; i <= 12; i++) {
				items.push_back(vformat("Item %d", i));
			}
			list->set_items_source(items);
		}
	}
}

// Applies the preview-only class changes to the live elements and restyles. Safe to call more than once.
void UIBuilderDock::_apply_preview_classes() {
	if (document == nullptr || document->get_root_visual_element() == nullptr || asset.is_null()) {
		return;
	}
	if (preview_classes.is_empty()) {
		if (reset_classes_button != nullptr) {
			reset_classes_button->set_disabled(true);
		}
		_update_rules();
		return;
	}
	for (const KeyValue<int, PreviewClasses> &kv : preview_classes) {
		Control *c = _find_control(kv.key);
		if (c == nullptr) {
			continue;
		}
		for (const String &name : kv.value.removed) {
			UIElements::remove_from_class_list(c, name);
		}
		for (const String &name : kv.value.added) {
			UIElements::add_to_class_list(c, name);
		}
	}
	UIElements::restyle(document->get_root_visual_element());
	_apply_zoom_and_size();
	if (reset_classes_button != nullptr) {
		reset_classes_button->set_disabled(false);
	}
	_update_rules();
}

static Vector<String> _split_class_attribute(const String &p_value) {
	Vector<String> out;
	for (const String &part : p_value.split(" ", false)) {
		if (!part.is_empty() && !out.has(part)) {
			out.push_back(part);
		}
	}
	return out;
}

void UIBuilderDock::set_preview_class(int p_node, const String &p_class, bool p_active) {
	const VisualTreeAsset::Node *n = _node(p_node);
	if (n == nullptr || p_class.is_empty()) {
		return;
	}
	PreviewClasses &pc = preview_classes[p_node];
	const bool own = _split_class_attribute(n->get_attribute("class")).has(p_class);
	Vector<String> &list = own ? pc.removed : pc.added;
	// A class of the element is an override when it is off; a class that is not in the file is one when it is on.
	const bool is_override = own ? !p_active : p_active;
	if (is_override && !list.has(p_class)) {
		list.push_back(p_class);
	} else if (!is_override) {
		list.erase(p_class);
	}
	if (pc.removed.is_empty() && pc.added.is_empty()) {
		preview_classes.erase(p_node);
	}
	_rebuild_preview();
	_rebuild_inspector();
}

bool UIBuilderDock::is_preview_class_active(int p_node, const String &p_class) const {
	const VisualTreeAsset::Node *n = _node(p_node);
	if (n == nullptr) {
		return false;
	}
	const bool own = _split_class_attribute(n->get_attribute("class")).has(p_class);
	const HashMap<int, PreviewClasses>::ConstIterator it = preview_classes.find(p_node);
	if (own) {
		return it == preview_classes.end() || !it->value.removed.has(p_class);
	}
	return it != preview_classes.end() && it->value.added.has(p_class);
}

void UIBuilderDock::_preview_class_toggled(bool p_on, int p_node, const String &p_class) {
	set_preview_class(p_node, p_class, p_on);
}

void UIBuilderDock::_preview_class_submitted(const String &p_text, LineEdit *p_edit) {
	for (const String &name : _split_class_attribute(p_text.replace(".", " "))) {
		set_preview_class(selected, name, true);
	}
}

void UIBuilderDock::_preview_class_picked(int p_index, OptionButton *p_button) {
	if (p_index > 0) {
		set_preview_class(selected, p_button->get_item_text(p_index), true);
	}
}

void UIBuilderDock::_reset_preview_classes() {
	if (preview_classes.is_empty()) {
		return;
	}
	preview_classes.clear();
	_rebuild_preview();
	_rebuild_inspector();
}

void UIBuilderDock::_collect_controls(Control *p_control, Vector<Control *> &r_out) const {
	r_out.push_back(p_control);
	for (int i = 0; i < p_control->get_child_count(); i++) {
		if (Control *c = Object::cast_to<Control>(p_control->get_child(i))) {
			_collect_controls(c, r_out);
		}
	}
}

Control *UIBuilderDock::_find_control(int p_node) const {
	if (document == nullptr || document->get_root_visual_element() == nullptr || asset.is_null()) {
		return nullptr;
	}
	if (p_node == 0) {
		return document->get_root_visual_element();
	}
	Vector<Control *> all;
	_collect_controls(document->get_root_visual_element(), all);
	for (Control *c : all) {
		if (c->has_meta(VisualTreeAsset::META_NODE) && (uint64_t)c->get_meta(VisualTreeAsset::META_ASSET) == (uint64_t)asset->get_instance_id() && (int)c->get_meta(VisualTreeAsset::META_NODE) == p_node) {
			return c;
		}
	}
	return nullptr;
}

int UIBuilderDock::_pick(const Point2 &p_position) const {
	if (document == nullptr || document->get_root_visual_element() == nullptr || asset.is_null()) {
		return -1;
	}
	const Point2 point = p_position / _zoom();
	Vector<Control *> all;
	_collect_controls(document->get_root_visual_element(), all);
	int best = 0;
	// Later controls are drawn on top, and children after their parents, so the last hit is the topmost.
	for (Control *c : all) {
		if (!c->is_visible_in_tree() || !c->has_meta(VisualTreeAsset::META_NODE)) {
			continue;
		}
		if ((uint64_t)c->get_meta(VisualTreeAsset::META_ASSET) != (uint64_t)asset->get_instance_id()) {
			continue;
		}
		if (c->get_global_rect().has_point(point)) {
			best = c->get_meta(VisualTreeAsset::META_NODE);
		}
	}
	return best;
}

void UIBuilderDock::_update_overlay() {
	if (overlay == nullptr) {
		return;
	}
	const float zoom = _zoom();
	Rect2 sel, hov;
	bool has_sel = false, has_hov = false;
	if (Control *c = _find_control(selected)) {
		sel = Rect2(c->get_global_rect().position * zoom, c->get_global_rect().size * zoom);
		has_sel = true;
	}
	if (hovered >= 0) {
		if (Control *c = _find_control(hovered)) {
			hov = Rect2(c->get_global_rect().position * zoom, c->get_global_rect().size * zoom);
			has_hov = true;
		}
	}
	overlay->set_rects(has_sel, sel, has_hov, hov);
}

void UIBuilderDock::_select(int p_node, bool p_from_hierarchy) {
	if (asset.is_null()) {
		return;
	}
	selected = p_node;
	if (!p_from_hierarchy) {
		updating = true;
		hierarchy->deselect_all();
		for (TreeItem *item = hierarchy->get_root(); item != nullptr; item = item->get_next_in_tree()) {
			if ((int)item->get_metadata(0) == p_node) {
				item->select(0);
				hierarchy->scroll_to_item(item);
				break;
			}
		}
		updating = false;
	}
	_rebuild_inspector();
	_update_overlay();
	_update_rules();
}

void UIBuilderDock::_hierarchy_selected() {
	if (updating) {
		return;
	}
	TreeItem *item = hierarchy->get_selected();
	if (item == nullptr) {
		return;
	}
	_select(item->get_metadata(0), true);
}

void UIBuilderDock::_viewport_clicked(const Point2 &p_position) {
	const int picked = _pick(p_position);
	if (picked >= 0) {
		_select(picked);
	}
}

void UIBuilderDock::_viewport_hovered(const Point2 &p_position) {
	const int h = _pick(p_position);
	if (h != hovered) {
		hovered = h;
		_update_overlay();
	}
}

/* Inspector */

void UIBuilderDock::_rebuild_inspector() {
	for (int i = inspector_box->get_child_count() - 1; i >= 0; i--) {
		Node *c = inspector_box->get_child(i);
		inspector_box->remove_child(c);
		c->queue_free();
	}
	const VisualTreeAsset::Node *n = _node(selected);
	if (n == nullptr) {
		Label *hint = memnew(Label);
		hint->set_text(TTR("Select an element in the hierarchy or in the preview."));
		hint->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		inspector_box->add_child(hint);
		return;
	}

	Label *header = memnew(Label);
	header->set_text(n->tag + (selected == 0 ? String(" (root)") : String()));
	header->add_theme_font_override(SceneStringName(font), get_theme_font(SNAME("bold"), EditorStringName(EditorFonts)));
	inspector_box->add_child(header);

	// Attributes.
	FoldableContainer *attr_section = memnew(FoldableContainer);
	attr_section->set_title(TTR("Attributes"));
	inspector_box->add_child(attr_section);
	VBoxContainer *attr_box = memnew(VBoxContainer);
	attr_section->add_child(attr_box);
	GridContainer *attr_grid = memnew(GridContainer);
	attr_grid->set_columns(3);
	attr_grid->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	attr_box->add_child(attr_grid);

	Vector<String> shown;
	if (selected != 0) {
		shown.push_back("name");
		shown.push_back("class");
	}
	for (const Pair<String, String> &a : n->attributes) {
		if (a.first != "style" && !shown.has(a.first)) {
			shown.push_back(a.first);
		}
	}
	for (const String &name : shown) {
		Label *label = memnew(Label);
		label->set_text(name);
		attr_grid->add_child(label);
		LineEdit *edit = memnew(LineEdit);
		edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
		edit->set_text(n->get_attribute(name));
		edit->set_name("attr_" + name);
		edit->connect("text_submitted", callable_mp(this, &UIBuilderDock::_attribute_submitted).bind(name, edit));
		edit->connect("focus_exited", callable_mp(this, &UIBuilderDock::_attribute_committed).bind(name, edit));
		attr_grid->add_child(edit);
		if (name == "name" || name == "class") {
			attr_grid->add_child(memnew(Control));
		} else {
			Button *remove = memnew(Button);
			remove->set_text("x");
			remove->set_tooltip_text(TTR("Remove attribute"));
			remove->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_remove_attribute).bind(name));
			attr_grid->add_child(remove);
		}
	}
	// Attributes this element type knows about and that are not set yet.
	OptionButton *add = memnew(OptionButton);
	add->add_item(TTR("Add attribute..."));
	for (const String &attribute_name : _attributes_for_tag(n->tag)) {
		if (!n->has_attribute(attribute_name)) {
			add->add_item(attribute_name);
		}
	}
	add->connect("item_selected", callable_mp(this, &UIBuilderDock::_add_attribute_selected).bind(add));
	attr_box->add_child(add);

	// Preview classes: show hidden states without touching the file.
	{
		const Vector<String> own = _split_class_attribute(n->get_attribute("class"));
		const HashMap<int, PreviewClasses>::ConstIterator pc = preview_classes.find(selected);
		FoldableContainer *cls_section = memnew(FoldableContainer);
		cls_section->set_title(TTR("Preview classes"));
		cls_section->set_folded(own.is_empty() && pc == preview_classes.end());
		inspector_box->add_child(cls_section);
		VBoxContainer *cls_box = memnew(VBoxContainer);
		cls_section->add_child(cls_box);
		Label *note = memnew(Label);
		note->set_text(TTR("Switches classes on or off in the preview only. The file is not changed."));
		note->set_autowrap_mode(TextServer::AUTOWRAP_WORD_SMART);
		note->set_modulate(Color(1, 1, 1, 0.6));
		cls_box->add_child(note);
		Vector<String> all = own;
		if (pc != preview_classes.end()) {
			for (const String &name : pc->value.added) {
				all.push_back(name);
			}
		}
		for (const String &name : all) {
			CheckBox *box = memnew(CheckBox);
			box->set_text(name + (own.has(name) ? String() : String(" (") + TTR("preview only") + ")"));
			box->set_pressed_no_signal(is_preview_class_active(selected, name));
			box->set_name("class_" + name);
			box->connect(SceneStringName(toggled), callable_mp(this, &UIBuilderDock::_preview_class_toggled).bind(selected, name));
			cls_box->add_child(box);
		}
		// Classes the style sheets define, so a state like "overlay--shown" can be found without remembering it.
		Vector<String> known;
		for (const String &sheet_path : _attached_sheet_paths()) {
			const Ref<StyleSheet> sheet = _sheet_for_path(sheet_path);
			if (sheet.is_null()) {
				continue;
			}
			for (const UITK::Rule &rule : sheet->get_rules()) {
				for (const UITK::Selector &sel : rule.selectors) {
					for (const UITK::SelectorPart &part : sel.parts) {
						for (const String &name : part.classes) {
							if (!known.has(name) && !all.has(name)) {
								known.push_back(name);
							}
						}
					}
				}
			}
		}
		known.sort();
		if (!known.is_empty()) {
			OptionButton *pick = memnew(OptionButton);
			pick->set_clip_text(true);
			pick->set_name("preview_class_pick");
			pick->add_item(TTR("Classes from the style sheets..."));
			for (const String &name : known) {
				pick->add_item(name);
			}
			pick->connect("item_selected", callable_mp(this, &UIBuilderDock::_preview_class_picked).bind(pick));
			cls_box->add_child(pick);
		}
		LineEdit *add_class = memnew(LineEdit);
		add_class->set_placeholder(TTR("Add class for the preview..."));
		add_class->set_name("preview_class_add");
		add_class->set_clear_button_enabled(true);
		add_class->connect("text_submitted", callable_mp(this, &UIBuilderDock::_preview_class_submitted).bind(add_class));
		cls_box->add_child(add_class);
	}

	if (selected != 0 && n->tag != "Style" && n->tag != "Template") {
		String current_section;
		VBoxContainer *section_box = nullptr;
		GridContainer *grid = nullptr;
		for (int i = 0; style_fields[i].section != nullptr; i++) {
			const StyleField &f = style_fields[i];
			if (current_section != f.section) {
				current_section = f.section;
				FoldableContainer *fc = memnew(FoldableContainer);
				fc->set_title(TTR(f.section));
				// Sections that have a value stay open.
				bool has_value = false;
				for (int j = i; style_fields[j].section != nullptr && String(style_fields[j].section) == current_section; j++) {
					has_value = has_value || !_get_style(selected, style_fields[j].property).is_empty();
				}
				fc->set_folded(!has_value && current_section != "Layout");
				inspector_box->add_child(fc);
				section_box = memnew(VBoxContainer);
				fc->add_child(section_box);
				grid = memnew(GridContainer);
				grid->set_columns(2);
				grid->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				section_box->add_child(grid);
			}
			Label *label = memnew(Label);
			label->set_text(String(f.property).trim_prefix("-unity-"));
			label->set_tooltip_text(f.property);
			grid->add_child(label);
			const String value = _get_style(selected, f.property);
			if (f.kind == FIELD_ENUM) {
				OptionButton *ob = memnew(OptionButton);
				ob->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				ob->set_clip_text(true);
				ob->add_item(String::utf8("\xE2\x80\x94"));
				int select = 0;
				const Vector<String> options = String(f.options).split(",");
				for (int o = 0; o < options.size(); o++) {
					ob->add_item(options[o]);
					if (options[o] == value) {
						select = o + 1;
					}
				}
				ob->select(select);
				ob->set_name("style_" + String(f.property));
				ob->connect("item_selected", callable_mp(this, &UIBuilderDock::_style_enum_selected).bind(String(f.property), ob));
				grid->add_child(ob);
			} else if (f.kind == FIELD_COLOR) {
				HBoxContainer *row = memnew(HBoxContainer);
				row->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				ColorPickerButton *cp = memnew(ColorPickerButton);
				cp->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				cp->set_edit_alpha(true);
				cp->set_name("style_" + String(f.property));
				Color c;
				if (!value.is_empty() && parse_color(value, c)) {
					cp->set_pick_color(c);
				} else {
					cp->set_pick_color(Color(0, 0, 0, 0));
				}
				cp->connect("popup_closed", callable_mp(this, &UIBuilderDock::_style_color_closed).bind(String(f.property), cp));
				row->add_child(cp);
				Button *clear = memnew(Button);
				clear->set_text("x");
				clear->set_tooltip_text(TTR("Unset"));
				clear->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_style_committed).bind(String(f.property), String()));
				row->add_child(clear);
				grid->add_child(row);
			} else {
				LineEdit *edit = memnew(LineEdit);
				edit->set_h_size_flags(Control::SIZE_EXPAND_FILL);
				edit->set_text(value);
				edit->set_name("style_" + String(f.property));
				edit->connect("text_submitted", callable_mp(this, &UIBuilderDock::_style_text_submitted).bind(String(f.property)));
				edit->connect("focus_exited", callable_mp(this, &UIBuilderDock::_style_text_focus_exited).bind(String(f.property), edit));
				grid->add_child(edit);
			}
		}
	}
}

void UIBuilderDock::_style_enum_selected(int p_index, const String &p_property, OptionButton *p_button) {
	_style_committed(p_property, p_index <= 0 ? String() : p_button->get_item_text(p_index));
}

void UIBuilderDock::_style_color_closed(const String &p_property, ColorPickerButton *p_button) {
	const Color c = p_button->get_pick_color();
	_style_committed(p_property, c.a < 1.0f ? c.to_html(true) : c.to_html(false));
}

void UIBuilderDock::_style_text_submitted(const String &p_text, const String &p_property) {
	_style_committed(p_property, p_text.strip_edges());
}

void UIBuilderDock::_style_text_focus_exited(const String &p_property, LineEdit *p_edit) {
	if (p_edit->get_text().strip_edges() != _get_style(selected, p_property)) {
		_style_committed(p_property, p_edit->get_text().strip_edges());
	}
}

void UIBuilderDock::_style_committed(const String &p_property, const Variant &p_value) {
	if (asset.is_null() || _node(selected) == nullptr) {
		return;
	}
	const String value = p_value;
	if (value == _get_style(selected, p_property)) {
		return;
	}
	_begin_edit();
	_set_style(selected, p_property, value);
	// The control in the inspector keeps its value; only the clear button needs the fields rebuilt.
	_after_edit(false, value.is_empty());
}

void UIBuilderDock::_attribute_committed(const String &p_name, LineEdit *p_edit) {
	if (asset.is_null() || _node(selected) == nullptr || p_edit == nullptr) {
		return;
	}
	const String value = p_edit->get_text().strip_edges();
	if (value == _node(selected)->get_attribute(p_name)) {
		return;
	}
	_begin_edit();
	asset->set_node_attribute(selected, p_name, value);
	_after_edit(true, false);
}

void UIBuilderDock::_attribute_submitted(const String &p_text, const String &p_name, LineEdit *p_edit) {
	_attribute_committed(p_name, p_edit);
}

void UIBuilderDock::_add_attribute_selected(int p_index, OptionButton *p_button) {
	if (p_index <= 0 || asset.is_null() || _node(selected) == nullptr) {
		return;
	}
	const String name = p_button->get_item_text(p_index);
	String value = "Text";
	if (name == "focusable" || name == "enabled" || name == "multiline") {
		value = "true";
	} else if (name == "password" || name == "readonly") {
		value = "false";
	} else if (name == "picking-mode") {
		value = "Ignore";
	} else if (name == "value" || name == "low-value") {
		value = "0";
	} else if (name == "high-value") {
		value = "100";
	} else if (name == "choices") {
		value = "A,B,C";
	} else if (name == "mode") {
		value = "Vertical";
	} else if (name == "orientation") {
		value = "Horizontal";
	}
	_begin_edit();
	asset->set_node_attribute(selected, name, value);
	_after_edit(true, true);
}

void UIBuilderDock::_remove_attribute(const String &p_name) {
	if (asset.is_null() || _node(selected) == nullptr) {
		return;
	}
	_begin_edit();
	asset->set_node_attribute(selected, p_name, String());
	_after_edit(true, true);
}

/* Rules that apply to the selected element */

void UIBuilderDock::_update_rules() {
	rules_label->clear();
	Control *c = _find_control(selected);
	if (c == nullptr) {
		rules_label->append_text("[color=gray]" + TTR("Select an element to see which style rules apply to it.") + "[/color]");
		return;
	}
	const Array rules = StyleEngine::get_matching_rules(c);
	if (rules.is_empty()) {
		rules_label->append_text("[color=gray]" + TTR("No style rule applies to this element.") + "[/color]");
		return;
	}
	// Strongest rule first, as the cascade decides in that order.
	String text;
	for (int i = rules.size() - 1; i >= 0; i--) {
		const Dictionary d = rules[i];
		text += "[b]" + String(d["selector"]).replace("[", "[lb]") + "[/b]  [color=gray]" + String(d["source"]).replace("[", "[lb]") + "[/color]\n";
		const Vector<String> decls = String(d["declarations"]).split(";", false);
		for (const String &decl : decls) {
			text += "    " + decl.strip_edges().replace("[", "[lb]") + "\n";
		}
	}
	rules_label->append_text(text.strip_edges());
}

/* Style sheets */

Vector<String> UIBuilderDock::_attached_sheet_paths() const {
	Vector<String> out;
	if (asset.is_null()) {
		return out;
	}
	const String base_dir = asset_path.get_base_dir();
	for (const VisualTreeAsset::Node &n : asset->get_nodes()) {
		if (n.tag == "Style") {
			const String path = resolve_asset_path(n.get_attribute("src"), base_dir);
			if (!path.is_empty() && !out.has(path)) {
				out.push_back(path);
			}
		}
	}
	return out;
}

String UIBuilderDock::_make_relative(const String &p_path) const {
	if (asset_path.is_empty()) {
		return p_path;
	}
	return asset_path.get_base_dir().path_to_file(p_path);
}

void UIBuilderDock::_add_sheet_path(const String &p_path) {
	if (asset.is_null()) {
		_new_file();
	}
	const String src = _make_relative(p_path);
	for (const VisualTreeAsset::Node &n : asset->get_nodes()) {
		if (n.tag == "Style" && n.get_attribute("src") == src) {
			return;
		}
	}
	_begin_edit();
	// Style elements go first, as Unity's own files have them.
	int position = 0;
	for (int child : asset->get_nodes()[0].children) {
		if (asset->get_nodes()[child].tag == "Style") {
			position++;
		}
	}
	const int index = asset->add_node(0, "Style", position);
	asset->set_node_attribute(index, "src", src);
	current_sheet_path = String();
	uss_picker->clear();
	_after_edit(true, false);
	for (int i = 0; i < uss_picker->get_item_count(); i++) {
		if (String(uss_picker->get_item_metadata(i)) == p_path) {
			uss_picker->select(i);
			_load_sheet_text(p_path);
		}
	}
}

Ref<StyleSheet> UIBuilderDock::_sheet_for_path(const String &p_path) const {
	if (extra_sheets.has(p_path)) {
		return extra_sheets[p_path];
	}
	if (held_sheets.has(p_path)) {
		return held_sheets[p_path];
	}
	if (!ResourceLoader::exists(p_path)) {
		return Ref<StyleSheet>();
	}
	// Keeping the reference alive makes later loads of the same path (by the preview) return this very object,
	// so editing the USS text changes what the preview uses.
	Ref<StyleSheet> sheet = ResourceLoader::load(p_path, "StyleSheet");
	if (sheet.is_valid()) {
		held_sheets[p_path] = sheet;
	}
	return sheet;
}

void UIBuilderDock::_load_sheet_text(const String &p_path) {
	current_sheet_path = p_path;
	sheet_dirty = false;
	uss_edit->set_editable(true);
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	uss_edit->set_text(f.is_valid() ? f->get_as_text() : String());
	const Ref<StyleSheet> sheet = _sheet_for_path(p_path);
	if (sheet.is_valid() && !sheet->get_errors().is_empty()) {
		uss_status->set_text("[color=#ff7070]" + String("\n").join(sheet->get_errors()).replace("[", "[lb]") + "[/color]");
	} else {
		uss_status->set_text(sheet.is_valid() ? vformat(TTR("%d rules."), sheet->get_rule_count()) : TTR("Cannot load this style sheet."));
	}
}

void UIBuilderDock::_uss_picked(int p_index) {
	if (p_index >= 0 && p_index < uss_picker->get_item_count()) {
		_load_sheet_text(uss_picker->get_item_metadata(p_index));
	}
}

void UIBuilderDock::_sheet_selected(int p_index) {
	if (p_index < 0) {
		return;
	}
	const String path = sheet_list->get_item_metadata(p_index);
	for (int i = 0; i < uss_picker->get_item_count(); i++) {
		if (String(uss_picker->get_item_metadata(i)) == path) {
			uss_picker->select(i);
			_load_sheet_text(path);
			center_tabs->set_current_tab(2);
		}
	}
}

// Completion in the USS editor: property names inside a rule, the values of enum properties after a colon, and the
// pseudo-classes after a colon outside a rule.
void UIBuilderDock::_uss_completion_requested() {
	const int line = uss_edit->get_caret_line();
	const String prefix = uss_edit->get_line(line).substr(0, uss_edit->get_caret_column());
	int depth = 0;
	for (int l = 0; l < line; l++) {
		const String text = uss_edit->get_line(l);
		depth += text.count("{") - text.count("}");
	}
	depth += prefix.count("{") - prefix.count("}");
	const Color color = Color(0.7f, 0.85f, 1.0f);
	const int colon = prefix.rfind(":");
	if (depth <= 0) {
		if (colon >= 0) {
			for (const char *pseudo : { "hover", "active", "focus", "checked", "disabled" }) {
				uss_edit->add_code_completion_option(CodeEdit::KIND_CONSTANT, pseudo, pseudo, color);
			}
		}
	} else if (colon < 0 || prefix.rfind(";") > colon) {
		for (const char *const *name = get_known_properties(); *name != nullptr; name++) {
			uss_edit->add_code_completion_option(CodeEdit::KIND_MEMBER, *name, String(*name) + ": ", color);
		}
	} else {
		const String property = prefix.substr(0, colon).strip_edges().get_slice(";", prefix.substr(0, colon).strip_edges().get_slice_count(";") - 1).strip_edges();
		for (int i = 0; style_fields[i].section != nullptr; i++) {
			if (property == style_fields[i].property && style_fields[i].kind == FIELD_ENUM) {
				for (const String &option : String(style_fields[i].options).split(",", false)) {
					uss_edit->add_code_completion_option(CodeEdit::KIND_CONSTANT, option, option + ";", color);
				}
			}
		}
		uss_edit->add_code_completion_option(CodeEdit::KIND_VARIABLE, "var(--", "var(--", color);
	}
	uss_edit->update_code_completion_options(false);
}

void UIBuilderDock::_uss_text_changed() {
	if (current_sheet_path.is_empty() || updating) {
		return;
	}
	sheet_dirty = true;
	uss_status->set_text(TTR("Unsaved changes."));
	uss_timer->start();
}

void UIBuilderDock::_uss_apply() {
	if (current_sheet_path.is_empty()) {
		return;
	}
	const Ref<StyleSheet> sheet = _sheet_for_path(current_sheet_path);
	if (sheet.is_null()) {
		return;
	}
	// The shared sheet is changed in place, so everything that uses it (the preview and open scenes) follows.
	sheet->parse(uss_edit->get_text(), current_sheet_path);
	String status;
	const PackedStringArray errors = sheet->get_errors();
	if (!errors.is_empty()) {
		status = "[color=#ff7070]" + String("\n").join(errors).replace("[", "[lb]") + "[/color]\n";
	}
	status += vformat(TTR("%d rules. Unsaved changes."), sheet->get_rule_count());
	uss_status->set_text(status);
	_rebuild_preview();
	_update_rules();
}

void UIBuilderDock::_uss_save() {
	if (current_sheet_path.is_empty()) {
		return;
	}
	Ref<FileAccess> f = FileAccess::open(current_sheet_path, FileAccess::WRITE);
	if (f.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot write '%s'."), current_sheet_path));
		return;
	}
	f->store_string(uss_edit->get_text());
	f.unref();
	sheet_dirty = false;
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->update_file(current_sheet_path);
	}
	_uss_apply();
	uss_status->set_text(vformat(TTR("Saved %s."), current_sheet_path));
}

void UIBuilderDock::_add_sheet_pressed() {
	dialog_mode = DIALOG_ADD_SHEET;
	file_dialog->set_title(TTR("Add a Style Sheet"));
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	file_dialog->clear_filters();
	file_dialog->add_filter("*.uss", TTR("Style Sheet"));
	file_dialog->popup_file_dialog();
}

void UIBuilderDock::_new_sheet_pressed() {
	dialog_mode = DIALOG_NEW_SHEET;
	file_dialog->set_title(TTR("New Style Sheet"));
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
	file_dialog->clear_filters();
	file_dialog->add_filter("*.uss", TTR("Style Sheet"));
	if (!asset_path.is_empty()) {
		file_dialog->set_current_path(asset_path.get_basename() + ".uss");
	}
	file_dialog->popup_file_dialog();
}

void UIBuilderDock::_remove_sheet_pressed() {
	const PackedInt32Array sel = sheet_list->get_selected_items();
	if (sel.is_empty() || asset.is_null()) {
		return;
	}
	const String path = sheet_list->get_item_metadata(sel[0]);
	const String base_dir = asset_path.get_base_dir();
	for (int i = 0; i < asset->get_node_count(); i++) {
		const VisualTreeAsset::Node &n = asset->get_nodes()[i];
		if (n.tag == "Style" && resolve_asset_path(n.get_attribute("src"), base_dir) == path) {
			_begin_edit();
			asset->remove_node(i);
			if (current_sheet_path == path) {
				current_sheet_path = String();
			}
			selected = 0;
			_after_edit(true, true);
			return;
		}
	}
}

/* UXML source */

void UIBuilderDock::_uxml_apply() {
	if (asset.is_null()) {
		return;
	}
	Ref<VisualTreeAsset> test;
	test.instantiate();
	const Error err = test->parse(uxml_edit->get_text(), asset_path);
	if (err != OK) {
		uxml_status->set_text("[color=#ff7070]" + String("\n").join(test->get_errors()).replace("[", "[lb]") + "[/color]");
		return;
	}
	_begin_edit();
	const int old_count = asset->get_node_count();
	asset->parse(uxml_edit->get_text(), asset_path);
	if (asset->get_node_count() != old_count) {
		preview_classes.clear();
	}
	if (selected >= asset->get_node_count()) {
		selected = 0;
	}
	_after_edit(true, true);
	uxml_status->set_text(TTR("Applied."));
}

/* Element operations */

void UIBuilderDock::_library_activated() {
	TreeItem *item = library->get_selected();
	if (item == nullptr || String(item->get_metadata(0)).is_empty()) {
		return;
	}
	if (asset.is_null()) {
		_new_file();
	}
	_add_element(item->get_metadata(0), _default_parent_for_new(), -1);
}

int UIBuilderDock::_add_element(const String &p_tag, int p_parent, int p_position) {
	ERR_FAIL_COND_V(asset.is_null(), -1);
	_begin_edit();
	const int index = asset->add_node(p_parent, p_tag, p_position);
	if (index < 0) {
		undo_stack.remove_at(undo_stack.size() - 1);
		return -1;
	}
	if (p_tag == "Label" || p_tag == "Button") {
		asset->set_node_attribute(index, "text", p_tag);
	} else if (p_tag == "RepeatButton") {
		asset->set_node_attribute(index, "text", "Repeat");
	} else if (p_tag == "TextField") {
		asset->set_node_attribute(index, "label", "Text Field");
	} else if (p_tag == "IntegerField" || p_tag == "LongField" || p_tag == "FloatField" || p_tag == "DoubleField") {
		asset->set_node_attribute(index, "label", p_tag.replace("Field", ""));
		asset->set_node_attribute(index, "value", "0");
	} else if (p_tag == "Toggle") {
		asset->set_node_attribute(index, "label", "Toggle");
	} else if (p_tag == "RadioButton") {
		asset->set_node_attribute(index, "label", "Option");
	} else if (p_tag == "RadioButtonGroup") {
		asset->set_node_attribute(index, "choices", "A,B,C");
	} else if (p_tag == "EnumField") {
		asset->set_node_attribute(index, "label", "Enum");
		asset->set_node_attribute(index, "choices", "A,B,C");
	} else if (p_tag == "MinMaxSlider") {
		asset->set_node_attribute(index, "label", "Range");
		asset->set_node_attribute(index, "low-limit", "0");
		asset->set_node_attribute(index, "high-limit", "100");
		asset->set_node_attribute(index, "min-value", "20");
		asset->set_node_attribute(index, "max-value", "80");
	} else if (p_tag == "TreeView") {
		asset->set_node_attribute(index, "fixed-item-height", "22");
		asset->set_node_attribute(index, "style", "height: 120px");
	} else if (p_tag == "Foldout") {
		asset->set_node_attribute(index, "text", "Foldout");
	} else if (p_tag == "Slider" || p_tag == "SliderInt") {
		asset->set_node_attribute(index, "low-value", "0");
		asset->set_node_attribute(index, "high-value", "100");
	} else if (p_tag == "DropdownField") {
		asset->set_node_attribute(index, "choices", "A,B,C");
	} else if (p_tag == "Tab") {
		asset->set_node_attribute(index, "label", "Tab");
	} else if (p_tag == "ListView") {
		asset->set_node_attribute(index, "fixed-item-height", "22");
		asset->set_node_attribute(index, "style", "height: 120px");
	}
	selected = index;
	_after_edit(true, true);
	_select(index);
	return index;
}

void UIBuilderDock::_delete_selected() {
	if (asset.is_null() || selected <= 0 || selected >= asset->get_node_count()) {
		return;
	}
	const int parent = asset->get_nodes()[selected].parent;
	// Indices after the removed subtree move down; the parent stays selected afterwards.
	int new_parent = parent;
	for (int i = 0; i < parent; i++) {
		if (asset->is_in_subtree(i, selected)) {
			new_parent--;
		}
	}
	_begin_edit();
	{
		// Keep the preview classes of the elements that stay; their numbers move down.
		HashMap<int, PreviewClasses> kept;
		for (const KeyValue<int, PreviewClasses> &kv : preview_classes) {
			if (asset->is_in_subtree(kv.key, selected)) {
				continue;
			}
			int shift = 0;
			for (int i = 0; i < kv.key; i++) {
				if (asset->is_in_subtree(i, selected)) {
					shift++;
				}
			}
			kept[kv.key - shift] = kv.value;
		}
		preview_classes = kept;
	}
	asset->remove_node(selected);
	selected = new_parent;
	_after_edit(true, true);
}

void UIBuilderDock::_duplicate_selected() {
	if (asset.is_null() || selected <= 0) {
		return;
	}
	_begin_edit();
	const int copy = asset->duplicate_node(selected);
	if (copy >= 0) {
		selected = copy;
	}
	_after_edit(true, true);
}

void UIBuilderDock::_move_selected(int p_direction) {
	if (asset.is_null() || selected <= 0) {
		return;
	}
	const int parent = asset->get_nodes()[selected].parent;
	const Vector<int> &siblings = asset->get_nodes()[parent].children;
	const int pos = siblings.find(selected);
	const int target = pos + p_direction;
	if (target < 0 || target >= siblings.size()) {
		return;
	}
	_begin_edit();
	// move_node inserts before the given position, counted before the node is taken out.
	asset->move_node(selected, parent, p_direction > 0 ? pos + 2 : pos - 1);
	_after_edit(true, true);
}

/* Files */

void UIBuilderDock::_new_file() {
	asset.instantiate();
	asset->parse("<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<ui:UXML xmlns:ui=\"UnityEngine.UIElements\" xmlns:uie=\"UnityEditor.UIElements\">\n</ui:UXML>\n", String());
	asset_path = String();
	preview_classes.clear();
	undo_stack.clear();
	redo_stack.clear();
	preview_classes.clear();
	extra_sheets.clear();
	held_sheets.clear();
	current_sheet_path = String();
	selected = 0;
	hovered = -1;
	_mark_dirty(false);
	_refresh_all();
	make_visible();
}

Error UIBuilderDock::open_asset(const String &p_path) {
	if (!FileAccess::exists(p_path)) {
		return ERR_FILE_NOT_FOUND;
	}
	Ref<VisualTreeAsset> loaded = ResourceLoader::load(p_path, "VisualTreeAsset", ResourceFormatLoader::CACHE_MODE_IGNORE);
	if (loaded.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot open '%s' as UXML. Check the file for errors."), p_path));
		return ERR_PARSE_ERROR;
	}
	asset = loaded;
	asset_path = p_path;
	undo_stack.clear();
	redo_stack.clear();
	extra_sheets.clear();
	held_sheets.clear();
	current_sheet_path = String();
	selected = 0;
	hovered = -1;
	dirty = false;
	_refresh_all();
	center_tabs->set_current_tab(0);
	make_visible();
	return OK;
}

void UIBuilderDock::open_stylesheet(const String &p_path) {
	const Ref<StyleSheet> sheet = ResourceLoader::load(p_path, "StyleSheet");
	if (sheet.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot open '%s' as a style sheet."), p_path));
		return;
	}
	if (!_attached_sheet_paths().has(p_path)) {
		extra_sheets[p_path] = sheet;
	}
	current_sheet_path = String();
	_rebuild_sheets();
	for (int i = 0; i < uss_picker->get_item_count(); i++) {
		if (String(uss_picker->get_item_metadata(i)) == p_path) {
			uss_picker->select(i);
		}
	}
	_load_sheet_text(p_path);
	center_tabs->set_current_tab(2);
	make_visible();
}

void UIBuilderDock::_open_file() {
	dialog_mode = DIALOG_OPEN;
	file_dialog->set_title(TTR("Open UXML or USS"));
	file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_OPEN_FILE);
	file_dialog->clear_filters();
	file_dialog->add_filter("*.uxml,*.uss", TTR("UI Toolkit files"));
	file_dialog->popup_file_dialog();
}

void UIBuilderDock::_save() {
	save();
}

Error UIBuilderDock::save() {
	if (asset.is_null()) {
		return ERR_UNCONFIGURED;
	}
	if (asset_path.is_empty()) {
		dialog_mode = DIALOG_NEW;
		file_dialog->set_title(TTR("Save UXML"));
		file_dialog->set_file_mode(EditorFileDialog::FILE_MODE_SAVE_FILE);
		file_dialog->clear_filters();
		file_dialog->add_filter("*.uxml", TTR("UXML"));
		file_dialog->popup_file_dialog();
		return ERR_FILE_MISSING_DEPENDENCIES;
	}
	Ref<FileAccess> f = FileAccess::open(asset_path, FileAccess::WRITE);
	if (f.is_null()) {
		EditorNode::get_singleton()->show_warning(vformat(TTR("Cannot write '%s'."), asset_path));
		return ERR_CANT_CREATE;
	}
	f->store_string(asset->serialize());
	f.unref();
	if (EditorFileSystem::get_singleton()) {
		EditorFileSystem::get_singleton()->update_file(asset_path);
	}
	if (sheet_dirty) {
		_uss_save();
	}
	_mark_dirty(false);
	return OK;
}

void UIBuilderDock::_dialog_file_selected(const String &p_path) {
	switch (dialog_mode) {
		case DIALOG_OPEN: {
			if (p_path.get_extension().to_lower() == "uss") {
				open_stylesheet(p_path);
			} else {
				open_asset(p_path);
			}
		} break;
		case DIALOG_NEW: {
			String path = p_path;
			if (path.get_extension().is_empty()) {
				path += ".uxml";
			}
			// Style sheet paths are stored relative to the file, so they are made again for the new place.
			Vector<int> style_nodes;
			Vector<String> style_paths;
			for (int i = 0; i < asset->get_node_count(); i++) {
				const VisualTreeAsset::Node &n = asset->get_nodes()[i];
				if (n.tag == "Style") {
					style_nodes.push_back(i);
					style_paths.push_back(resolve_asset_path(n.get_attribute("src"), asset_path.get_base_dir()));
				}
			}
			asset_path = path;
			for (int i = 0; i < style_nodes.size(); i++) {
				if (!style_paths[i].is_empty()) {
					asset->set_node_attribute(style_nodes[i], "src", _make_relative(style_paths[i]));
				}
			}
			save();
			_refresh_all();
		} break;
		case DIALOG_ADD_SHEET: {
			_add_sheet_path(p_path);
		} break;
		case DIALOG_NEW_SHEET: {
			String path = p_path;
			if (path.get_extension().is_empty()) {
				path += ".uss";
			}
			if (!FileAccess::exists(path)) {
				Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
				if (f.is_valid()) {
					f->store_string("/* Style sheet */\n\n");
				}
			}
			if (EditorFileSystem::get_singleton()) {
				EditorFileSystem::get_singleton()->update_file(path);
			}
			_add_sheet_path(path);
		} break;
	}
}

/* Public API for scripts and tests */

int UIBuilderDock::add_element(const String &p_tag, int p_parent) {
	if (asset.is_null()) {
		_new_file();
	}
	return _add_element(p_tag, p_parent < 0 ? _default_parent_for_new() : p_parent, -1);
}

void UIBuilderDock::set_style_property(int p_node, const String &p_property, const String &p_value) {
	ERR_FAIL_COND(asset.is_null());
	ERR_FAIL_INDEX(p_node, asset->get_node_count());
	_begin_edit();
	_set_style(p_node, p_property, p_value);
	_after_edit(false, true);
}

void UIBuilderDock::set_attribute(int p_node, const String &p_name, const String &p_value) {
	ERR_FAIL_COND(asset.is_null());
	ERR_FAIL_INDEX(p_node, asset->get_node_count());
	_begin_edit();
	asset->set_node_attribute(p_node, p_name, p_value);
	_after_edit(true, true);
}

String UIBuilderDock::get_uxml_text() const {
	return asset.is_null() ? String() : asset->serialize();
}

void UIBuilderDock::show_tab(int p_tab) {
	center_tabs->set_current_tab(CLAMP(p_tab, 0, center_tabs->get_tab_count() - 1));
}

/* Drag and drop */

Variant UIBuilderDock::_hierarchy_drag(const Point2 &p_position, Control *p_from) {
	// The tree clears its drop mode when a drag ends, so it is set again at the start of every drag.
	hierarchy->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
	TreeItem *item = hierarchy->get_item_at_position(p_position);
	if (item == nullptr || int(item->get_metadata(0)) == 0) {
		return Variant();
	}
	Label *preview = memnew(Label);
	preview->set_text(item->get_text(0));
	p_from->set_drag_preview(preview);
	Dictionary d;
	d["type"] = "uitk_node";
	d["node"] = int(item->get_metadata(0));
	return d;
}

bool UIBuilderDock::_resolve_drop(const Point2 &p_position, int &r_parent, int &r_position) const {
	TreeItem *item = hierarchy->get_item_at_position(p_position);
	if (item == nullptr || _node(item->get_metadata(0)) == nullptr) {
		return false;
	}
	const int section = hierarchy->get_drop_section_at_position(p_position);
	if (section < -1 || section > 2) {
		return false;
	}
	const int target = item->get_metadata(0);
	const bool container = _is_container(_node(target)->tag);
	r_position = -1;
	if (target == 0) {
		r_parent = 0;
		r_position = section == 2 ? 0 : -1;
	} else if (container && section == 0) {
		r_parent = target;
	} else if (container && section == 2) {
		r_parent = target;
		r_position = 0;
	} else {
		// Next to the item, in its parent.
		r_parent = _node(target)->parent;
		const int at = _node(r_parent)->children.find(target);
		r_position = section < 0 ? at : at + 1;
	}
	return true;
}

bool UIBuilderDock::_hierarchy_can_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) const {
	if (asset.is_null() || p_data.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary d = p_data;
	const String type = d.get("type", "");
	if (type != "uitk_node" && type != "uitk_library") {
		return false;
	}
	int parent = 0, position = -1;
	if (!_resolve_drop(p_position, parent, position)) {
		return false;
	}
	if (type == "uitk_node") {
		const int moved = d["node"];
		return moved > 0 && moved < asset->get_node_count() && !asset->is_in_subtree(parent, moved);
	}
	return true;
}

void UIBuilderDock::_hierarchy_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) {
	const Dictionary d = p_data;
	int parent = 0, position = -1;
	if (!_resolve_drop(p_position, parent, position)) {
		return;
	}
	if (String(d["type"]) == "uitk_node") {
		const int moved = d["node"];
		_begin_edit();
		asset->move_node(moved, parent, position);
		selected = moved;
		_after_edit(true, true);
	} else {
		_add_element(d["tag"], parent, position);
	}
}

Variant UIBuilderDock::_library_drag(const Point2 &p_position, Control *p_from) {
	hierarchy->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
	TreeItem *item = library->get_item_at_position(p_position);
	if (item == nullptr || String(item->get_metadata(0)).is_empty()) {
		return Variant();
	}
	Label *preview = memnew(Label);
	preview->set_text(item->get_text(0));
	p_from->set_drag_preview(preview);
	Dictionary d;
	d["type"] = "uitk_library";
	d["tag"] = String(item->get_metadata(0));
	return d;
}

bool UIBuilderDock::_viewport_can_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) const {
	if (asset.is_null() || p_data.get_type() != Variant::DICTIONARY) {
		return false;
	}
	const Dictionary d = p_data;
	return String(d.get("type", "")) == "uitk_library";
}

void UIBuilderDock::_viewport_drop(const Point2 &p_position, const Variant &p_data, Control *p_from) {
	const Dictionary d = p_data;
	int target = _pick(p_position);
	if (target < 0) {
		target = 0;
	}
	int parent = target;
	if (!_is_container(_node(target)->tag)) {
		parent = _node(target)->parent >= 0 ? _node(target)->parent : 0;
	}
	_add_element(d["tag"], parent, -1);
}

/* Window */

void UIBuilderDock::shortcut_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> k = p_event;
	if (k.is_null() || !k->is_pressed() || k->is_echo() || !is_visible_in_tree()) {
		return;
	}
	Control *focus = get_viewport() ? get_viewport()->gui_get_focus_owner() : nullptr;
	const bool in_text = Object::cast_to<LineEdit>(focus) || Object::cast_to<TextEdit>(focus);
	const bool ours = focus != nullptr && (is_ancestor_of(focus) || focus == this);
	if (!ours) {
		return;
	}
	bool handled = true;
	if (k->is_command_or_control_pressed() && k->get_keycode() == Key::S) {
		save();
	} else if (!in_text && k->is_command_or_control_pressed() && k->get_keycode() == Key::Z && !k->is_shift_pressed()) {
		_undo();
	} else if (!in_text && k->is_command_or_control_pressed() && (k->get_keycode() == Key::Y || (k->get_keycode() == Key::Z && k->is_shift_pressed()))) {
		_redo();
	} else if (!in_text && k->is_command_or_control_pressed() && k->get_keycode() == Key::D) {
		_duplicate_selected();
	} else if (!in_text && k->get_keycode() == Key::KEY_DELETE) {
		_delete_selected();
	} else {
		handled = false;
	}
	if (handled) {
		get_viewport()->set_input_as_handled();
	}
}

void UIBuilderDock::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_VISIBILITY_CHANGED: {
			set_process(is_visible_in_tree());
		} break;
		case NOTIFICATION_PROCESS: {
			// The preview is laid out after it is rebuilt, so the selection frame follows a frame later.
			_update_overlay();
		} break;
		case NOTIFICATION_THEME_CHANGED: {
			new_button->set_button_icon(get_editor_theme_icon(SNAME("New")));
			open_button->set_button_icon(get_editor_theme_icon(SNAME("Load")));
			save_button->set_button_icon(get_editor_theme_icon(SNAME("Save")));
			undo_button->set_button_icon(get_editor_theme_icon(SNAME("UndoRedo")));
			redo_button->set_button_icon(get_editor_theme_icon(SNAME("Redo")));
			sheet_add_button->set_button_icon(get_editor_theme_icon(SNAME("Load")));
			sheet_new_button->set_button_icon(get_editor_theme_icon(SNAME("New")));
			sheet_remove_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
			duplicate_button->set_button_icon(get_editor_theme_icon(SNAME("Duplicate")));
			delete_button->set_button_icon(get_editor_theme_icon(SNAME("Remove")));
			up_button->set_button_icon(get_editor_theme_icon(SNAME("MoveUp")));
			down_button->set_button_icon(get_editor_theme_icon(SNAME("MoveDown")));
			uss_save_button->set_button_icon(get_editor_theme_icon(SNAME("Save")));

			const Ref<Font> code_font = get_theme_font(SNAME("source"), EditorStringName(EditorFonts));
			const int code_size = get_theme_font_size(SNAME("source_size"), EditorStringName(EditorFonts));
			for (CodeEdit *edit : { uxml_edit, uss_edit }) {
				edit->add_theme_font_override(SceneStringName(font), code_font);
				edit->add_theme_font_size_override(SceneStringName(font_size), code_size);
			}
			const Color comment = EDITOR_GET("text_editor/theme/highlighting/comment_color");
			const Color string_color = EDITOR_GET("text_editor/theme/highlighting/string_color");
			const Color symbol = EDITOR_GET("text_editor/theme/highlighting/symbol_color");
			const Color keyword = EDITOR_GET("text_editor/theme/highlighting/keyword_color");
			Ref<CodeHighlighter> xml_hl;
			xml_hl.instantiate();
			xml_hl->add_color_region("<!--", "-->", comment, false);
			xml_hl->add_color_region("\"", "\"", string_color, false);
			xml_hl->set_symbol_color(symbol);
			xml_hl->set_number_color(keyword);
			uxml_edit->set_syntax_highlighter(xml_hl);
			Ref<CodeHighlighter> uss_hl;
			uss_hl.instantiate();
			uss_hl->add_color_region("/*", "*/", comment, false);
			uss_hl->add_color_region("\"", "\"", string_color, false);
			uss_hl->set_symbol_color(symbol);
			uss_hl->set_number_color(keyword);
			uss_edit->set_syntax_highlighter(uss_hl);

			// Tree icons of the library.
			for (TreeItem *item = library->get_root() ? library->get_root()->get_first_child() : nullptr; item != nullptr; item = item->get_next()) {
				for (TreeItem *child = item->get_first_child(); child != nullptr; child = child->get_next()) {
					child->set_icon(0, get_editor_theme_icon(_icon_for_tag(child->get_metadata(0))));
				}
			}
			_rebuild_hierarchy();
		} break;
	}
}

void UIBuilderDock::_bind_methods() {
	ClassDB::bind_method(D_METHOD("open_asset", "path"), &UIBuilderDock::open_asset);
	ClassDB::bind_method(D_METHOD("open_stylesheet", "path"), &UIBuilderDock::open_stylesheet);
	ClassDB::bind_method(D_METHOD("add_element", "tag", "parent"), &UIBuilderDock::add_element, DEFVAL(-1));
	ClassDB::bind_method(D_METHOD("select_node", "node"), &UIBuilderDock::select_node);
	ClassDB::bind_method(D_METHOD("set_preview_class", "node", "class_name", "active"), &UIBuilderDock::set_preview_class);
	ClassDB::bind_method(D_METHOD("is_preview_class_active", "node", "class_name"), &UIBuilderDock::is_preview_class_active);
	ClassDB::bind_method(D_METHOD("reset_preview_classes"), &UIBuilderDock::reset_preview_classes);
	ClassDB::bind_method(D_METHOD("has_preview_classes"), &UIBuilderDock::has_preview_classes);
	ClassDB::bind_method(D_METHOD("get_selected_node"), &UIBuilderDock::get_selected_node);
	ClassDB::bind_method(D_METHOD("set_style_property", "node", "property", "value"), &UIBuilderDock::set_style_property);
	ClassDB::bind_method(D_METHOD("set_attribute", "node", "name", "value"), &UIBuilderDock::set_attribute);
	ClassDB::bind_method(D_METHOD("get_uxml_text"), &UIBuilderDock::get_uxml_text);
	ClassDB::bind_method(D_METHOD("is_dirty"), &UIBuilderDock::is_dirty);
	ClassDB::bind_method(D_METHOD("save"), &UIBuilderDock::save);
	ClassDB::bind_method(D_METHOD("show_tab", "tab"), &UIBuilderDock::show_tab);
	ClassDB::bind_method(D_METHOD("undo"), &UIBuilderDock::_undo);
	ClassDB::bind_method(D_METHOD("redo"), &UIBuilderDock::_redo);
	ClassDB::bind_method(D_METHOD("new_file"), &UIBuilderDock::_new_file);
	ClassDB::bind_method(D_METHOD("delete_selected"), &UIBuilderDock::_delete_selected);
	ClassDB::bind_method(D_METHOD("duplicate_selected"), &UIBuilderDock::_duplicate_selected);
	ClassDB::bind_method(D_METHOD("float_window"), &UIBuilderDock::float_window);
	ClassDB::bind_method(D_METHOD("get_preview_image"), &UIBuilderDock::get_preview_image);
}

void UIBuilderDock::float_window() {
	make_floating();
}

Ref<Image> UIBuilderDock::get_preview_image() const {
	return viewport->get_texture()->get_image();
}

static Button *_make_tool_button(const String &p_tooltip, const String &p_text = String()) {
	Button *b = memnew(Button);
	b->set_text(p_text);
	b->set_tooltip_text(p_tooltip);
	b->set_theme_type_variation("FlatButton");
	return b;
}

static Label *_make_header(const String &p_text) {
	Label *l = memnew(Label);
	l->set_text(p_text);
	l->set_theme_type_variation("HeaderSmall");
	return l;
}

UIBuilderDock::UIBuilderDock() {
	set_name(TTRC("UI Builder"));
	set_icon_name("Control");
	set_default_slot(EditorDock::DOCK_SLOT_BOTTOM);
	set_available_layouts(EditorDock::DOCK_LAYOUT_VERTICAL | EditorDock::DOCK_LAYOUT_HORIZONTAL | EditorDock::DOCK_LAYOUT_FLOATING);
	set_global(false);
	set_transient(true);
	set_process_shortcut_input(true);
	set_custom_minimum_size(Size2(0, 360) * EDSCALE);

	VBoxContainer *root = memnew(VBoxContainer);
	add_child(root);

	// Toolbar.
	HBoxContainer *bar = memnew(HBoxContainer);
	root->add_child(bar);
	new_button = _make_tool_button(TTR("New UXML file"));
	new_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_new_file));
	bar->add_child(new_button);
	open_button = _make_tool_button(TTR("Open a UXML or USS file"));
	open_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_open_file));
	bar->add_child(open_button);
	save_button = _make_tool_button(TTR("Save (Ctrl+S)"), TTR("Save"));
	save_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_save));
	bar->add_child(save_button);
	bar->add_child(memnew(VSeparator));
	undo_button = _make_tool_button(TTR("Undo (Ctrl+Z)"));
	undo_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_undo));
	bar->add_child(undo_button);
	redo_button = _make_tool_button(TTR("Redo (Ctrl+Y)"));
	redo_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_redo));
	bar->add_child(redo_button);
	bar->add_child(memnew(VSeparator));
	title_label = memnew(Label);
	title_label->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	title_label->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	bar->add_child(title_label);

	HSplitContainer *outer = memnew(HSplitContainer);
	outer->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	root->add_child(outer);

	// Left column.
	VSplitContainer *left = memnew(VSplitContainer);
	left->set_custom_minimum_size(Size2(260, 0) * EDSCALE);
	outer->add_child(left);

	VBoxContainer *sheets_box = memnew(VBoxContainer);
	left->add_child(sheets_box);
	HBoxContainer *sheets_bar = memnew(HBoxContainer);
	sheets_box->add_child(sheets_bar);
	Label *sheets_title = _make_header(TTR("StyleSheets"));
	sheets_title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	sheets_bar->add_child(sheets_title);
	sheet_add_button = _make_tool_button(TTR("Add an existing style sheet"));
	sheet_add_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_add_sheet_pressed));
	sheets_bar->add_child(sheet_add_button);
	sheet_new_button = _make_tool_button(TTR("Create a new style sheet"));
	sheet_new_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_new_sheet_pressed));
	sheets_bar->add_child(sheet_new_button);
	sheet_remove_button = _make_tool_button(TTR("Remove the selected style sheet from this UXML file"));
	sheet_remove_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_remove_sheet_pressed));
	sheets_bar->add_child(sheet_remove_button);
	sheet_list = memnew(ItemList);
	sheet_list->set_custom_minimum_size(Size2(0, 60) * EDSCALE);
	sheet_list->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	sheet_list->connect("item_selected", callable_mp(this, &UIBuilderDock::_sheet_selected));
	sheets_box->add_child(sheet_list);

	VSplitContainer *left_lower = memnew(VSplitContainer);
	left_lower->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	left_lower->set_split_offset(-60 * EDSCALE);
	left->add_child(left_lower);

	VBoxContainer *hierarchy_box = memnew(VBoxContainer);
	hierarchy_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	left_lower->add_child(hierarchy_box);
	HBoxContainer *hierarchy_bar = memnew(HBoxContainer);
	hierarchy_box->add_child(hierarchy_bar);
	Label *hierarchy_title = _make_header(TTR("Hierarchy"));
	hierarchy_title->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	hierarchy_bar->add_child(hierarchy_title);
	up_button = _make_tool_button(TTR("Move up"));
	up_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_move_selected).bind(-1));
	hierarchy_bar->add_child(up_button);
	down_button = _make_tool_button(TTR("Move down"));
	down_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_move_selected).bind(1));
	hierarchy_bar->add_child(down_button);
	duplicate_button = _make_tool_button(TTR("Duplicate (Ctrl+D)"));
	duplicate_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_duplicate_selected));
	hierarchy_bar->add_child(duplicate_button);
	delete_button = _make_tool_button(TTR("Delete (Delete)"));
	delete_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_delete_selected));
	hierarchy_bar->add_child(delete_button);
	hierarchy = memnew(Tree);
	hierarchy->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	hierarchy->set_hide_root(false);
	hierarchy->set_select_mode(Tree::SELECT_SINGLE);
	hierarchy->set_drop_mode_flags(Tree::DROP_MODE_INBETWEEN | Tree::DROP_MODE_ON_ITEM);
	hierarchy->connect("cell_selected", callable_mp(this, &UIBuilderDock::_hierarchy_selected));
	hierarchy->set_drag_forwarding(callable_mp(this, &UIBuilderDock::_hierarchy_drag).bind(hierarchy), callable_mp(this, &UIBuilderDock::_hierarchy_can_drop).bind(hierarchy), callable_mp(this, &UIBuilderDock::_hierarchy_drop).bind(hierarchy));
	hierarchy_box->add_child(hierarchy);

	VBoxContainer *library_box = memnew(VBoxContainer);
	library_box->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	left_lower->add_child(library_box);
	library_box->add_child(_make_header(TTR("Library")));
	library = memnew(Tree);
	library->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	library->set_hide_root(true);
	library->set_select_mode(Tree::SELECT_SINGLE);
	library->set_tooltip_text(TTR("Double-click or drag an entry to add it."));
	library->connect("item_activated", callable_mp(this, &UIBuilderDock::_library_activated));
	library->set_drag_forwarding(callable_mp(this, &UIBuilderDock::_library_drag).bind(library), Callable(), Callable());
	library_box->add_child(library);
	{
		TreeItem *lroot = library->create_item();
		TreeItem *containers = library->create_item(lroot);
		containers->set_text(0, TTR("Containers"));
		containers->set_metadata(0, String());
		containers->set_selectable(0, false);
		for (int i = 0; LIBRARY_CONTAINERS[i] != nullptr; i++) {
			TreeItem *item = library->create_item(containers);
			item->set_text(0, LIBRARY_CONTAINERS[i]);
			item->set_metadata(0, String(LIBRARY_CONTAINERS[i]));
		}
		TreeItem *controls = library->create_item(lroot);
		controls->set_text(0, TTR("Controls"));
		controls->set_metadata(0, String());
		controls->set_selectable(0, false);
		for (int i = 0; LIBRARY_CONTROLS[i] != nullptr; i++) {
			TreeItem *item = library->create_item(controls);
			item->set_text(0, LIBRARY_CONTROLS[i]);
			item->set_metadata(0, String(LIBRARY_CONTROLS[i]));
		}
	}

	HSplitContainer *inner = memnew(HSplitContainer);
	inner->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	outer->add_child(inner);

	// Center tabs.
	center_tabs = memnew(TabContainer);
	center_tabs->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	center_tabs->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	inner->add_child(center_tabs);

	VBoxContainer *viewport_tab = memnew(VBoxContainer);
	center_tabs->add_child(viewport_tab);
	center_tabs->set_tab_title(0, TTR("Viewport"));
	HBoxContainer *view_bar = memnew(HBoxContainer);
	viewport_tab->add_child(view_bar);
	view_bar->add_child(memnew(Label(TTR("Preview size"))));
	size_option = memnew(OptionButton);
	for (int i = 0; i < 5; i++) {
		size_option->add_item(PREVIEW_SIZE_NAMES[i]);
	}
	size_option->select(1);
	size_option->connect("item_selected", callable_mp(this, &UIBuilderDock::_apply_zoom_and_size).unbind(1));
	view_bar->add_child(size_option);
	view_bar->add_child(memnew(Label(TTR("Zoom"))));
	zoom_option = memnew(OptionButton);
	zoom_option->add_item(TTR("Fit"));
	for (int i = 0; i < 6; i++) {
		zoom_option->add_item(vformat("%d%%", int(ZOOM_VALUES[i] * 100)));
	}
	zoom_option->select(0);
	zoom_option->connect("item_selected", callable_mp(this, &UIBuilderDock::_apply_zoom_and_size).unbind(1));
	view_bar->add_child(zoom_option);
	reset_classes_button = memnew(Button);
	reset_classes_button->set_text(TTR("Reset preview classes"));
	reset_classes_button->set_tooltip_text(TTR("Undo every class switched on or off in the preview. The file is not affected."));
	reset_classes_button->set_disabled(true);
	reset_classes_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_reset_preview_classes));
	view_bar->add_child(reset_classes_button);
	Label *view_hint = memnew(Label);
	view_hint->set_text(TTR("Click to select. The preview is not interactive while you edit."));
	view_hint->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	view_hint->set_horizontal_alignment(HORIZONTAL_ALIGNMENT_RIGHT);
	view_hint->set_text_overrun_behavior(TextServer::OVERRUN_TRIM_ELLIPSIS);
	view_hint->set_clip_text(true);
	view_hint->set_modulate(Color(1, 1, 1, 0.6));
	view_bar->add_child(view_hint);

	view_scroll = memnew(ScrollContainer);
	view_scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	view_scroll->connect(SceneStringName(resized), callable_mp(this, &UIBuilderDock::_apply_zoom_and_size));
	viewport_tab->add_child(view_scroll);
	CenterContainer *view_center = memnew(CenterContainer);
	view_center->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	view_center->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	view_scroll->add_child(view_center);

	viewport = memnew(SubViewport);
	viewport->set_disable_input(true);
	viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	viewport->set_size(Vector2i(1280, 720));
	add_child(viewport);
	ColorRect *canvas_bg = memnew(ColorRect);
	canvas_bg->set_color(Color(0.17f, 0.18f, 0.2f));
	canvas_bg->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	viewport->add_child(canvas_bg);
	document = memnew(UIDocument);
	document->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	viewport->add_child(document);

	view = memnew(TextureRect);
	view->set_texture(viewport->get_texture());
	view->set_expand_mode(TextureRect::EXPAND_IGNORE_SIZE);
	view->set_stretch_mode(TextureRect::STRETCH_SCALE);
	view->set_mouse_filter(Control::MOUSE_FILTER_IGNORE);
	view_center->add_child(view);
	overlay = memnew(UIBuilderOverlay);
	overlay->set_anchors_and_offsets_preset(Control::PRESET_FULL_RECT);
	overlay->set_mouse_filter(Control::MOUSE_FILTER_STOP);
	overlay->connect("clicked", callable_mp(this, &UIBuilderDock::_viewport_clicked));
	overlay->connect("hovered", callable_mp(this, &UIBuilderDock::_viewport_hovered));
	overlay->set_drag_forwarding(Callable(), callable_mp(this, &UIBuilderDock::_viewport_can_drop).bind(overlay), callable_mp(this, &UIBuilderDock::_viewport_drop).bind(overlay));
	view->add_child(overlay);

	VBoxContainer *uxml_tab = memnew(VBoxContainer);
	center_tabs->add_child(uxml_tab);
	center_tabs->set_tab_title(1, TTR("UXML"));
	uxml_edit = memnew(CodeEdit);
	uxml_edit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	uxml_edit->set_draw_line_numbers(true);
	uxml_edit->set_line_folding_enabled(false);
	uxml_edit->set_auto_brace_completion_enabled(false);
	uxml_tab->add_child(uxml_edit);
	HBoxContainer *uxml_bar = memnew(HBoxContainer);
	uxml_tab->add_child(uxml_bar);
	Button *uxml_apply = memnew(Button(TTR("Apply")));
	uxml_apply->set_tooltip_text(TTR("Read the text again and update the preview and the hierarchy."));
	uxml_apply->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_uxml_apply));
	uxml_bar->add_child(uxml_apply);
	uxml_status = memnew(RichTextLabel);
	uxml_status->set_use_bbcode(true);
	uxml_status->set_fit_content(true);
	uxml_status->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	uxml_bar->add_child(uxml_status);

	VBoxContainer *uss_tab = memnew(VBoxContainer);
	center_tabs->add_child(uss_tab);
	center_tabs->set_tab_title(2, TTR("USS"));
	HBoxContainer *uss_bar = memnew(HBoxContainer);
	uss_tab->add_child(uss_bar);
	uss_picker = memnew(OptionButton);
	uss_picker->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	uss_picker->set_clip_text(true);
	uss_picker->connect("item_selected", callable_mp(this, &UIBuilderDock::_uss_picked));
	uss_bar->add_child(uss_picker);
	uss_save_button = memnew(Button(TTR("Save USS")));
	uss_save_button->connect(SceneStringName(pressed), callable_mp(this, &UIBuilderDock::_uss_save));
	uss_bar->add_child(uss_save_button);
	uss_edit = memnew(CodeEdit);
	uss_edit->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	uss_edit->set_draw_line_numbers(true);
	uss_edit->set_line_folding_enabled(false);
	uss_edit->connect("text_changed", callable_mp(this, &UIBuilderDock::_uss_text_changed));
	uss_edit->set_code_completion_enabled(true);
	uss_edit->set_code_completion_prefixes({ "-", ":" });
	uss_edit->connect("code_completion_requested", callable_mp(this, &UIBuilderDock::_uss_completion_requested));
	uss_tab->add_child(uss_edit);
	uss_status = memnew(RichTextLabel);
	uss_status->set_use_bbcode(true);
	uss_status->set_fit_content(true);
	uss_status->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	uss_tab->add_child(uss_status);
	uss_timer = memnew(Timer);
	uss_timer->set_one_shot(true);
	uss_timer->set_wait_time(0.4);
	uss_timer->connect("timeout", callable_mp(this, &UIBuilderDock::_uss_apply));
	add_child(uss_timer);

	// Right column.
	VSplitContainer *right = memnew(VSplitContainer);
	right->set_custom_minimum_size(Size2(300, 0) * EDSCALE);
	right->set_split_offset(-80 * EDSCALE);
	inner->add_child(right);
	VBoxContainer *inspector_column = memnew(VBoxContainer);
	inspector_column->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	right->add_child(inspector_column);
	inspector_column->add_child(_make_header(TTR("Inspector")));
	ScrollContainer *inspector_scroll = memnew(ScrollContainer);
	inspector_scroll->set_horizontal_scroll_mode(ScrollContainer::SCROLL_MODE_DISABLED);
	inspector_scroll->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	inspector_column->add_child(inspector_scroll);
	inspector_box = memnew(VBoxContainer);
	inspector_box->set_h_size_flags(Control::SIZE_EXPAND_FILL);
	inspector_scroll->add_child(inspector_box);

	VBoxContainer *rules_column = memnew(VBoxContainer);
	rules_column->set_custom_minimum_size(Size2(0, 90) * EDSCALE);
	right->add_child(rules_column);
	rules_column->add_child(_make_header(TTR("Matching Rules")));
	rules_label = memnew(RichTextLabel);
	rules_label->set_use_bbcode(true);
	rules_label->set_selection_enabled(true);
	rules_label->set_v_size_flags(Control::SIZE_EXPAND_FILL);
	rules_column->add_child(rules_label);

	file_dialog = memnew(EditorFileDialog);
	file_dialog->set_access(EditorFileDialog::ACCESS_RESOURCES);
	file_dialog->connect("file_selected", callable_mp(this, &UIBuilderDock::_dialog_file_selected));
	EditorNode::get_singleton()->get_gui_base()->add_child(file_dialog);

	_update_title();
	_rebuild_inspector();
	_update_rules();
	_apply_zoom_and_size();
	undo_button->set_disabled(true);
	redo_button->set_disabled(true);
	uss_edit->set_editable(false);
	uss_status->set_text(TTR("Open a UXML file to see its style sheets here."));
}

/* Plugin */

void UIBuilderPlugin::register_classes() {
	GDREGISTER_ABSTRACT_CLASS(UIBuilderOverlay);
	GDREGISTER_ABSTRACT_CLASS(UIBuilderDock);
}

bool UIBuilderPlugin::handles(Object *p_object) const {
	return Object::cast_to<VisualTreeAsset>(p_object) != nullptr;
}

void UIBuilderPlugin::edit(Object *p_object) {
	VisualTreeAsset *tree = Object::cast_to<VisualTreeAsset>(p_object);
	if (tree != nullptr && !tree->get_path().is_empty() && !tree->get_path().contains("::")) {
		dock->open_asset(tree->get_path());
	}
}

void UIBuilderPlugin::_open() {
	dock->make_visible();
}

UIBuilderPlugin::UIBuilderPlugin() {
	dock = memnew(UIBuilderDock);
	EditorDockManager::get_singleton()->add_dock(dock);
	dock->close();
	add_tool_menu_item(TTRC("UI Builder..."), callable_mp(this, &UIBuilderPlugin::_open));
}

UIBuilderPlugin::~UIBuilderPlugin() {
	remove_tool_menu_item(TTRC("UI Builder..."));
}

#endif // TOOLS_ENABLED
