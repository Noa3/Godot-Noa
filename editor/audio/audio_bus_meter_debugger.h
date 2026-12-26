/**************************************************************************/
/*  audio_bus_meter_debugger.h                                            */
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

#include "editor/debugger/editor_debugger_plugin.h"

// The peak levels of the audio buses as the running game reported them.
struct AudioBusMeters {
	// Meters of the game count as current for this long after the last message.
	static constexpr uint64_t FRESH_USEC = 400000;

	HashMap<String, PackedFloat32Array> peaks;
	uint64_t last_update_usec = 0;

	void clear();
	// p_buses as sent by the game: [[bus name, PackedFloat32Array of left/right peak in dB per channel], ...].
	void set_meters(const Array &p_buses, uint64_t p_now_usec);
	// The peak of one channel of a bus. False if the game reports nothing (no game is running, or all of it was
	// silent for a while), then the caller shows its own meters.
	bool get_peak(const String &p_bus, int p_channel, float &r_left, float &r_right, uint64_t p_now_usec) const;
};

// Receives the peak levels of the audio buses from the running game, so that the Audio panel can show them.
class AudioBusMeterDebugger : public EditorDebuggerPlugin {
	GDCLASS(AudioBusMeterDebugger, EditorDebuggerPlugin);

	inline static AudioBusMeterDebugger *singleton = nullptr;

	AudioBusMeters meters;

	void _session_started(int p_session);
	void _session_stopped();

public:
	virtual void setup_session(int p_idx) override;
	virtual bool capture(const String &p_message, const Array &p_data, int p_session) override;
	virtual bool has_capture(const String &p_capture) const override;

	const AudioBusMeters &get_meters() const { return meters; }

	static AudioBusMeterDebugger *get_singleton() { return singleton; }

	AudioBusMeterDebugger();
	~AudioBusMeterDebugger();
};
