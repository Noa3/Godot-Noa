/**************************************************************************/
/*  gpu_quirks.h                                                          */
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
#include "core/typedefs.h"

// Godot-Noa: decisions about graphics drivers that are known (or suspected) to break on ubershaders. Plain C++ without
// engine calls apart from String, so the rules can be tested without a GPU.
//
// An ubershader is the variant of a shader that can be used right away because it keeps all options as runtime
// branches. The engine compiles it ahead of time so the first frame does not wait for the optimized variant. On some
// Qualcomm Adreno 6xx drivers building such a pipeline crashes inside the driver's shader compiler (Adreno 650,
// compiler EV031.32.02.xx, Godot PR 119639) or fails with VK_ERROR_UNKNOWN (Adreno 660). Turning ubershaders off costs
// hitches on the first use of a material, never correctness.
namespace GpuQuirks {

// Project setting rendering/rendering_device/driver_quirks/ubershaders. Existing projects have no value and get
// UBERSHADERS_UPSTREAM, which is what Godot does: only the Adreno compiler version it knows is turned off. New projects get
// UBERSHADERS_AUTO. Both watch for failures and for dead runs, see RenderingDevice::_ubershader_quirks_initialize().
enum UbershaderMode {
	UBERSHADERS_UPSTREAM = 0,
	UBERSHADERS_ON = 1, // Never turn them off, not even after failures.
	UBERSHADERS_OFF = 2,
	UBERSHADERS_AUTO = 3, // Also off on the whole Adreno 6xx family.
};

// Returns the model number of a Qualcomm Adreno GPU from the device name ("Adreno (TM) 618" gives 618, "Adreno 642L"
// gives 642), or 0 when the name is not an Adreno name. Mesa's open driver reports "Turnip Adreno (TM) 618": that is a
// different driver stack, so it gives 0 as well.
inline int adreno_model(const String &p_device_name) {
	if (p_device_name.containsn("turnip")) {
		return 0;
	}
	int at = p_device_name.findn("adreno");
	if (at < 0) {
		return 0;
	}
	int i = at + 6;
	const int length = p_device_name.length();
	// Skip "(TM)", spaces and other separators up to the first digit.
	while (i < length && !is_digit(p_device_name[i])) {
		i++;
	}
	int model = 0;
	int digits = 0;
	while (i < length && is_digit(p_device_name[i]) && digits < 4) {
		model = model * 10 + (p_device_name[i] - '0');
		i++;
		digits++;
	}
	return model;
}

inline bool is_adreno_6xx(int p_model) {
	return p_model >= 600 && p_model < 700;
}

// What "Auto" adds for a device. The compiler version check (EV031.32.02.) comes from upstream and stays in the Vulkan
// driver; this adds the whole Adreno 6xx family, because the same compiler family builds all of them and the
// Galaxy A52 class (618/619) is not covered by that one version string.
inline bool auto_disable_ubershaders(bool p_is_qualcomm, const String &p_device_name) {
	return p_is_qualcomm && is_adreno_6xx(adreno_model(p_device_name));
}

// Whether a mode turns ubershaders off for a device, before any safety net acts. p_upstream_list is the Vulkan driver's own
// list (upstream's Adreno compiler version).
inline bool ubershaders_off_by_mode(int p_mode, bool p_upstream_list, bool p_is_qualcomm, const String &p_device_name) {
	if (p_mode == UBERSHADERS_OFF) {
		return true;
	}
	if (p_mode == UBERSHADERS_ON) {
		return false;
	}
	return p_upstream_list || (p_mode == UBERSHADERS_AUTO && auto_disable_ubershaders(p_is_qualcomm, p_device_name));
}

// Counts failed ubershader pipelines. A few failures are not a reason to give up (out of memory spikes, a broken
// material); a steady stream means the driver cannot build them.
struct UbershaderHealth {
	static constexpr uint32_t FAILURE_LIMIT = 8;

	uint32_t failures = 0;
	bool given_up = false;

	// Returns true exactly once: the call that reaches the limit.
	bool record(bool p_ok) {
		if (p_ok || given_up) {
			return false;
		}
		failures++;
		if (failures >= FAILURE_LIMIT) {
			given_up = true;
			return true;
		}
		return false;
	}
};

// Name of the section in user://godot_noa_gpu_quirks.cfg. The driver version (inside the pipeline cache UUID string)
// and the engine build are part of it: a driver or engine update gets a fresh chance.
inline String quirks_key(const String &p_device_name, const String &p_pipeline_cache_uuid, const String &p_engine_build) {
	return p_device_name.strip_edges() + "|" + p_pipeline_cache_uuid + "|" + p_engine_build;
}

// A run that ends while an ubershader pipeline is being built is not proof of a driver crash: Android ends background
// apps, and players close a game that loads slowly. So one such run changes nothing; only this many in a row do.
constexpr int DEATH_LIMIT = 3;

// A remembered "broken" verdict is only kept for a while. Nothing visible is lost while ubershaders are off (only a
// hitch on first use), but a wrong verdict must not last for good.
constexpr int64_t BROKEN_RETRY_SECONDS = 14 * 24 * 3600;

inline bool broken_verdict_active(bool p_broken, int64_t p_broken_at, int64_t p_now) {
	return p_broken && p_now >= p_broken_at && (p_now - p_broken_at) < BROKEN_RETRY_SECONDS;
}

// Consecutive runs that ended during an ubershader build, after this one. Returns true in r_give_up when it is too many.
inline int count_death(int p_deaths_before, bool &r_give_up) {
	const int deaths = p_deaths_before + 1;
	r_give_up = deaths >= DEATH_LIMIT;
	return deaths;
}

} // namespace GpuQuirks
