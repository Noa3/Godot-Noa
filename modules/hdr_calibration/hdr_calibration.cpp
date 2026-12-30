/**************************************************************************/
/*  hdr_calibration.cpp                                                   */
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

#include "hdr_calibration.h"

#include "core/config/project_settings.h"
#include "core/input/input_event.h"
#include "core/io/config_file.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/main/window.h"
#include "scene/resources/font.h"
#include "servers/display/display_server.h"

const float HDRCalibration::PEAK_STEPS[HDRCalibration::PEAK_STEP_COUNT] = { 200.0f, 400.0f, 600.0f, 800.0f, 1000.0f, 1500.0f, 2000.0f, 3000.0f, 4000.0f };

DisplayServerEnums::WindowID HDRCalibration::_get_window_id() const {
	Window *window = get_window();
	if (window == nullptr) {
		return DisplayServerEnums::MAIN_WINDOW_ID;
	}
	return window->get_window_id();
}

bool HDRCalibration::is_hdr_output_active() const {
	if (!DisplayServer::get_singleton() || !is_inside_tree()) {
		return false;
	}
	return DisplayServer::get_singleton()->window_is_hdr_output_enabled(_get_window_id());
}

float HDRCalibration::_get_shown_reference() const {
	if (reference_luminance > 0.0f) {
		return reference_luminance;
	}
	float current = 0.0f;
	if (is_inside_tree() && DisplayServer::get_singleton()) {
		current = DisplayServer::get_singleton()->window_get_hdr_output_current_reference_luminance(_get_window_id());
	}
	return current > 0.0f ? current : 203.0f; // 203 nits is the reference white of ITU-R BT.2408.
}

float HDRCalibration::_get_shown_max() const {
	if (max_luminance > 0.0f) {
		return max_luminance;
	}
	float current = 0.0f;
	if (is_inside_tree() && DisplayServer::get_singleton()) {
		current = DisplayServer::get_singleton()->window_get_hdr_output_current_max_luminance(_get_window_id());
	}
	return current > 0.0f ? current : 1000.0f;
}

float HDRCalibration::get_linear_value_for_nits(float p_nits) const {
	return MAX(p_nits, 0.0f) / MAX(_get_shown_reference(), 1.0f);
}

// The index of the brightest step that is at or below the chosen maximum luminance.
int HDRCalibration::_get_peak_step_index() const {
	const float max_nits = _get_shown_max();
	int index = 0;
	for (int i = 0; i < PEAK_STEP_COUNT; i++) {
		if (PEAK_STEPS[i] <= max_nits + 0.5f) {
			index = i;
		}
	}
	return index;
}

void HDRCalibration::set_reference_luminance(float p_nits) {
	reference_luminance = p_nits <= 0.0f ? -1.0f : CLAMP(p_nits, MIN_REFERENCE_LUMINANCE, MAX_REFERENCE_LUMINANCE);
	_changed();
}

void HDRCalibration::set_max_luminance(float p_nits) {
	max_luminance = p_nits <= 0.0f ? -1.0f : CLAMP(p_nits, PEAK_STEPS[0], PEAK_STEPS[PEAK_STEP_COUNT - 1]);
	_changed();
}

void HDRCalibration::set_auto_apply(bool p_enabled) {
	auto_apply = p_enabled;
}

void HDRCalibration::set_section(Section p_section) {
	ERR_FAIL_INDEX(p_section, SECTION_MAX);
	section = p_section;
	queue_redraw();
}

void HDRCalibration::_changed() {
	if (auto_apply) {
		apply_settings();
	}
	emit_signal(SNAME("settings_changed"), reference_luminance, max_luminance);
	queue_redraw();
}

void HDRCalibration::apply_settings() {
	if (!is_inside_tree() || !DisplayServer::get_singleton()) {
		return;
	}
	if (!DisplayServer::get_singleton()->has_feature(DisplayServerEnums::FEATURE_HDR_OUTPUT)) {
		return; // Nothing to set; the values are still kept.
	}
	const DisplayServerEnums::WindowID id = _get_window_id();
	DisplayServer::get_singleton()->window_set_hdr_output_reference_luminance(reference_luminance, id);
	DisplayServer::get_singleton()->window_set_hdr_output_max_luminance(max_luminance, id);
}

void HDRCalibration::reset_to_system() {
	reference_luminance = -1.0f;
	max_luminance = -1.0f;
	_changed();
}

Error HDRCalibration::save_settings(const String &p_path) const {
	Ref<ConfigFile> config;
	config.instantiate();
	config->load(p_path); // Keep other sections; a missing file is fine.
	config->set_value("hdr", "reference_luminance", reference_luminance);
	config->set_value("hdr", "max_luminance", max_luminance);
	return config->save(p_path);
}

Error HDRCalibration::load_settings(const String &p_path) {
	Ref<ConfigFile> config;
	config.instantiate();
	Error err = config->load(p_path);
	if (err != OK) {
		return err;
	}
	set_reference_luminance(config->get_value("hdr", "reference_luminance", -1.0f));
	set_max_luminance(config->get_value("hdr", "max_luminance", -1.0f));
	return OK;
}

void HDRCalibration::_adjust(int p_direction, bool p_fine) {
	if (section == SECTION_PEAK) {
		const int index = CLAMP(_get_peak_step_index() + p_direction, 0, PEAK_STEP_COUNT - 1);
		set_max_luminance(PEAK_STEPS[index]);
	} else {
		set_reference_luminance(_get_shown_reference() + p_direction * (p_fine ? 1.0f : 10.0f));
	}
}

void HDRCalibration::gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed()) {
		return;
	}
	bool handled = true;
	switch (key->get_keycode()) {
		case Key::LEFT:
		case Key::DOWN:
			_adjust(-1, key->is_ctrl_pressed());
			break;
		case Key::RIGHT:
		case Key::UP:
			_adjust(1, key->is_ctrl_pressed());
			break;
		case Key::TAB:
			set_section(section == SECTION_PEAK ? SECTION_PAPER_WHITE : SECTION_PEAK);
			break;
		case Key::R:
			reset_to_system();
			break;
		case Key::ENTER:
		case Key::KP_ENTER:
			emit_signal(SNAME("confirmed"));
			break;
		case Key::ESCAPE:
			emit_signal(SNAME("canceled"));
			break;
		default:
			handled = false;
			break;
	}
	if (handled) {
		accept_event();
	}
}

void HDRCalibration::_on_output_changed() {
	queue_redraw();
}

void HDRCalibration::_connect_window() {
	Window *window = get_window();
	if (window && !connected_to_window) {
		window->connect(SNAME("output_max_linear_value_changed"), callable_mp(this, &HDRCalibration::_on_output_changed));
		connected_to_window = true;
	}
}

void HDRCalibration::_disconnect_window() {
	Window *window = get_window();
	if (window && connected_to_window) {
		window->disconnect(SNAME("output_max_linear_value_changed"), callable_mp(this, &HDRCalibration::_on_output_changed));
	}
	connected_to_window = false;
}

void HDRCalibration::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			_connect_window();
			if (auto_apply && (reference_luminance > 0.0f || max_luminance > 0.0f)) {
				apply_settings();
			}
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_disconnect_window();
		} break;

		case NOTIFICATION_DRAW: {
			const Size2 size = get_size();
			Ref<Font> font = get_theme_font(SceneStringName(font), SNAME("Label"));
			const int font_size = get_theme_font_size(SceneStringName(font_size), SNAME("Label"));
			const float line = font->get_height(font_size) * 1.3f;
			const float margin = MAX(24.0f, size.x * 0.04f);
			const bool hdr = is_hdr_output_active();
			const float reference = _get_shown_reference();
			const float shown_max = _get_shown_max();

			draw_rect(Rect2(Point2(), size), Color(0, 0, 0));

			float y = margin;
			auto text = [&](const String &p_text, const Color &p_color) {
				draw_string(font, Point2(margin, y + font->get_ascent(font_size)), p_text, HORIZONTAL_ALIGNMENT_LEFT, size.x - margin * 2.0f, font_size, p_color);
				y += line;
			};
			const Color dim = Color(0.6, 0.6, 0.6);
			const Color bright = Color(1, 1, 1);

			text(RTR("HDR calibration"), bright);
			if (!hdr) {
				text(RTR("HDR output is not active. Turn on HDR in the system settings and enable it for this game."), Color(1, 0.7, 0.3));
			}
			text(RTR("Tab: switch test    Left/Right: change    Ctrl: fine steps    R: system values    Enter: done    Esc: cancel"), dim);
			y += line * 0.5f;

			// Peak brightness: a field at the brightest step with a square per step inside. A square that cannot be
			// told from the field is as bright as, or brighter than, the screen can show.
			const bool peak_active = section == SECTION_PEAK;
			text(vformat(RTR("1. Peak brightness: %d nits"), int(shown_max)), peak_active ? bright : dim);
			text(RTR("Pick the brightest square that you can still tell from the background."), dim);
			const float field_h = MAX(size.y * 0.22f, line * 3.0f);
			const Rect2 field(Point2(margin, y), Size2(size.x - margin * 2.0f, field_h));
			const float top_linear = get_linear_value_for_nits(PEAK_STEPS[PEAK_STEP_COUNT - 1]);
			draw_rect(field, Color(top_linear, top_linear, top_linear));
			const float cell = field.size.x / PEAK_STEP_COUNT;
			const int selected = _get_peak_step_index();
			for (int i = 0; i < PEAK_STEP_COUNT; i++) {
				const float v = get_linear_value_for_nits(PEAK_STEPS[i]);
				const float side = MIN(cell * 0.6f, field_h * 0.55f);
				const Rect2 square(Point2(field.position.x + cell * i + (cell - side) * 0.5f, field.position.y + (field_h - side) * 0.5f), Size2(side, side));
				draw_rect(square, Color(v, v, v));
				if (i == selected) {
					draw_rect(square.grow(4.0f), Color(0.2, 0.5, 1.0), false, 3.0f);
				}
				draw_string(font, Point2(field.position.x + cell * i, field.position.y + field_h + font->get_ascent(font_size) + 4.0f), itos(int(PEAK_STEPS[i])), HORIZONTAL_ALIGNMENT_CENTER, cell, font_size, dim);
			}
			y = field.position.y + field_h + line * 1.6f;

			// Paper white: reference white is what 1.0 shows. It is the brightness of menus and text.
			const bool paper_active = section == SECTION_PAPER_WHITE;
			text(vformat(RTR("2. Paper white: %d nits"), int(reference)), paper_active ? bright : dim);
			text(RTR("Pick the level at which white text on black is comfortable in your room."), dim);
			const Rect2 page(Point2(margin, y), Size2(size.x * 0.4f, MAX(size.y * 0.2f, line * 3.0f)));
			draw_rect(page, Color(1, 1, 1));
			draw_string(font, page.position + Point2(12.0f, 12.0f + font->get_ascent(font_size)), RTR("This is reference white."), HORIZONTAL_ALIGNMENT_LEFT, page.size.x - 24.0f, font_size, Color(0, 0, 0));
			const Rect2 ramp(Point2(page.position.x + page.size.x + margin, y), Size2(size.x - margin * 3.0f - page.size.x, page.size.y));
			const int ramp_steps = 8;
			const float max_linear = MAX(get_linear_value_for_nits(shown_max), 1.0f);
			for (int i = 0; i < ramp_steps; i++) {
				const float v = max_linear * float(i) / float(ramp_steps - 1);
				draw_rect(Rect2(ramp.position + Point2(ramp.size.x / ramp_steps * i, 0), Size2(ramp.size.x / ramp_steps, ramp.size.y)), Color(v, v, v));
			}
		} break;
	}
}

void HDRCalibration::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_reference_luminance", "nits"), &HDRCalibration::set_reference_luminance);
	ClassDB::bind_method(D_METHOD("get_reference_luminance"), &HDRCalibration::get_reference_luminance);
	ClassDB::bind_method(D_METHOD("set_max_luminance", "nits"), &HDRCalibration::set_max_luminance);
	ClassDB::bind_method(D_METHOD("get_max_luminance"), &HDRCalibration::get_max_luminance);
	ClassDB::bind_method(D_METHOD("set_auto_apply", "enabled"), &HDRCalibration::set_auto_apply);
	ClassDB::bind_method(D_METHOD("is_auto_apply"), &HDRCalibration::is_auto_apply);
	ClassDB::bind_method(D_METHOD("set_section", "section"), &HDRCalibration::set_section);
	ClassDB::bind_method(D_METHOD("get_section"), &HDRCalibration::get_section);

	ClassDB::bind_method(D_METHOD("apply_settings"), &HDRCalibration::apply_settings);
	ClassDB::bind_method(D_METHOD("reset_to_system"), &HDRCalibration::reset_to_system);
	ClassDB::bind_method(D_METHOD("is_hdr_output_active"), &HDRCalibration::is_hdr_output_active);
	ClassDB::bind_method(D_METHOD("get_linear_value_for_nits", "nits"), &HDRCalibration::get_linear_value_for_nits);
	ClassDB::bind_method(D_METHOD("save_settings", "path"), &HDRCalibration::save_settings);
	ClassDB::bind_method(D_METHOD("load_settings", "path"), &HDRCalibration::load_settings);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "reference_luminance", PROPERTY_HINT_RANGE, "-1,500,1,suffix:nits"), "set_reference_luminance", "get_reference_luminance");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_luminance", PROPERTY_HINT_RANGE, "-1,4000,1,suffix:nits"), "set_max_luminance", "get_max_luminance");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "auto_apply"), "set_auto_apply", "is_auto_apply");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "section", PROPERTY_HINT_ENUM, "Peak Brightness,Paper White"), "set_section", "get_section");

	ADD_SIGNAL(MethodInfo("settings_changed", PropertyInfo(Variant::FLOAT, "reference_luminance"), PropertyInfo(Variant::FLOAT, "max_luminance")));
	ADD_SIGNAL(MethodInfo("confirmed"));
	ADD_SIGNAL(MethodInfo("canceled"));

	BIND_ENUM_CONSTANT(SECTION_PEAK);
	BIND_ENUM_CONSTANT(SECTION_PAPER_WHITE);
}

HDRCalibration::HDRCalibration() {
	set_focus_mode(FOCUS_ALL);
	set_anchors_and_offsets_preset(PRESET_FULL_RECT);
}
