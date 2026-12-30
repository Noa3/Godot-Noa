/**************************************************************************/
/*  audio_bus_debugger.cpp                                                */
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

#ifdef DEBUG_ENABLED

#include "audio_bus_debugger.h"

#include "core/debugger/engine_debugger.h"
#include "core/os/os.h"
#include "scene/main/scene_tree.h"
#include "servers/audio/audio_server.h"

static constexpr float METER_FLOOR_DB = -100.0f;
// Quieter than this counts as silence, nothing to show.
static constexpr float METER_SILENT_DB = -80.0f;
static constexpr uint64_t METER_INTERVAL_USEC = 50000;

Array AudioBusDebugger::make_meters(bool &r_silent) {
	r_silent = true;
	Array buses;
	AudioServer *server = AudioServer::get_singleton();
	if (!server) {
		return buses;
	}
	for (int i = 0; i < server->get_bus_count(); i++) {
		PackedFloat32Array peaks;
		for (int channel = 0; channel < server->get_bus_channels(i); channel++) {
			if (server->is_bus_channel_active(i, channel)) {
				const float left = server->get_bus_peak_volume_left_db(i, channel);
				const float right = server->get_bus_peak_volume_right_db(i, channel);
				if (MAX(left, right) > METER_SILENT_DB) {
					r_silent = false;
				}
				peaks.push_back(left);
				peaks.push_back(right);
			} else {
				peaks.push_back(METER_FLOOR_DB);
				peaks.push_back(METER_FLOOR_DB);
			}
		}
		Array bus = { String(server->get_bus_name(i)), peaks };
		buses.push_back(bus);
	}
	return buses;
}

void AudioBusDebugger::_idle() {
	if (!meters_enabled || !EngineDebugger::is_active()) {
		return;
	}
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	if (now - last_send_usec < METER_INTERVAL_USEC) {
		return;
	}
	last_send_usec = now;

	bool silent = true;
	Array buses = make_meters(silent);
	// Nothing to show twice in a row: the editor lets the meters fall by itself.
	if (silent && last_was_silent) {
		return;
	}
	last_was_silent = silent;
	Array data = { buses };
	EngineDebugger::get_singleton()->send_message("audio_bus:meters", data);
}

Error AudioBusDebugger::_parse_message(void *p_user, const String &p_msg, const Array &p_args, bool &r_captured) {
	r_captured = true;
	if (p_msg == "meters_enable") {
		ERR_FAIL_COND_V(p_args.is_empty(), ERR_INVALID_DATA);
		meters_enabled = p_args[0];
		last_was_silent = false;
		return OK;
	}
	r_captured = false;
	return OK;
}

void AudioBusDebugger::initialize() {
	if (!EngineDebugger::is_active()) {
		return;
	}
	EngineDebugger::register_message_capture("audio_bus", EngineDebugger::Capture(nullptr, _parse_message));
	SceneTree::add_idle_callback(&_idle);
}

#endif // DEBUG_ENABLED
