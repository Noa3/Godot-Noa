/**************************************************************************/
/*  unity_audio_mixer.h                                                   */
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
#include "core/templates/hash_map.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "servers/audio/audio_bus_layout.h"

// Converts a Unity ".mixer" file (AudioMixerController with groups, effects and snapshots) into Godot audio buses.
//
// Groups become buses (a child group sends to its parent, like in Unity). The built-in effects that have a
// Godot counterpart are converted, the others are reported in the warnings. The values of the snapshot that
// Unity starts with become the values of the buses; every snapshot also comes out as a list of mixer targets
// (see AudioMixer in the audio_mixer module, for example "Music/volume_db") that can be turned into an
// AudioMixerSnapshot. Exposed parameters become named mixer targets.
class UnityAudioMixer {
public:
	struct Snapshot {
		String name;
		Dictionary values; // Mixer target (for example "Music/effect/0/cutoff_hz") to value.
	};

	struct Result {
		Ref<AudioBusLayout> layout;
		Vector<Snapshot> snapshots;
		Dictionary exposed_parameters; // Parameter name to mixer target.
		Dictionary group_buses; // fileID of a group (String) to the name of its bus.
		Vector<String> warnings;
	};

	static Error convert_text(const String &p_text, Result &r_result);
	static Error convert_file(const String &p_path, Result &r_result);

	// The bus that belongs to a group of the mixer file at p_path (a res:// path), for an AudioSource that plays
	// through that group. Empty if the file or the group is not found. The result of a file is kept.
	static String get_bus_name(const String &p_path, int64_t p_group_file_id);
	// True when the mixer file converted (its groups are known).
	static bool has_mixer(const String &p_path);
};
