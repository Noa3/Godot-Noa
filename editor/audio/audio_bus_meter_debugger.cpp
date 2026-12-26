/**************************************************************************/
/*  audio_bus_meter_debugger.cpp                                          */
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

#include "audio_bus_meter_debugger.h"

#include "core/object/callable_mp.h"
#include "core/os/os.h"

void AudioBusMeterDebugger::setup_session(int p_idx) {
	Ref<EditorDebuggerSession> session = get_session(p_idx);
	ERR_FAIL_COND(session.is_null());
	session->connect("started", callable_mp(this, &AudioBusMeterDebugger::_session_started).bind(p_idx));
	session->connect("stopped", callable_mp(this, &AudioBusMeterDebugger::_session_stopped));
}

void AudioBusMeterDebugger::_session_started(int p_session) {
	meters.clear();
	Ref<EditorDebuggerSession> session = get_session(p_session);
	ERR_FAIL_COND(session.is_null());
	Array args = { true };
	session->send_message("audio_bus:meters_enable", args);
}

void AudioBusMeterDebugger::_session_stopped() {
	meters.clear();
}

bool AudioBusMeterDebugger::has_capture(const String &p_capture) const {
	return p_capture == "audio_bus";
}

bool AudioBusMeterDebugger::capture(const String &p_message, const Array &p_data, int p_session) {
	if (p_message != "audio_bus:meters") {
		return false;
	}
	ERR_FAIL_COND_V(p_data.is_empty(), true);
	meters.set_meters(p_data[0], OS::get_singleton()->get_ticks_usec());
	return true;
}

void AudioBusMeters::clear() {
	peaks.clear();
	last_update_usec = 0;
}

void AudioBusMeters::set_meters(const Array &p_buses, uint64_t p_now_usec) {
	peaks.clear();
	for (const Variant &entry : p_buses) {
		const Array bus = entry;
		if (bus.size() < 2) {
			continue;
		}
		peaks[bus[0]] = bus[1];
	}
	last_update_usec = p_now_usec;
}

bool AudioBusMeters::get_peak(const String &p_bus, int p_channel, float &r_left, float &r_right, uint64_t p_now_usec) const {
	if (last_update_usec == 0 || p_now_usec - last_update_usec > FRESH_USEC) {
		return false;
	}
	const HashMap<String, PackedFloat32Array>::ConstIterator it = peaks.find(p_bus);
	if (it == peaks.end() || p_channel < 0 || p_channel * 2 + 1 >= it->value.size()) {
		return false;
	}
	r_left = it->value[p_channel * 2];
	r_right = it->value[p_channel * 2 + 1];
	return true;
}

AudioBusMeterDebugger::AudioBusMeterDebugger() {
	singleton = this;
}

AudioBusMeterDebugger::~AudioBusMeterDebugger() {
	if (singleton == this) {
		singleton = nullptr;
	}
}
