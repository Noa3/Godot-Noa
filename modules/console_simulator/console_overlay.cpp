/**************************************************************************/
/*  console_overlay.cpp                                                   */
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

#include "console_overlay.h"

#include "scene/resources/font.h"
#include "scene/theme/theme_db.h"

ConsoleSimulatorOverlay::ConsoleSimulatorOverlay() {
	set_mouse_filter(MOUSE_FILTER_IGNORE);
	set_anchors_and_offsets_preset(PRESET_FULL_RECT);
}

void ConsoleSimulatorOverlay::configure(float p_safe_area_percent, bool p_show_safe_area, bool p_show_hud) {
	safe_area_percent = CLAMP(p_safe_area_percent, 50.0f, 100.0f);
	show_safe_area = p_show_safe_area;
	show_hud = p_show_hud;
	queue_redraw();
}

void ConsoleSimulatorOverlay::set_hud_text(const String &p_text) {
	if (hud_text != p_text) {
		hud_text = p_text;
		queue_redraw();
	}
}

void ConsoleSimulatorOverlay::set_banner_text(const String &p_text) {
	if (banner_text != p_text) {
		banner_text = p_text;
		queue_redraw();
	}
}

Rect2 ConsoleSimulatorOverlay::get_safe_rect() const {
	const Size2 size = get_size();
	const float margin = (1.0f - safe_area_percent / 100.0f) * 0.5f;
	return Rect2(size.x * margin, size.y * margin, size.x * (1.0f - 2.0f * margin), size.y * (1.0f - 2.0f * margin));
}

void ConsoleSimulatorOverlay::_notification(int p_what) {
	if (p_what == NOTIFICATION_DRAW) {
		const Size2 size = get_size();
		const Rect2 safe = get_safe_rect();
		if (show_safe_area && safe_area_percent < 99.9f) {
			const Color dim(0, 0, 0, 0.35f);
			draw_rect(Rect2(0, 0, size.x, safe.position.y), dim);
			draw_rect(Rect2(0, safe.get_end().y, size.x, size.y - safe.get_end().y), dim);
			draw_rect(Rect2(0, safe.position.y, safe.position.x, safe.size.y), dim);
			draw_rect(Rect2(safe.get_end().x, safe.position.y, size.x - safe.get_end().x, safe.size.y), dim);
			draw_rect(safe, Color(1, 0.8f, 0.2f, 0.8f), false, 1.0f);
		}
		Ref<Font> font = ThemeDB::get_singleton()->get_fallback_font();
		if (show_hud && font.is_valid() && !hud_text.is_empty()) {
			const int fs = 14;
			const Vector2 pos(safe.position.x + 8, safe.position.y + 18);
			const Size2 ts = font->get_string_size(hud_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs);
			draw_rect(Rect2(pos.x - 4, pos.y - 14, ts.x + 8, ts.y + 4), Color(0, 0, 0, 0.6f));
			draw_string(font, pos, hud_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs, Color(1, 0.85f, 0.3f));
		}
		if (font.is_valid() && !banner_text.is_empty()) {
			const int fs = 32;
			const Size2 ts = font->get_string_size(banner_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs);
			draw_rect(Rect2((size - ts) * 0.5f - Vector2(16, 12), ts + Vector2(32, 24)), Color(0, 0, 0, 0.7f));
			draw_string(font, Vector2((size.x - ts.x) * 0.5f, size.y * 0.5f + ts.y * 0.3f), banner_text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs, Color(1, 1, 1));
		}
	}
}
