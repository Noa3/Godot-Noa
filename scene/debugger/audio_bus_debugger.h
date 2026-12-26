/**************************************************************************/
/*  audio_bus_debugger.h                                                  */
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

#ifdef DEBUG_ENABLED

#include "core/error/error_list.h"
#include "core/string/ustring.h"
#include "core/variant/array.h"

// Lets the editor show the level meters of the running game in the Audio panel.
// The game sends the peak level of every audio bus about 20 times per second ("audio_bus:meters") once the
// editor has asked for it ("audio_bus:meters_enable").
class AudioBusDebugger {
	inline static bool meters_enabled = false;
	inline static uint64_t last_send_usec = 0;
	inline static bool last_was_silent = false;

	static Error _parse_message(void *p_user, const String &p_msg, const Array &p_args, bool &r_captured);
	static void _idle();

public:
	// The message data: an array of [bus name, PackedFloat32Array of left/right peak in dB for every channel].
	// A channel that plays nothing has -100 dB. r_silent is true if no channel is louder than -80 dB.
	static Array make_meters(bool &r_silent);

	static void initialize();
};

#endif // DEBUG_ENABLED
