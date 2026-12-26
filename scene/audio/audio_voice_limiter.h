/**************************************************************************/
/*  audio_voice_limiter.h                                                 */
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

#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"

// Decides which of the playing 2D and 3D sounds are real voices and which are muted, when a limit is set in the project
// settings (audio/voices/max_real_voices, audio/voices/max_per_sound). Sorted by priority (0 is the most important),
// then by loudness at the listener. Muted voices keep playing silently, so they come back in time. With no limit set,
// nothing is muted and the players do not even report.
class AudioVoiceLimiter {
	struct Report {
		uint64_t id = 0;
		const void *sound = nullptr;
		int priority = 128;
		float loudness = 0.0f;
	};

	LocalVector<Report> reports;
	HashSet<uint64_t> muted;
	uint64_t frame = UINT64_MAX;

	void _decide();

public:
	static AudioVoiceLimiter *get_singleton();
	static void cleanup();

	// True if any limit is set.
	static bool is_enabled();

	// Called by a player in its audio update, with the loudness it computed. Returns true if the voice has to be muted.
	// `p_id` identifies the player and `p_sound` the sound (the stream).
	bool report(uint64_t p_id, const void *p_sound, int p_priority, float p_loudness);
	// A player that leaves the tree.
	static void forget_player(uint64_t p_id);
};
