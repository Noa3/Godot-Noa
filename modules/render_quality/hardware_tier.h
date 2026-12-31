/**************************************************************************/
/*  hardware_tier.h                                                       */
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

#include "core/string/ustring.h"

// Picks a first quality level for a device from what the engine knows about it (graphics card type and memory,
// renderer, RAM, CPU cores, platform). Plain C++ without engine calls, so it can be tested on its own
// (tests/test_hardware_tier.h). The thresholds are a first guess made before any measurement on weak hardware, and
// are meant to be moved once the quality levels have been measured on integrated graphics and phones
// (tools/godot-noa/bench/frame_cost/run.py --only levels).
class HardwareTier {
public:
	enum Method {
		METHOD_FORWARD_PLUS,
		METHOD_MOBILE,
		METHOD_COMPATIBILITY,
	};

	enum Device {
		DEVICE_UNKNOWN, // Not reported (for example the Compatibility renderer).
		DEVICE_INTEGRATED,
		DEVICE_DISCRETE,
		DEVICE_SOFTWARE, // A software rasterizer or a virtual device.
	};

	// The same numbers as RenderQuality::Level (checked there), so the result can be used without a mapping.
	enum Level {
		LEVEL_LOW = 1,
		LEVEL_MEDIUM = 2,
		LEVEL_HIGH = 3,
		LEVEL_ULTRA = 4,
	};

	struct Info {
		Method method = METHOD_FORWARD_PLUS;
		Device device = DEVICE_UNKNOWN;
		int64_t video_memory_mb = 0; // Largest device-local heap, 0 when the driver does not say.
		int64_t ram_mb = 0; // Physical RAM, 0 when unknown.
		int cores = 0; // Logical processors, 0 when unknown.
		bool mobile_os = false; // Android, iOS.
		bool web = false;
	};

	// Returns a Level and, if given, the reason in short words for the log and for a settings screen.
	static int recommend(const Info &p_info, String *r_reason = nullptr) {
		String reason;
		int level = _recommend(p_info, reason);

		// A game on a machine with very little RAM stays at Low, whatever the graphics card is.
		if (p_info.ram_mb > 0 && p_info.ram_mb < 3500 && level > LEVEL_LOW) {
			level = LEVEL_LOW;
			reason = "less than 4 GB of RAM";
		}
		// The Mobile and Compatibility renderers have no screen-space effects or SDFGI: Ultra would only add cost.
		if (p_info.method != METHOD_FORWARD_PLUS && level > LEVEL_HIGH) {
			level = LEVEL_HIGH;
		}
		if (r_reason) {
			*r_reason = reason;
		}
		return level;
	}

private:
	static int _recommend(const Info &p_info, String &r_reason) {
		if (p_info.device == DEVICE_SOFTWARE) {
			r_reason = "software rendering";
			return LEVEL_LOW;
		}
		if (p_info.web) {
			r_reason = "web export";
			return LEVEL_LOW;
		}
		if (p_info.mobile_os) {
			// A recent phone with plenty of RAM and cores can carry Medium; the rest stays at Low.
			if (p_info.method == METHOD_MOBILE && p_info.ram_mb >= 7000 && p_info.cores >= 8) {
				r_reason = "phone with 8 GB or more RAM";
				return LEVEL_MEDIUM;
			}
			r_reason = "phone";
			return LEVEL_LOW;
		}
		switch (p_info.device) {
			case DEVICE_DISCRETE: {
				if (p_info.video_memory_mb <= 0) {
					r_reason = "dedicated graphics card, memory unknown";
					return LEVEL_MEDIUM;
				}
				if (p_info.video_memory_mb >= 11000) {
					r_reason = "dedicated graphics card with 12 GB or more";
					return LEVEL_ULTRA;
				}
				if (p_info.video_memory_mb >= 7500) {
					r_reason = "dedicated graphics card with 8 GB or more";
					return LEVEL_HIGH;
				}
				if (p_info.video_memory_mb >= 3500) {
					r_reason = "dedicated graphics card with 4 GB or more";
					return LEVEL_MEDIUM;
				}
				r_reason = "dedicated graphics card with less than 4 GB";
				return LEVEL_LOW;
			}
			case DEVICE_INTEGRATED: {
				// RAM and cores say nothing about the speed of the graphics part: the iGPU of a 16-core desktop CPU
				// (2 compute units) needed 26 ms indoors even at Low in Forward+ (measured). Only the Mobile renderer,
				// which is much cheaper, keeps Medium on a large machine.
				if (p_info.method == METHOD_MOBILE && p_info.ram_mb >= 15000 && p_info.cores >= 8) {
					r_reason = "integrated graphics with the Mobile renderer, 16 GB or more RAM and 8 or more cores";
					return LEVEL_MEDIUM;
				}
				r_reason = "integrated graphics";
				return LEVEL_LOW;
			}
			default:
				break;
		}
		// Not known: the middle level is the safe guess on a desktop.
		r_reason = "graphics card not reported";
		return LEVEL_MEDIUM;
	}
};
