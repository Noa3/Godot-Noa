/**************************************************************************/
/*  ui_document.cpp                                                       */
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

#include "ui_document.h"

#include "ui_binding.h"
#include "ui_style_engine.h"

#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/base_button.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server_enums.h"

using namespace UITK;

/* PanelSettings */

void PanelSettings::set_scale_mode(ScaleMode p_mode) {
	scale_mode = p_mode;
	emit_changed();
}

void PanelSettings::set_scale(float p_scale) {
	scale = MAX(0.01f, p_scale);
	emit_changed();
}

void PanelSettings::set_reference_resolution(const Vector2i &p_resolution) {
	reference_resolution = p_resolution.max(Vector2i(1, 1));
	emit_changed();
}

void PanelSettings::set_screen_match_mode(ScreenMatchMode p_mode) {
	screen_match_mode = p_mode;
	emit_changed();
}

void PanelSettings::set_match(float p_match) {
	match = CLAMP(p_match, 0.0f, 1.0f);
	emit_changed();
}

void PanelSettings::set_reference_dpi(float p_dpi) {
	reference_dpi = MAX(1.0f, p_dpi);
	emit_changed();
}

void PanelSettings::set_fallback_dpi(float p_dpi) {
	fallback_dpi = MAX(1.0f, p_dpi);
	emit_changed();
}

void PanelSettings::set_use_safe_area(bool p_enable) {
	use_safe_area = p_enable;
	emit_changed();
}

void PanelSettings::set_theme_style_sheet(const Ref<StyleSheet> &p_sheet) {
	theme_style_sheet = p_sheet;
	emit_changed();
}

float PanelSettings::compute_scale(const Size2 &p_viewport_size) const {
	if (scale_mode == SCALE_CONSTANT_PIXEL_SIZE) {
		return scale;
	}
	if (scale_mode == SCALE_CONSTANT_PHYSICAL_SIZE) {
		// Unity: the UI keeps its physical size, so a screen with twice the dots per inch doubles the scale.
		DisplayServer *ds = DisplayServer::get_singleton();
		float dpi = ds != nullptr ? (float)ds->screen_get_dpi() : 0.0f;
		if (dpi <= 0.0f) {
			dpi = fallback_dpi;
		}
		return MAX(0.01f, dpi / reference_dpi);
	}
	const float sx = p_viewport_size.x / reference_resolution.x;
	const float sy = p_viewport_size.y / reference_resolution.y;
	switch (screen_match_mode) {
		case MATCH_SHRINK:
			return MAX(0.01f, MIN(sx, sy));
		case MATCH_EXPAND:
			return MAX(0.01f, MAX(sx, sy));
		default: {
			// Unity blends on a logarithmic scale between the two axes.
			const float lw = Math::log((double)MAX(sx, 0.0001f));
			const float lh = Math::log((double)MAX(sy, 0.0001f));
			return MAX(0.01f, (float)Math::exp(Math::lerp((double)lw, (double)lh, (double)match)));
		}
	}
}

void PanelSettings::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scale_mode", "mode"), &PanelSettings::set_scale_mode);
	ClassDB::bind_method(D_METHOD("get_scale_mode"), &PanelSettings::get_scale_mode);
	ClassDB::bind_method(D_METHOD("set_scale", "scale"), &PanelSettings::set_scale);
	ClassDB::bind_method(D_METHOD("get_scale"), &PanelSettings::get_scale);
	ClassDB::bind_method(D_METHOD("set_reference_resolution", "resolution"), &PanelSettings::set_reference_resolution);
	ClassDB::bind_method(D_METHOD("get_reference_resolution"), &PanelSettings::get_reference_resolution);
	ClassDB::bind_method(D_METHOD("set_screen_match_mode", "mode"), &PanelSettings::set_screen_match_mode);
	ClassDB::bind_method(D_METHOD("get_screen_match_mode"), &PanelSettings::get_screen_match_mode);
	ClassDB::bind_method(D_METHOD("set_match", "match"), &PanelSettings::set_match);
	ClassDB::bind_method(D_METHOD("get_match"), &PanelSettings::get_match);
	ClassDB::bind_method(D_METHOD("set_theme_style_sheet", "style_sheet"), &PanelSettings::set_theme_style_sheet);
	ClassDB::bind_method(D_METHOD("get_theme_style_sheet"), &PanelSettings::get_theme_style_sheet);
	ClassDB::bind_method(D_METHOD("set_reference_dpi", "dpi"), &PanelSettings::set_reference_dpi);
	ClassDB::bind_method(D_METHOD("get_reference_dpi"), &PanelSettings::get_reference_dpi);
	ClassDB::bind_method(D_METHOD("set_fallback_dpi", "dpi"), &PanelSettings::set_fallback_dpi);
	ClassDB::bind_method(D_METHOD("get_fallback_dpi"), &PanelSettings::get_fallback_dpi);
	ClassDB::bind_method(D_METHOD("set_use_safe_area", "enable"), &PanelSettings::set_use_safe_area);
	ClassDB::bind_method(D_METHOD("get_use_safe_area"), &PanelSettings::get_use_safe_area);
	ClassDB::bind_method(D_METHOD("compute_scale", "viewport_size"), &PanelSettings::compute_scale);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "scale_mode", PROPERTY_HINT_ENUM, "Constant Pixel Size,Scale With Screen Size,Constant Physical Size"), "set_scale_mode", "get_scale_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "scale", PROPERTY_HINT_RANGE, "0.1,8,0.01,or_greater"), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "reference_resolution"), "set_reference_resolution", "get_reference_resolution");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "screen_match_mode", PROPERTY_HINT_ENUM, "Match Width Or Height,Shrink,Expand"), "set_screen_match_mode", "get_screen_match_mode");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "match", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_match", "get_match");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "reference_dpi", PROPERTY_HINT_RANGE, "1,1000,1,or_greater"), "set_reference_dpi", "get_reference_dpi");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fallback_dpi", PROPERTY_HINT_RANGE, "1,1000,1,or_greater"), "set_fallback_dpi", "get_fallback_dpi");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_safe_area"), "set_use_safe_area", "get_use_safe_area");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "theme_style_sheet", PROPERTY_HINT_RESOURCE_TYPE, "StyleSheet"), "set_theme_style_sheet", "get_theme_style_sheet");

	BIND_ENUM_CONSTANT(SCALE_CONSTANT_PIXEL_SIZE);
	BIND_ENUM_CONSTANT(SCALE_WITH_SCREEN_SIZE);
	BIND_ENUM_CONSTANT(SCALE_CONSTANT_PHYSICAL_SIZE);
	BIND_ENUM_CONSTANT(MATCH_WIDTH_OR_HEIGHT);
	BIND_ENUM_CONSTANT(MATCH_SHRINK);
	BIND_ENUM_CONSTANT(MATCH_EXPAND);
}

/* UIDocument */

// A neutral dark default look, written for this module. It is not Unity's theme; it only gives elements without any
// style sheet a readable appearance. Replace it with PanelSettings.theme_style_sheet.
static Ref<StyleSheet> default_theme_sheet;

static const char *DEFAULT_THEME_USS = R"(
Label { color: #d2d2d2; margin: 1px 2px; padding: 1px 2px; }
Button { color: #1b1b1b; background-color: #e4e4e4; margin: 3px 4px; padding: 3px 8px;
	border-width: 1px; border-color: #303030; border-radius: 3px; -unity-text-align: middle-center; }
Button:hover { background-color: #ececec; }
Button:active { background-color: #d0d0d0; }
Button:focus { border-color: #3a79bb; }
Button:disabled { color: #8a8a8a; background-color: #474747; }
TextField, IntegerField, LongField, FloatField, DoubleField { color: #f0f0f0; background-color: #2a2a2a; margin: 3px 4px; padding: 2px 4px;
	border-width: 1px; border-color: #212121; border-radius: 3px; }
TextField:focus, IntegerField:focus, LongField:focus, FloatField:focus, DoubleField:focus { border-color: #3a79bb; }
Toggle, RadioButton { color: #d2d2d2; margin: 3px 4px; }
Slider { margin: 3px 4px; }
SliderInt { margin: 3px 4px; }
MinMaxSlider { margin: 3px 4px; }
ProgressBar { margin: 3px 4px; background-color: #2a2a2a; border-radius: 3px; }
DropdownField, EnumField { color: #f0f0f0; background-color: #515151; margin: 3px 4px; padding: 2px 6px;
	border-width: 1px; border-color: #303030; border-radius: 3px; }
.unity-base-field { flex-direction: row; align-items: center; }
.unity-base-field__label { min-width: 120px; }
.unity-base-field__input { flex-grow: 1; }
.unity-tree-view__item { flex-direction: row; align-items: center; }
.unity-box { background-color: #3c3c3c; border-width: 1px; border-color: #232323; padding: 4px; }
.unity-group-box { margin: 3px 4px; padding: 4px; }
ListView, TreeView { background-color: #2a2a2a; border-width: 1px; border-color: #232323; margin: 3px 4px; overflow: hidden; }
.unity-scroll-view__content-viewport { overflow: hidden; }
.unity-collection-view__item { color: #d2d2d2; padding: 1px 4px; justify-content: center; }
.unity-collection-view__item--alternative-background { background-color: rgba(255, 255, 255, 0.04); }
.unity-collection-view__item--selected { background-color: #2c5d87; color: #ffffff; }
)";

Ref<StyleSheet> UIDocument::get_default_theme() {
	if (default_theme_sheet.is_null()) {
		default_theme_sheet.instantiate();
		default_theme_sheet->parse(DEFAULT_THEME_USS, String());
	}
	return default_theme_sheet;
}

void UIDocument::cleanup() {
	default_theme_sheet.unref();
}

UIDocument::UIDocument() {
	set_anchors_and_offsets_preset(PRESET_FULL_RECT);
	set_mouse_filter(MOUSE_FILTER_IGNORE);
}

void UIDocument::set_visual_tree_asset(const Ref<VisualTreeAsset> &p_asset) {
	visual_tree_asset = p_asset;
	_queue_rebuild();
}

void UIDocument::set_sorting_order(int p_order) {
	sorting_order = p_order;
	set_z_index(CLAMP(p_order, RSE::CANVAS_ITEM_Z_MIN, RSE::CANVAS_ITEM_Z_MAX));
}

void UIDocument::set_panel_settings(const Ref<PanelSettings> &p_settings) {
	if (panel_settings.is_valid()) {
		panel_settings->disconnect_changed(callable_mp(this, &UIDocument::_queue_rebuild));
	}
	panel_settings = p_settings;
	if (panel_settings.is_valid()) {
		panel_settings->connect_changed(callable_mp(this, &UIDocument::_queue_rebuild));
	}
	_queue_rebuild();
}

void UIDocument::_queue_rebuild() {
	if (rebuild_queued || !is_inside_tree()) {
		return;
	}
	rebuild_queued = true;
	callable_mp(this, &UIDocument::_do_rebuild).call_deferred();
}

void UIDocument::rebuild() {
	_do_rebuild();
}

void UIDocument::_free_root() {
	if (_root_alive()) {
		if (root->get_parent() == this) {
			remove_child(root);
		}
		memdelete(root);
	}
	root = nullptr;
}

void UIDocument::_do_rebuild() {
	rebuild_queued = false;
	_free_root();
	if (visual_tree_asset.is_null() || !is_inside_tree()) {
		return;
	}
	VisualElement *built = visual_tree_asset->instantiate();
	if (built == nullptr) {
		return;
	}
	root = built;
	root_id = built->get_instance_id();
	Element::set_root(root, true);
	// Theme first, so style sheets listed in the UXML file win.
	TypedArray<StyleSheet> sheets = Element::get_style_sheets(root);
	TypedArray<StyleSheet> ordered;
	ordered.push_back(get_default_theme());
	if (panel_settings.is_valid() && panel_settings->get_theme_style_sheet().is_valid()) {
		ordered.push_back(panel_settings->get_theme_style_sheet());
	}
	for (int i = 0; i < sheets.size(); i++) {
		ordered.push_back(sheets[i]);
	}
	Element::set_style_sheets(root, ordered);

	root->set_anchors_preset(PRESET_TOP_LEFT);
	// Like Unity's root element: the empty area of a document does not block the documents and the game below it.
	root->set_mouse_filter(MOUSE_FILTER_IGNORE);
	if (data_source.get_type() != Variant::NIL) {
		UITK::Binding::set_data_source(root, data_source);
	}
	add_child(root);
	StyleEngine::restyle(root);
	_update_scale();
	UITK::Binding::update(root);
	emit_signal(SNAME("rebuilt"));
}

void UIDocument::set_data_source(const Variant &p_source) {
	data_source = p_source;
	if (_root_alive()) {
		UITK::Binding::set_data_source(root, p_source);
		UITK::Binding::update(root);
	}
}

void UIDocument::_update_scale() {
	if (!_root_alive()) {
		return;
	}
	float s = 1.0f;
	if (panel_settings.is_valid()) {
		s = panel_settings->compute_scale(get_size());
	}
	// Safe area: the margins are given in this node's pixels; the root sits inside them.
	const Rect2 margins = (panel_settings.is_valid() && panel_settings->get_use_safe_area()) ? _get_safe_margins() : Rect2();
	root->set_scale(Vector2(s, s));
	root->set_position(margins.position);
	root->set_size((get_size() - margins.position - margins.size) / s);
}

// x/y = left/top inset, size.x/y = right/bottom inset.
Rect2 UIDocument::_get_safe_margins() const {
	DisplayServer *ds = DisplayServer::get_singleton();
	if (ds == nullptr || !is_inside_tree()) {
		return Rect2();
	}
	const Window *window = get_window();
	if (window == nullptr) {
		return Rect2();
	}
	const Rect2i safe = ds->get_display_safe_area();
	const int screen = window->get_current_screen();
	const Rect2i screen_rect(ds->screen_get_position(screen), ds->screen_get_size(screen));
	if (safe.size.x <= 0 || safe.size.y <= 0 || screen_rect.size.x <= 0 || screen_rect.size.y <= 0) {
		return Rect2();
	}
	const Vector2 to_node = get_size() / Vector2(screen_rect.size);
	const Vector2 top_left = Vector2(MAX(0, safe.position.x - screen_rect.position.x), MAX(0, safe.position.y - screen_rect.position.y)) * to_node;
	const Vector2 bottom_right = Vector2(MAX(0, screen_rect.get_end().x - safe.get_end().x), MAX(0, screen_rect.get_end().y - safe.get_end().y)) * to_node;
	return Rect2(top_left, bottom_right);
}

// Unity's default navigation maps Submit to the south button and Cancel to the east button of a gamepad. Godot's built-in
// ui_accept and ui_cancel have no gamepad button, so documents add them when the project did not bind one itself.
static void _ensure_gamepad_actions() {
	InputMap *map = InputMap::get_singleton();
	if (map == nullptr) {
		return;
	}
	const struct {
		const char *action;
		JoyButton button;
	} wanted[] = { { "ui_accept", JoyButton::A }, { "ui_cancel", JoyButton::B } };
	for (const auto &w : wanted) {
		if (!map->has_action(w.action)) {
			continue;
		}
		bool has_gamepad = false;
		const List<Ref<InputEvent>> *events = map->action_get_events(w.action);
		for (const Ref<InputEvent> &e : *events) {
			if (Object::cast_to<InputEventJoypadButton>(e.ptr()) != nullptr) {
				has_gamepad = true;
				break;
			}
		}
		if (!has_gamepad) {
			Ref<InputEventJoypadButton> event;
			event.instantiate();
			event->set_button_index(w.button);
			map->action_add_event(w.action, event);
		}
	}
}

static Control *_first_focusable(Control *p_node) {
	for (int i = 0; i < p_node->get_child_count(); i++) {
		Control *child = Object::cast_to<Control>(p_node->get_child(i));
		if (child == nullptr || !child->is_visible()) {
			continue;
		}
		if (child->get_focus_mode_with_override() != Control::FOCUS_NONE) {
			if (BaseButton *b = Object::cast_to<BaseButton>(child)) {
				if (b->is_disabled()) {
					continue;
				}
			}
			return child;
		}
		if (Control *found = _first_focusable(child)) {
			return found;
		}
	}
	return nullptr;
}

Control *UIDocument::focus_first() {
	if (!_root_alive()) {
		return nullptr;
	}
	Control *target = _first_focusable(root);
	if (target != nullptr) {
		target->grab_focus();
	}
	return target;
}

void UIDocument::unhandled_input(const Ref<InputEvent> &p_event) {
	if (!navigation_focus || !_root_alive() || !is_visible_in_tree() || p_event.is_null() || !p_event->is_pressed() || p_event->is_echo()) {
		return;
	}
	Viewport *viewport = get_viewport();
	if (viewport == nullptr || viewport->gui_get_focus_owner() != nullptr) {
		return;
	}
	for (const char *action : { "ui_up", "ui_down", "ui_left", "ui_right", "ui_focus_next", "ui_focus_prev", "ui_accept" }) {
		if (p_event->is_action(action)) {
			if (focus_first() != nullptr) {
				viewport->set_input_as_handled();
			}
			return;
		}
	}
}

void UIDocument::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			set_process_unhandled_input(true);
			_ensure_gamepad_actions();
			// Built right away so root_visual_element exists in the scripts' _ready(), like Unity's OnEnable.
			_do_rebuild();
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_free_root();
		} break;

		case NOTIFICATION_RESIZED: {
			_update_scale();
		} break;
	}
}

void UIDocument::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_visual_tree_asset", "asset"), &UIDocument::set_visual_tree_asset);
	ClassDB::bind_method(D_METHOD("get_visual_tree_asset"), &UIDocument::get_visual_tree_asset);
	ClassDB::bind_method(D_METHOD("set_panel_settings", "settings"), &UIDocument::set_panel_settings);
	ClassDB::bind_method(D_METHOD("get_panel_settings"), &UIDocument::get_panel_settings);
	ClassDB::bind_method(D_METHOD("get_root_visual_element"), &UIDocument::get_root_visual_element);
	ClassDB::bind_method(D_METHOD("rebuild"), &UIDocument::rebuild);
	ClassDB::bind_method(D_METHOD("set_data_source", "source"), &UIDocument::set_data_source);
	ClassDB::bind_method(D_METHOD("get_data_source"), &UIDocument::get_data_source);
	ClassDB::bind_method(D_METHOD("set_sorting_order", "order"), &UIDocument::set_sorting_order);
	ClassDB::bind_method(D_METHOD("get_sorting_order"), &UIDocument::get_sorting_order);
	ClassDB::bind_method(D_METHOD("set_navigation_focus", "enable"), &UIDocument::set_navigation_focus);
	ClassDB::bind_method(D_METHOD("get_navigation_focus"), &UIDocument::get_navigation_focus);
	ClassDB::bind_method(D_METHOD("focus_first"), &UIDocument::focus_first);

	ADD_SIGNAL(MethodInfo("rebuilt"));

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "visual_tree_asset", PROPERTY_HINT_RESOURCE_TYPE, "VisualTreeAsset"), "set_visual_tree_asset", "get_visual_tree_asset");
	ADD_PROPERTY(PropertyInfo(Variant::NIL, "data_source", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE | PROPERTY_USAGE_NIL_IS_VARIANT), "set_data_source", "get_data_source");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "sorting_order", PROPERTY_HINT_RANGE, "-4096,4096,1"), "set_sorting_order", "get_sorting_order");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "navigation_focus"), "set_navigation_focus", "get_navigation_focus");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "panel_settings", PROPERTY_HINT_RESOURCE_TYPE, "PanelSettings"), "set_panel_settings", "get_panel_settings");
}
