/**************************************************************************/
/*  text_fit.cpp                                                          */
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

#include "text_fit.h"

#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/gui/label.h"
#include "scene/gui/rich_text_label.h"

Control *TextFit::_target() const {
	Control *c = Object::cast_to<Control>(get_parent());
	if (c && (Object::cast_to<Label>(c) || Object::cast_to<RichTextLabel>(c))) {
		return c;
	}
	return nullptr;
}

void TextFit::_request() {
	if (fitting || dirty || !is_inside_tree()) {
		return;
	}
	dirty = true;
	callable_mp(this, &TextFit::_fit).call_deferred();
}

void TextFit::fit_now() {
	dirty = false;
	_fit();
}

void TextFit::_fit() {
	dirty = false;
	Control *target = _target();
	if (!target || fitting) {
		return;
	}
	Label *label = Object::cast_to<Label>(target);
	RichTextLabel *rich = Object::cast_to<RichTextLabel>(target);
	const String text = label ? label->get_text() : rich->get_parsed_text();
	const Size2 rect = target->get_size();
	if (text == last_text && rect.is_equal_approx(last_rect)) {
		return;
	}
	last_text = text;
	last_rect = rect;
	if (rect.x <= 1 || rect.y <= 1 || text.is_empty()) {
		return;
	}

	const StringName font_name = label ? StringName("font") : StringName("normal_font");
	Ref<Font> font = target->get_theme_font(font_name);
	if (font.is_null()) {
		return;
	}
	const bool wrap = label ? label->get_autowrap_mode() != TextServer::AUTOWRAP_OFF : rich->get_autowrap_mode() != TextServer::AUTOWRAP_OFF;
	const HorizontalAlignment align = label ? label->get_horizontal_alignment() : rich->get_horizontal_alignment();
	Ref<StyleBox> box = target->get_theme_stylebox(SNAME("normal"));
	const Size2 inner = rect - (box.is_valid() ? box->get_minimum_size() : Size2());
	const int line_gap = label ? label->get_theme_constant(SNAME("line_spacing")) : 0;

	fitting = true;
	int lo = MIN(min_size, max_size), hi = MAX(min_size, max_size);
	int best = lo;
	while (lo <= hi) {
		const int mid = (lo + hi) / 2;
		const Size2 need = font->get_multiline_string_size(text, align, wrap ? inner.x : -1, mid);
		const int lines = MAX(1, font->get_multiline_string_size(text, align, wrap ? inner.x : -1, mid).y / MAX(1.0, font->get_height(mid)));
		const bool fits = need.y + (lines - 1) * line_gap <= inner.y && (wrap || need.x <= inner.x);
		if (fits) {
			best = mid;
			lo = mid + 1;
		} else {
			hi = mid - 1;
		}
	}
	last_result = best;
	if (label) {
		label->add_theme_font_size_override(SNAME("font_size"), best);
	} else {
		rich->add_theme_font_size_override(SNAME("normal_font_size"), best);
	}
	fitting = false;
}

void TextFit::set_min_size(int p_size) {
	min_size = MAX(1, p_size);
	last_text = String();
	_request();
}

void TextFit::set_max_size(int p_size) {
	max_size = MAX(1, p_size);
	last_text = String();
	_request();
}

void TextFit::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			Control *target = _target();
			if (target) {
				target->connect(SceneStringName(resized), callable_mp(this, &TextFit::_request));
				target->connect(SNAME("minimum_size_changed"), callable_mp(this, &TextFit::_request));
			}
			last_text = String();
			_request();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			Control *target = _target();
			if (target) {
				target->disconnect(SceneStringName(resized), callable_mp(this, &TextFit::_request));
				target->disconnect(SNAME("minimum_size_changed"), callable_mp(this, &TextFit::_request));
			}
		} break;
	}
}

void TextFit::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_min_size", "size"), &TextFit::set_min_size);
	ClassDB::bind_method(D_METHOD("get_min_size"), &TextFit::get_min_size);
	ClassDB::bind_method(D_METHOD("set_max_size", "size"), &TextFit::set_max_size);
	ClassDB::bind_method(D_METHOD("get_max_size"), &TextFit::get_max_size);
	ClassDB::bind_method(D_METHOD("get_fitted_size"), &TextFit::get_fitted_size);
	ClassDB::bind_method(D_METHOD("fit_now"), &TextFit::fit_now);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min_size", PROPERTY_HINT_RANGE, "1,512,1,suffix:px"), "set_min_size", "get_min_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_size", PROPERTY_HINT_RANGE, "1,512,1,suffix:px"), "set_max_size", "get_max_size");
}
