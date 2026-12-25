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

#include "../timeline.h"
#include "../timeline_asset.h"

#include "core/object/message_queue.h"
#include "scene/animation/animation_player.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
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

// A node that records which of its methods the timeline called.
class SignalTarget : public Node {
	GDCLASS(SignalTarget, Node);

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("first"), &SignalTarget::first);
		ClassDB::bind_method(D_METHOD("second"), &SignalTarget::second);
		ClassDB::bind_method(D_METHOD("touched"), &SignalTarget::touched);
	}

public:
	Vector<String> calls;
	void first() { calls.push_back("first"); }
	void second() { calls.push_back("second"); }
	int touches = 0;
	void touched() { touches++; }
};

// A parent node with a target and a timeline that has two signal clips at 1 s and 3 s.
struct SignalFixture {
	Node *parent = nullptr;
	SignalTarget *target = nullptr;
	Timeline *timeline = nullptr;

	SignalFixture() {
		static bool registered = false;
		if (!registered) {
			ClassDB::register_class<SignalTarget>();
			registered = true;
		}
		parent = memnew(Node);
		target = memnew(SignalTarget);
		target->set_name("Target");
		parent->add_child(target);
		timeline = memnew(Timeline);
		parent->add_child(timeline);
		SceneTree::get_singleton()->get_root()->add_child(parent);

		TypedArray<TimelineClip> clips;
		Ref<TimelineClip> a = make_clip(1.0, 0.1);
		a->set_method("first");
		clips.push_back(a);
		Ref<TimelineClip> b = make_clip(3.0, 0.1);
		b->set_method("second");
		clips.push_back(b);
		Ref<TimelineTrack> track;
		track.instantiate();
		track->set_track_type(TimelineTrack::TRACK_SIGNAL);
		track->set_target(NodePath("Target"));
		track->set_clips(clips);
		Ref<TimelineAsset> asset;
		asset.instantiate();
		TypedArray<TimelineTrack> tracks;
		tracks.push_back(track);
		asset->set_tracks(tracks);
		timeline->set_asset(asset);
	}

	~SignalFixture() {
		memdelete(parent);
	}

	void settle() {
		MessageQueue::get_singleton()->flush();
	}
};

TEST_CASE("[SceneTree][Timeline] seeking never calls signal clips") {
	SignalFixture f;
	f.timeline->seek(1.5);
	f.timeline->seek(1.9);
	f.timeline->seek(3.5);
	for (double t = 0.0; t <= 3.0; t += 0.05) {
		f.timeline->seek(t);
	}
	f.settle();
	CHECK(f.target->calls.is_empty());
	CHECK(f.timeline->get_time() == doctest::Approx(3.0).epsilon(0.01));
}

TEST_CASE("[SceneTree][Timeline] playing past a signal clip calls it once") {
	SignalFixture f;
	f.timeline->play();
	for (int i = 0; i < 5; i++) {
		SceneTree::get_singleton()->process(0.5);
		f.settle();
	}
	CHECK(f.target->calls.size() == 1);
	CHECK(f.target->calls[0] == "first");
	// Jumping while playing does not make up for skipped signals.
	f.timeline->seek(3.5);
	f.settle();
	CHECK(f.target->calls.size() == 1);
}

TEST_CASE("[SceneTree][Timeline] seeking while playing keeps the animation caches (audio keeps playing)") {
	SignalFixture f;
	AnimationPlayer *ap = Object::cast_to<AnimationPlayer>(f.timeline->get_child(0, true));
	REQUIRE(ap != nullptr);
	Ref<Animation> anim = ap->get_animation("timeline");
	REQUIRE(anim.is_valid());
	anim->connect("changed", Callable(f.target, "touched"));
	f.timeline->play();
	SceneTree::get_singleton()->process(0.1);
	f.timeline->seek(1.6);
	f.timeline->seek(0.2);
	f.timeline->seek(2.5);
	f.settle();
	// Changing the animation would clear the mixer caches and stop audio that is playing.
	CHECK(f.target->touches == 0);
	CHECK(f.timeline->is_playing());
	CHECK(f.target->calls.is_empty());
	SceneTree::get_singleton()->process(0.6);
	f.settle();
	CHECK(f.target->calls.size() == 1);
	CHECK(f.target->calls[0] == "second");
}

TEST_CASE("[SceneTree][Timeline] tracks with a wrong target are reported") {
	SignalFixture f;
	CHECK(f.timeline->get_missing_targets().is_empty());

	Ref<TimelineAsset> asset = f.timeline->get_asset();
	TypedArray<TimelineTrack> tracks = asset->get_tracks();
	Ref<TimelineTrack> wrong = make_track(TimelineTrack::TRACK_AUDIO, NodePath("../Sfx"), make_clip(0, 1));
	tracks.push_back(wrong);
	Ref<TimelineTrack> wrong_type = make_track(TimelineTrack::TRACK_AUDIO, NodePath("Target"), make_clip(0, 1));
	tracks.push_back(wrong_type);
	asset->set_tracks(tracks);
	PackedStringArray problems = f.timeline->get_missing_targets();
	REQUIRE(problems.size() == 2);
	CHECK(problems[0].begins_with("track 2:"));
	CHECK(problems[1].contains("not an AudioStreamPlayer"));
}

} // namespace TestTimeline
