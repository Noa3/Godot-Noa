/**************************************************************************/
/*  audio_voice_limiter.cpp                                               */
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

#include "audio_voice_limiter.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/templates/hash_map.h"

static AudioVoiceLimiter *singleton = nullptr;

AudioVoiceLimiter *AudioVoiceLimiter::get_singleton() {
	if (!singleton) {
		singleton = memnew(AudioVoiceLimiter);
	}
	return singleton;
}

void AudioVoiceLimiter::cleanup() {
	if (singleton) {
		memdelete(singleton);
		singleton = nullptr;
	}
}

bool AudioVoiceLimiter::is_enabled() {
	return int(GLOBAL_GET_CACHED(int, "audio/voices/max_real_voices")) > 0 || int(GLOBAL_GET_CACHED(int, "audio/voices/max_per_sound")) > 0;
}

void AudioVoiceLimiter::_decide() {
	const int max_voices = GLOBAL_GET_CACHED(int, "audio/voices/max_real_voices");
	const int max_per_sound = GLOBAL_GET_CACHED(int, "audio/voices/max_per_sound");

	// A voice that is real now stays real unless it is clearly quieter than the one that would replace it. Otherwise two
	// voices of the same loudness would take turns every frame.
	const float keep_bonus = 1.4f;

	struct Entry {
		uint64_t id;
		const void *sound;
		int priority;
		float score;
	};
	LocalVector<Entry> entries;
	entries.reserve(reports.size());
	for (const Report &r : reports) {
		if (r.loudness <= 0.0f) {
			continue; // Silent anyway.
		}
		entries.push_back({ r.id, r.sound, r.priority, r.loudness * (muted.has(r.id) ? 1.0f : keep_bonus) });
	}
	struct EntryComparator {
		bool operator()(const Entry &p_a, const Entry &p_b) const {
			if (p_a.priority != p_b.priority) {
				return p_a.priority < p_b.priority;
			}
			if (p_a.score != p_b.score) {
				return p_a.score > p_b.score;
			}
			return p_a.id < p_b.id;
		}
	};
	entries.sort_custom<EntryComparator>();

	HashSet<uint64_t> new_muted;
	HashMap<const void *, int> per_sound;
	int real = 0;
	for (const Entry &e : entries) {
		bool keep = max_voices <= 0 || real < max_voices;
		if (keep && max_per_sound > 0) {
			int &count = per_sound[e.sound];
			if (count >= max_per_sound) {
				keep = false;
			} else {
				count++;
			}
		}
		if (keep) {
			real++;
		} else {
			new_muted.insert(e.id);
		}
	}
	muted = new_muted;
	reports.clear();
}

bool AudioVoiceLimiter::report(uint64_t p_id, const void *p_sound, int p_priority, float p_loudness) {
	const uint64_t now = Engine::get_singleton()->get_physics_frames();
	if (now != frame) {
		// First report of a new frame: decide with what the last frame reported.
		if (frame != UINT64_MAX) {
			_decide();
		}
		frame = now;
	}
	Report r;
	r.id = p_id;
	r.sound = p_sound;
	r.priority = p_priority;
	r.loudness = p_loudness;
	reports.push_back(r);
	return muted.has(p_id);
}

void AudioVoiceLimiter::forget_player(uint64_t p_id) {
	if (singleton) {
		singleton->muted.erase(p_id);
	}
}
