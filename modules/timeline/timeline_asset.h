/**************************************************************************/
/*  timeline_asset.h                                                      */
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
#include "core/variant/typed_array.h"
#include "scene/resources/animation.h"
#include "scene/resources/audio/audio_stream.h"

// A clip on a track: a time range, and for animation tracks the animation that plays in it.
class TimelineClip : public Resource {
	GDCLASS(TimelineClip, Resource);

	double start = 0.0;
	double duration = 1.0;
	Ref<Animation> animation;
	double animation_offset = 0.0;
	Ref<AudioStream> audio;
	StringName method;
	Array arguments;

protected:
	static void _bind_methods();

public:
	void set_start(double p_start);
	double get_start() const { return start; }
	void set_duration(double p_duration);
	double get_duration() const { return duration; }
	double get_end() const { return start + duration; }
	void set_animation(const Ref<Animation> &p_animation);
	Ref<Animation> get_animation() const { return animation; }
	void set_animation_offset(double p_offset);
	double get_animation_offset() const { return animation_offset; }
	// Audio tracks: the stream that plays in the clip, starting at animation_offset seconds into it.
	void set_audio(const Ref<AudioStream> &p_audio);
	Ref<AudioStream> get_audio() const { return audio; }
	// Signal tracks: the method that is called on the track's target at the clip's start.
	void set_method(const StringName &p_method);
	StringName get_method() const { return method; }
	void set_arguments(const Array &p_arguments);
	Array get_arguments() const { return arguments; }
};

// A track targets one node (path relative to the parent of the Timeline node) and holds clips.
class TimelineTrack : public Resource {
	GDCLASS(TimelineTrack, Resource);

public:
	enum TrackType {
		TRACK_ACTIVATION,
		TRACK_ANIMATION,
		TRACK_AUDIO,
		TRACK_SIGNAL,
	};

private:
	TrackType type = TRACK_ACTIVATION;
	NodePath target;
	TypedArray<TimelineClip> clips;

protected:
	static void _bind_methods();

public:
	void set_track_type(TrackType p_type);
	TrackType get_track_type() const { return type; }
	void set_target(const NodePath &p_target);
	NodePath get_target() const { return target; }
	void set_clips(const TypedArray<TimelineClip> &p_clips);
	TypedArray<TimelineClip> get_clips() const { return clips; }
	double get_end() const;
};

VARIANT_ENUM_CAST(TimelineTrack::TrackType);

class TimelineAsset : public Resource {
	GDCLASS(TimelineAsset, Resource);

	TypedArray<TimelineTrack> tracks;

	static NodePath _retarget(const NodePath &p_target, const NodePath &p_source);
	static void _compile_activation(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out);
	static void _compile_animation(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out);
	static void _compile_audio(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out);
	static void _compile_signal(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out);

protected:
	static void _bind_methods();

public:
	void set_tracks(const TypedArray<TimelineTrack> &p_tracks);
	TypedArray<TimelineTrack> get_tracks() const { return tracks; }
	double get_duration() const;
	// Bakes all tracks into one Animation. Track paths are relative to the parent of the Timeline node.
	Ref<Animation> compile() const;
};
