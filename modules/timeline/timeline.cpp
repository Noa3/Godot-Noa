/**************************************************************************/
/*  timeline.cpp                                                          */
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

#include "timeline.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/animation/animation_player.h"
#include "scene/resources/animation_library.h"

#define TIMELINE_ANIMATION SNAME("timeline")

void Timeline::_rebuild() {
	if (!player) {
		return;
	}
	if (player->has_animation_library(StringName())) {
		player->remove_animation_library(StringName());
	}
	if (asset.is_null()) {
		return;
	}
	Ref<Animation> anim = asset->compile();
	anim->set_loop_mode(loop ? Animation::LOOP_LINEAR : Animation::LOOP_NONE);
	Ref<AnimationLibrary> library;
	library.instantiate();
	// Signal clips are not called by the animation directly: they go through _timeline_fire(), which
	// ignores them while the position is set by seek(). (Muting the tracks instead would rebuild the
	// animation caches and stop audio that is playing.)
	for (int t = 0; t < anim->get_track_count(); t++) {
		if (anim->track_get_type(t) != Animation::TYPE_METHOD) {
			continue;
		}
		const String target = String(anim->track_get_path(t));
		for (int k = 0; k < anim->track_get_key_count(t); k++) {
			Dictionary key = anim->track_get_key_value(t, k);
			Array args;
			args.push_back(target);
			args.push_back(key.get("method", StringName()));
			args.push_back(key.get("args", Array()));
			Dictionary relay;
			relay["method"] = SNAME("_timeline_fire");
			relay["args"] = args;
			anim->track_set_key_value(t, k, relay);
		}
		anim->track_set_path(t, NodePath(get_name()));
	}
	library->add_animation(TIMELINE_ANIMATION, anim);
	player->add_animation_library(StringName(), library);
	player->set_speed_scale(speed_scale);
}

void Timeline::_animation_finished(const StringName &p_name) {
	emit_signal(SNAME("finished"));
}

void Timeline::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_PATH_RENAMED: {
			_rebuild();
		} break;
		case NOTIFICATION_READY: {
			player = memnew(AnimationPlayer);
			// Track paths are relative to the parent of this node (like AnimationPlayer.root_node).
			player->set_root_node(NodePath("../.."));
			player->set_callback_mode_method(AnimationMixer::ANIMATION_CALLBACK_MODE_METHOD_IMMEDIATE);
			add_child(player, false, INTERNAL_MODE_FRONT);
			player->connect("animation_finished", callable_mp(this, &Timeline::_animation_finished));
			_rebuild();
			if (autoplay && !Engine::get_singleton()->is_editor_hint()) {
				play();
			}
		} break;
	}
}

void Timeline::set_asset(const Ref<TimelineAsset> &p_asset) {
	if (asset.is_valid()) {
		asset->disconnect_changed(callable_mp(this, &Timeline::_rebuild));
	}
	asset = p_asset;
	if (asset.is_valid()) {
		asset->connect_changed(callable_mp(this, &Timeline::_rebuild));
	}
	_rebuild();
}

void Timeline::set_autoplay(bool p_autoplay) {
	autoplay = p_autoplay;
}

void Timeline::set_loop(bool p_loop) {
	loop = p_loop;
	_rebuild();
}

void Timeline::set_speed_scale(float p_speed) {
	speed_scale = p_speed;
	if (player) {
		player->set_speed_scale(speed_scale);
	}
}

void Timeline::play(bool p_from_start) {
	ERR_FAIL_NULL_MSG(player, "The Timeline is not inside the scene tree yet.");
	if (asset.is_null()) {
		return;
	}
	for (const String &problem : get_missing_targets()) {
		WARN_PRINT(vformat("Timeline \"%s\": %s", get_name(), problem));
	}
	if (p_from_start || player->get_assigned_animation() != TIMELINE_ANIMATION) {
		player->play(TIMELINE_ANIMATION);
	} else {
		// Resume from the paused position.
		player->play();
	}
}

void Timeline::pause() {
	if (player) {
		player->pause();
	}
}

void Timeline::stop() {
	if (player) {
		player->stop();
	}
}

void Timeline::seek(double p_time) {
	if (!player || asset.is_null()) {
		return;
	}
	const bool was_playing = player->is_playing();
	// Signal clips fire when playback passes them, never because of a seek: scrubbing and jumping
	// must not run game logic (see _timeline_fire).
	seeking = true;
	if (player->get_assigned_animation() != TIMELINE_ANIMATION) {
		player->play(TIMELINE_ANIMATION);
	}
	player->seek(CLAMP(p_time, 0.0, get_duration()), true);
	if (!was_playing) {
		player->pause();
	}
	seeking = false;
}

void Timeline::_timeline_fire(const String &p_target, const StringName &p_method, const Array &p_args) {
	if (seeking) {
		return;
	}
	Node *base = get_parent();
	Node *node = base ? (p_target.is_empty() ? base : base->get_node_or_null(NodePath(p_target))) : nullptr;
	if (node) {
		Array call_args;
		call_args.push_back(p_method);
		call_args.append_array(p_args);
		node->callv(SNAME("call_deferred"), call_args);
	}
}

PackedStringArray Timeline::get_missing_targets() const {
	PackedStringArray problems;
	Node *base = get_parent();
	if (asset.is_null() || !base) {
		return problems;
	}
	TypedArray<TimelineTrack> tracks = asset->get_tracks();
	for (int i = 0; i < tracks.size(); i++) {
		Ref<TimelineTrack> track = tracks[i];
		if (track.is_null()) {
			continue;
		}
		const NodePath target = track->get_target();
		// An empty path means the parent of the Timeline itself.
		Node *node = target.is_empty() ? base : base->get_node_or_null(target);
		if (!node) {
			problems.push_back(vformat("track %d: target \"%s\" not found. Target paths start at the parent of the Timeline node.", i + 1, String(target)));
		} else if (track->get_track_type() == TimelineTrack::TRACK_AUDIO && !node->is_class("AudioStreamPlayer") && !node->is_class("AudioStreamPlayer2D") && !node->is_class("AudioStreamPlayer3D")) {
			problems.push_back(vformat("track %d: target \"%s\" is not an AudioStreamPlayer.", i + 1, String(target)));
		}
	}
	return problems;
}

double Timeline::get_time() const {
	if (!player || player->get_assigned_animation().is_empty()) {
		return 0.0;
	}
	return player->get_current_animation_position();
}

double Timeline::get_duration() const {
	return asset.is_valid() ? asset->get_duration() : 0.0;
}

bool Timeline::is_playing() const {
	return player && player->is_playing() && player->get_current_animation() == TIMELINE_ANIMATION;
}

void Timeline::_bind_methods() {
	ClassDB::bind_method(D_METHOD("_timeline_fire", "target", "method", "args"), &Timeline::_timeline_fire);
	ClassDB::bind_method(D_METHOD("set_asset", "asset"), &Timeline::set_asset);
	ClassDB::bind_method(D_METHOD("get_asset"), &Timeline::get_asset);
	ClassDB::bind_method(D_METHOD("set_autoplay", "autoplay"), &Timeline::set_autoplay);
	ClassDB::bind_method(D_METHOD("is_autoplay"), &Timeline::is_autoplay);
	ClassDB::bind_method(D_METHOD("set_loop", "loop"), &Timeline::set_loop);
	ClassDB::bind_method(D_METHOD("is_loop"), &Timeline::is_loop);
	ClassDB::bind_method(D_METHOD("set_speed_scale", "speed_scale"), &Timeline::set_speed_scale);
	ClassDB::bind_method(D_METHOD("get_speed_scale"), &Timeline::get_speed_scale);

	ClassDB::bind_method(D_METHOD("play", "from_start"), &Timeline::play, DEFVAL(true));
	ClassDB::bind_method(D_METHOD("pause"), &Timeline::pause);
	ClassDB::bind_method(D_METHOD("stop"), &Timeline::stop);
	ClassDB::bind_method(D_METHOD("seek", "time"), &Timeline::seek);
	ClassDB::bind_method(D_METHOD("get_time"), &Timeline::get_time);
	ClassDB::bind_method(D_METHOD("get_duration"), &Timeline::get_duration);
	ClassDB::bind_method(D_METHOD("is_playing"), &Timeline::is_playing);
	ClassDB::bind_method(D_METHOD("get_missing_targets"), &Timeline::get_missing_targets);

	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "asset", PROPERTY_HINT_RESOURCE_TYPE, "TimelineAsset"), "set_asset", "get_asset");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autoplay"), "set_autoplay", "is_autoplay");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "loop"), "set_loop", "is_loop");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "0,4,0.001,or_greater"), "set_speed_scale", "get_speed_scale");

	ADD_SIGNAL(MethodInfo("finished"));
}
