/**************************************************************************/
/*  ui_min_max_slider.cpp                                                 */
/**************************************************************************/

#include "ui_min_max_slider.h"

#include "core/input/input_event.h"
#include "core/object/class_db.h"

static const float TRACK_HEIGHT = 4.0f;

MinMaxSlider::MinMaxSlider() {
	set_focus_mode(FOCUS_ALL);
	set_h_size_flags(SIZE_EXPAND_FILL);
}

float MinMaxSlider::_thumb_size() const {
	return 12.0f;
}

float MinMaxSlider::_to_position(float p_value) const {
	const float span = MAX(high_limit - low_limit, 0.000001f);
	const float usable = MAX(get_size().x - _thumb_size(), 1.0f);
	return _thumb_size() * 0.5f + (p_value - low_limit) / span * usable;
}

float MinMaxSlider::_to_value(float p_position) const {
	const float span = high_limit - low_limit;
	const float usable = MAX(get_size().x - _thumb_size(), 1.0f);
	return CLAMP(low_limit + (p_position - _thumb_size() * 0.5f) / usable * span, low_limit, high_limit);
}

Size2 MinMaxSlider::get_minimum_size() const {
	return Size2(_thumb_size() * 2.0f, 16.0f);
}

void MinMaxSlider::_set_range(float p_min, float p_max, bool p_emit) {
	if (p_min > p_max) {
		SWAP(p_min, p_max);
	}
	p_min = CLAMP(p_min, low_limit, high_limit);
	p_max = CLAMP(p_max, low_limit, high_limit);
	if (p_min == min_value && p_max == max_value) {
		return;
	}
	min_value = p_min;
	max_value = p_max;
	queue_redraw();
	if (p_emit) {
		emit_signal(SNAME("value_changed"), Vector2(min_value, max_value));
	}
}

void MinMaxSlider::set_low_limit(float p_limit) {
	low_limit = MIN(p_limit, high_limit);
	_set_range(min_value, max_value, true);
	queue_redraw();
}

void MinMaxSlider::set_high_limit(float p_limit) {
	high_limit = MAX(p_limit, low_limit);
	_set_range(min_value, max_value, true);
	queue_redraw();
}

void MinMaxSlider::set_min_value(float p_value) {
	_set_range(MIN(p_value, max_value), max_value, true);
}

void MinMaxSlider::set_max_value(float p_value) {
	_set_range(min_value, MAX(p_value, min_value), true);
}

void MinMaxSlider::set_value(const Vector2 &p_value) {
	_set_range(p_value.x, p_value.y, true);
}

void MinMaxSlider::set_value_no_signal(const Vector2 &p_value) {
	_set_range(p_value.x, p_value.y, false);
}

void MinMaxSlider::set_colors(const Color &p_track, const Color &p_range, const Color &p_thumb) {
	track_color = p_track;
	range_color = p_range;
	thumb_color = p_thumb;
	queue_redraw();
}

void MinMaxSlider::gui_input(const Ref<InputEvent> &p_event) {
	Ref<InputEventMouseButton> mb = p_event;
	if (mb.is_valid() && mb->get_button_index() == MouseButton::LEFT) {
		if (mb->is_pressed()) {
			const float x = mb->get_position().x;
			const float lo = _to_position(min_value);
			const float hi = _to_position(max_value);
			const float half = _thumb_size() * 0.5f;
			const bool on_lo = Math::abs(x - lo) <= half;
			const bool on_hi = Math::abs(x - hi) <= half;
			if (on_lo && on_hi) {
				dragging = x < (lo + hi) * 0.5f ? 0 : 1; // overlapping thumbs: pick by side
			} else if (on_lo) {
				dragging = 0;
			} else if (on_hi) {
				dragging = 1;
			} else if (x > lo && x < hi) {
				dragging = 2;
				drag_grab = _to_value(x) - min_value;
			} else {
				// A click on the track moves the nearer thumb there.
				dragging = Math::abs(x - lo) < Math::abs(x - hi) ? 0 : 1;
				if (dragging == 0) {
					_set_range(_to_value(x), max_value, true);
				} else {
					_set_range(min_value, _to_value(x), true);
				}
			}
			focused_thumb = dragging == 1 ? 1 : 0;
			grab_focus();
		} else {
			dragging = -1;
		}
		accept_event();
		return;
	}
	Ref<InputEventMouseMotion> mm = p_event;
	if (mm.is_valid() && dragging >= 0) {
		const float v = _to_value(mm->get_position().x);
		if (dragging == 0) {
			_set_range(MIN(v, max_value), max_value, true);
		} else if (dragging == 1) {
			_set_range(min_value, MAX(v, min_value), true);
		} else {
			const float width = max_value - min_value;
			const float start = CLAMP(v - drag_grab, low_limit, high_limit - width);
			_set_range(start, start + width, true);
		}
		accept_event();
		return;
	}
	Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && has_focus()) {
		const float span = high_limit - low_limit;
		const float step = key->is_shift_pressed() ? span / 100.0f : span / 20.0f;
		float delta = 0;
		if (p_event->is_action("ui_left", true)) {
			delta = -step;
		} else if (p_event->is_action("ui_right", true)) {
			delta = step;
		} else if (p_event->is_action("ui_focus_next", true) && focused_thumb == 0 && !key->is_shift_pressed()) {
			focused_thumb = 1; // Tab switches to the second thumb before leaving the control.
			queue_redraw();
			accept_event();
			return;
		}
		if (delta != 0) {
			if (focused_thumb == 0) {
				_set_range(MIN(min_value + delta, max_value), max_value, true);
			} else {
				_set_range(min_value, MAX(max_value + delta, min_value), true);
			}
			accept_event();
		}
	}
}

void MinMaxSlider::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_DRAW: {
			const Size2 size = get_size();
			const float cy = size.y * 0.5f;
			const float half = _thumb_size() * 0.5f;
			draw_rect(Rect2(half, cy - TRACK_HEIGHT * 0.5f, MAX(size.x - _thumb_size(), 0), TRACK_HEIGHT), track_color);
			const float lo = _to_position(min_value);
			const float hi = _to_position(max_value);
			draw_rect(Rect2(lo, cy - TRACK_HEIGHT * 0.5f, MAX(hi - lo, 0), TRACK_HEIGHT), range_color);
			for (int i = 0; i < 2; i++) {
				const float x = i == 0 ? lo : hi;
				const Rect2 thumb(x - half, cy - half, _thumb_size(), _thumb_size());
				draw_rect(thumb, thumb_color);
				if (has_focus() && i == focused_thumb) {
					draw_rect(thumb, Color(0.23f, 0.47f, 0.73f, 1), false, 2.0f);
				}
			}
		} break;
		case NOTIFICATION_FOCUS_ENTER:
		case NOTIFICATION_FOCUS_EXIT: {
			queue_redraw();
		} break;
		case NOTIFICATION_RESIZED: {
			queue_redraw();
		} break;
	}
}

void MinMaxSlider::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_low_limit", "limit"), &MinMaxSlider::set_low_limit);
	ClassDB::bind_method(D_METHOD("get_low_limit"), &MinMaxSlider::get_low_limit);
	ClassDB::bind_method(D_METHOD("set_high_limit", "limit"), &MinMaxSlider::set_high_limit);
	ClassDB::bind_method(D_METHOD("get_high_limit"), &MinMaxSlider::get_high_limit);
	ClassDB::bind_method(D_METHOD("set_min_value", "value"), &MinMaxSlider::set_min_value);
	ClassDB::bind_method(D_METHOD("get_min_value"), &MinMaxSlider::get_min_value);
	ClassDB::bind_method(D_METHOD("set_max_value", "value"), &MinMaxSlider::set_max_value);
	ClassDB::bind_method(D_METHOD("get_max_value"), &MinMaxSlider::get_max_value);
	ClassDB::bind_method(D_METHOD("set_value", "value"), &MinMaxSlider::set_value);
	ClassDB::bind_method(D_METHOD("get_value"), &MinMaxSlider::get_value);
	ClassDB::bind_method(D_METHOD("set_value_no_signal", "value"), &MinMaxSlider::set_value_no_signal);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "low_limit"), "set_low_limit", "get_low_limit");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "high_limit"), "set_high_limit", "get_high_limit");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_value"), "set_min_value", "get_min_value");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "max_value"), "set_max_value", "get_max_value");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2, "value", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NONE), "set_value", "get_value");

	ADD_SIGNAL(MethodInfo("value_changed", PropertyInfo(Variant::VECTOR2, "value")));
}
