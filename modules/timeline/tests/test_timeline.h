/**************************************************************************/
/*  test_timeline.h                                                       */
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

#include "../timeline_asset.h"

#include "tests/test_macros.h"

namespace TestTimeline {

// A stream of a fixed length, without any audio data.
class FixedLengthStream : public AudioStream {
	GDCLASS(FixedLengthStream, AudioStream);

public:
	virtual Ref<AudioStreamPlayback> instantiate_playback() override { return Ref<AudioStreamPlayback>(); }
	virtual double get_length() const override { return 4.0; }
};

static Ref<TimelineClip> make_clip(double p_start, double p_duration) {
	Ref<TimelineClip> clip;
	clip.instantiate();
	clip->set_start(p_start);
	clip->set_duration(p_duration);
	return clip;
}

static Ref<TimelineTrack> make_track(TimelineTrack::TrackType p_type, const NodePath &p_target, const Ref<TimelineClip> &p_clip) {
	Ref<TimelineTrack> track;
	track.instantiate();
	track->set_track_type(p_type);
	track->set_target(p_target);
	TypedArray<TimelineClip> clips;
	clips.push_back(p_clip);
	track->set_clips(clips);
	return track;
}

TEST_CASE("[TimelineAsset] duration is the end of the last clip") {
	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(make_track(TimelineTrack::TRACK_ACTIVATION, NodePath("A"), make_clip(1, 2)));
	tracks.push_back(make_track(TimelineTrack::TRACK_ACTIVATION, NodePath("B"), make_clip(4, 1.5)));
	asset->set_tracks(tracks);
	CHECK(asset->get_duration() == doctest::Approx(5.5));
	CHECK(asset->compile()->get_length() == doctest::Approx(5.5));
}

TEST_CASE("[TimelineAsset] activation track toggles visibility") {
	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(make_track(TimelineTrack::TRACK_ACTIVATION, NodePath("Enemy"), make_clip(1, 2)));
	asset->set_tracks(tracks);

	Ref<Animation> anim = asset->compile();
	REQUIRE(anim->get_track_count() == 1);
	CHECK(anim->track_get_path(0) == NodePath("Enemy:visible"));
	CHECK(anim->value_track_get_update_mode(0) == Animation::UPDATE_CONTINUOUS);
	CHECK(anim->value_track_interpolate(0, 0.5) == Variant(false));
	CHECK(anim->value_track_interpolate(0, 1.5) == Variant(true));
	CHECK(anim->value_track_interpolate(0, 3.5) == Variant(false));
}

TEST_CASE("[TimelineAsset] adjacent activation clips stay active") {
	Ref<TimelineTrack> track = make_track(TimelineTrack::TRACK_ACTIVATION, NodePath("X"), make_clip(0, 1));
	TypedArray<TimelineClip> clips = track->get_clips();
	clips.push_back(make_clip(1, 1));
	track->set_clips(clips);
	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(track);
	asset->set_tracks(tracks);

	Ref<Animation> anim = asset->compile();
	CHECK(anim->value_track_interpolate(0, 1.0) == Variant(true));
	CHECK(anim->value_track_interpolate(0, 1.9) == Variant(true));
	CHECK(anim->value_track_interpolate(0, 2.5) == Variant(false));
}

TEST_CASE("[TimelineAsset] animation clip is retargeted, shifted and cut") {
	Ref<Animation> src;
	src.instantiate();
	src->set_length(2.0);
	int t = src->add_track(Animation::TYPE_VALUE);
	src->track_set_path(t, NodePath(".:position"));
	src->track_insert_key(t, 0.0, Vector2(0, 0));
	src->track_insert_key(t, 2.0, Vector2(20, 0));

	// Play seconds 0.5 to 1.5 of the animation, starting at 10 s on the timeline.
	Ref<TimelineClip> clip = make_clip(10, 1);
	clip->set_animation(src);
	clip->set_animation_offset(0.5);

	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(make_track(TimelineTrack::TRACK_ANIMATION, NodePath("Player/Sprite"), clip));
	asset->set_tracks(tracks);

	Ref<Animation> anim = asset->compile();
	REQUIRE(anim->get_track_count() == 1);
	CHECK(anim->track_get_path(0) == NodePath("Player/Sprite:position"));
	CHECK(anim->get_length() == doctest::Approx(11));
	Vector2 start_pos = anim->value_track_interpolate(0, 10.0);
	Vector2 end_pos = anim->value_track_interpolate(0, 11.0);
	CHECK(start_pos.x == doctest::Approx(5));
	CHECK(end_pos.x == doctest::Approx(15));
}

TEST_CASE("[TimelineAsset] signal track calls the method at the clip start") {
	Ref<TimelineClip> clip = make_clip(1.5, 0.1);
	clip->set_method("hit");
	Array args;
	args.push_back(7);
	clip->set_arguments(args);
	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(make_track(TimelineTrack::TRACK_SIGNAL, NodePath("Target"), clip));
	asset->set_tracks(tracks);
	Ref<Animation> anim = asset->compile();
	REQUIRE(anim->get_track_count() == 1);
	CHECK(anim->track_get_type(0) == Animation::TYPE_METHOD);
	CHECK(anim->track_get_path(0) == NodePath("Target"));
	REQUIRE(anim->track_get_key_count(0) == 1);
	CHECK(anim->track_get_key_time(0, 0) == doctest::Approx(1.5));
	CHECK(anim->method_track_get_name(0, 0) == StringName("hit"));
	CHECK(anim->method_track_get_params(0, 0)[0] == Variant(7));
}

TEST_CASE("[TimelineAsset] audio track cuts the stream to the clip") {
	Ref<FixedLengthStream> stream;
	stream.instantiate();
	Ref<TimelineClip> clip = make_clip(2.0, 1.0);
	clip->set_audio(stream);
	clip->set_animation_offset(0.5);
	Ref<TimelineAsset> asset;
	asset.instantiate();
	TypedArray<TimelineTrack> tracks;
	tracks.push_back(make_track(TimelineTrack::TRACK_AUDIO, NodePath("Player"), clip));
	asset->set_tracks(tracks);
	Ref<Animation> anim = asset->compile();
	REQUIRE(anim->get_track_count() == 1);
	CHECK(anim->track_get_type(0) == Animation::TYPE_AUDIO);
	REQUIRE(anim->track_get_key_count(0) == 1);
	CHECK(anim->track_get_key_time(0, 0) == doctest::Approx(2.0));
	CHECK(anim->audio_track_get_key_start_offset(0, 0) == doctest::Approx(0.5));
	CHECK(anim->audio_track_get_key_end_offset(0, 0) == doctest::Approx(2.5));
}

} // namespace TestTimeline
