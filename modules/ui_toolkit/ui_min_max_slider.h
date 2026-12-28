/**************************************************************************/
/*  ui_min_max_slider.h                                                   */
/**************************************************************************/

#pragma once

#include "scene/gui/control.h"

// A slider with two thumbs for a range, same role as Unity's MinMaxSlider. `value` is (min_value, max_value) and always
// stays inside [low_limit, high_limit]. Styled with USS: `background-color` is the track, `--fill-color` the range
// between the thumbs and `--thumb-color` the thumbs.
class MinMaxSlider : public Control {
	GDCLASS(MinMaxSlider, Control);

	float low_limit = 0.0f;
	float high_limit = 10.0f;
	float min_value = 0.0f;
	float max_value = 10.0f;

	Color track_color = Color(0.16f, 0.16f, 0.16f, 1);
	Color range_color = Color(0.23f, 0.47f, 0.73f, 1);
	Color thumb_color = Color(0.82f, 0.82f, 0.82f, 1);

	int dragging = -1; // 0 low thumb, 1 high thumb, 2 whole range
	float drag_grab = 0.0f;
	int focused_thumb = 0;

	float _to_position(float p_value) const;
	float _to_value(float p_position) const;
	float _thumb_size() const;
	void _set_range(float p_min, float p_max, bool p_emit);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void gui_input(const Ref<InputEvent> &p_event) override;
	virtual Size2 get_minimum_size() const override;

	void set_low_limit(float p_limit);
	float get_low_limit() const { return low_limit; }
	void set_high_limit(float p_limit);
	float get_high_limit() const { return high_limit; }
	void set_min_value(float p_value);
	float get_min_value() const { return min_value; }
	void set_max_value(float p_value);
	float get_max_value() const { return max_value; }
	void set_value(const Vector2 &p_value);
	Vector2 get_value() const { return Vector2(min_value, max_value); }
	void set_value_no_signal(const Vector2 &p_value);

	void set_colors(const Color &p_track, const Color &p_range, const Color &p_thumb);

	MinMaxSlider();
};
