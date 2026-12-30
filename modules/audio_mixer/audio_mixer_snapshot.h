/**************************************************************************/
/*  audio_mixer_snapshot.h                                                */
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

#include "core/io/resource.h"

// A named set of mixer values (bus volumes, mutes, effect settings) that can be applied at once or blended
// into the running mixer. The keys of `values` are mixer targets, see AudioMixer.
class AudioMixerSnapshot : public Resource {
	GDCLASS(AudioMixerSnapshot, Resource);

	Dictionary values;

protected:
	static void _bind_methods();

public:
	void set_values(const Dictionary &p_values);
	Dictionary get_values() const;

	void set_value(const String &p_target, const Variant &p_value);
	Variant get_value(const String &p_target, const Variant &p_default = Variant()) const;
	bool has_value(const String &p_target) const;
	void erase_value(const String &p_target);
	PackedStringArray get_targets() const;

	void capture_bus(const StringName &p_bus, bool p_include_effects = true);
	void capture_all(bool p_include_effects = true);
	void apply(double p_time = 0.0);
};
