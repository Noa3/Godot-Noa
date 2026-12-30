/**************************************************************************/
/*  hdr_calibration.h                                                     */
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

#include "scene/gui/control.h"
#include "servers/display/display_server_enums.h"

// A full screen panel that lets the player calibrate HDR output: how bright the display really gets (peak
// luminance) and how bright "white" on paper should be (reference luminance). The numbers are the same ones the
// operating system reports and that DisplayServer.window_set_hdr_output_max_luminance() and
// window_set_hdr_output_reference_luminance() take, so a game can keep them in its settings.
//
// The panel draws colors above 1.0, so it needs HDR output (Window.hdr_output_requested) and a viewport that keeps
// them (the project setting rendering/viewport/hdr_2d). Without HDR it still works and says so.
class HDRCalibration : public Control {
	GDCLASS(HDRCalibration, Control);

public:
	enum Section {
		SECTION_PEAK,
		SECTION_PAPER_WHITE,
		SECTION_MAX,
	};

	// Brightness steps of the peak test in nits (cd/m²), from SDR-like to the brightest consumer displays.
	static const int PEAK_STEP_COUNT = 9;
	static const float PEAK_STEPS[PEAK_STEP_COUNT];

	static constexpr float MIN_REFERENCE_LUMINANCE = 80.0f;
	static constexpr float MAX_REFERENCE_LUMINANCE = 500.0f;

private:
	float reference_luminance = -1.0f; // Nits, negative = use what the operating system reports.
	float max_luminance = -1.0f; // Nits, negative = use what the operating system reports.
	bool auto_apply = true;
	Section section = SECTION_PEAK;
	bool connected_to_window = false;

	void _on_output_changed();
	void _connect_window();
	void _disconnect_window();
	DisplayServerEnums::WindowID _get_window_id() const;

	float _get_shown_reference() const;
	float _get_shown_max() const;
	int _get_peak_step_index() const;
	void _adjust(int p_direction, bool p_fine);
	void _changed();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	virtual void gui_input(const Ref<InputEvent> &p_event) override;

public:
	void set_reference_luminance(float p_nits);
	float get_reference_luminance() const { return reference_luminance; }
	void set_max_luminance(float p_nits);
	float get_max_luminance() const { return max_luminance; }
	void set_auto_apply(bool p_enabled);
	bool is_auto_apply() const { return auto_apply; }
	void set_section(Section p_section);
	Section get_section() const { return section; }

	// Pushes the chosen values to the window this panel is in. Negative values go back to the system's.
	void apply_settings();
	void reset_to_system();
	bool is_hdr_output_active() const;
	// The linear colour value (1.0 = reference white) that shows p_nits on the current screen settings.
	float get_linear_value_for_nits(float p_nits) const;

	Error save_settings(const String &p_path) const;
	Error load_settings(const String &p_path);

	HDRCalibration();
};

VARIANT_ENUM_CAST(HDRCalibration::Section);
