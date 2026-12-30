/**************************************************************************/
/*  timeline_asset.cpp                                                    */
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

#include "timeline_asset.h"

#include "core/object/class_db.h"

// TimelineClip

void TimelineClip::set_start(double p_start) {
	start = MAX(0.0, p_start);
	emit_changed();
}

void TimelineClip::set_duration(double p_duration) {
	duration = MAX(0.0, p_duration);
	emit_changed();
}

void TimelineClip::set_animation(const Ref<Animation> &p_animation) {
	animation = p_animation;
	emit_changed();
}

void TimelineClip::set_animation_offset(double p_offset) {
	animation_offset = MAX(0.0, p_offset);
	emit_changed();
}

void TimelineClip::set_audio(const Ref<AudioStream> &p_audio) {
	audio = p_audio;
	emit_changed();
}

void TimelineClip::set_method(const StringName &p_method) {
	method = p_method;
	emit_changed();
}

void TimelineClip::set_arguments(const Array &p_arguments) {
	arguments = p_arguments;
	emit_changed();
}

void TimelineClip::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_start", "start"), &TimelineClip::set_start);
	ClassDB::bind_method(D_METHOD("get_start"), &TimelineClip::get_start);
	ClassDB::bind_method(D_METHOD("set_duration", "duration"), &TimelineClip::set_duration);
	ClassDB::bind_method(D_METHOD("get_duration"), &TimelineClip::get_duration);
	ClassDB::bind_method(D_METHOD("get_end"), &TimelineClip::get_end);
	ClassDB::bind_method(D_METHOD("set_animation", "animation"), &TimelineClip::set_animation);
	ClassDB::bind_method(D_METHOD("get_animation"), &TimelineClip::get_animation);
	ClassDB::bind_method(D_METHOD("set_animation_offset", "offset"), &TimelineClip::set_animation_offset);
	ClassDB::bind_method(D_METHOD("get_animation_offset"), &TimelineClip::get_animation_offset);
	ClassDB::bind_method(D_METHOD("set_audio", "audio"), &TimelineClip::set_audio);
	ClassDB::bind_method(D_METHOD("get_audio"), &TimelineClip::get_audio);
	ClassDB::bind_method(D_METHOD("set_method", "method"), &TimelineClip::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &TimelineClip::get_method);
	ClassDB::bind_method(D_METHOD("set_arguments", "arguments"), &TimelineClip::set_arguments);
	ClassDB::bind_method(D_METHOD("get_arguments"), &TimelineClip::get_arguments);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "start", PROPERTY_HINT_RANGE, "0,3600,0.001,or_greater,suffix:s"), "set_start", "get_start");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "duration", PROPERTY_HINT_RANGE, "0,3600,0.001,or_greater,suffix:s"), "set_duration", "get_duration");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "animation", PROPERTY_HINT_RESOURCE_TYPE, "Animation"), "set_animation", "get_animation");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "animation_offset", PROPERTY_HINT_RANGE, "0,3600,0.001,or_greater,suffix:s"), "set_animation_offset", "get_animation_offset");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "audio", PROPERTY_HINT_RESOURCE_TYPE, "AudioStream"), "set_audio", "get_audio");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "method"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "arguments"), "set_arguments", "get_arguments");
}

// TimelineTrack

void TimelineTrack::set_track_type(TrackType p_type) {
	type = p_type;
	emit_changed();
}

void TimelineTrack::set_target(const NodePath &p_target) {
	target = p_target;
	emit_changed();
}

void TimelineTrack::set_clips(const TypedArray<TimelineClip> &p_clips) {
	clips = p_clips;
	emit_changed();
}

double TimelineTrack::get_end() const {
	double end = 0.0;
	for (int i = 0; i < clips.size(); i++) {
		Ref<TimelineClip> clip = clips[i];
		if (clip.is_valid()) {
			end = MAX(end, clip->get_end());
		}
	}
	return end;
}

void TimelineTrack::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_track_type", "type"), &TimelineTrack::set_track_type);
	ClassDB::bind_method(D_METHOD("get_track_type"), &TimelineTrack::get_track_type);
	ClassDB::bind_method(D_METHOD("set_target", "target"), &TimelineTrack::set_target);
	ClassDB::bind_method(D_METHOD("get_target"), &TimelineTrack::get_target);
	ClassDB::bind_method(D_METHOD("set_clips", "clips"), &TimelineTrack::set_clips);
	ClassDB::bind_method(D_METHOD("get_clips"), &TimelineTrack::get_clips);
	ClassDB::bind_method(D_METHOD("get_end"), &TimelineTrack::get_end);

	ADD_PROPERTY(PropertyInfo(Variant::INT, "track_type", PROPERTY_HINT_ENUM, "Activation,Animation,Audio,Signal"), "set_track_type", "get_track_type");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "target"), "set_target", "get_target");
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "clips", PROPERTY_HINT_TYPE_STRING, String::num_int64(Variant::OBJECT) + "/" + String::num_int64(PROPERTY_HINT_RESOURCE_TYPE) + ":TimelineClip"), "set_clips", "get_clips");

	BIND_ENUM_CONSTANT(TRACK_ACTIVATION);
	BIND_ENUM_CONSTANT(TRACK_ANIMATION);
	BIND_ENUM_CONSTANT(TRACK_AUDIO);
	BIND_ENUM_CONSTANT(TRACK_SIGNAL);
}

// TimelineAsset

void TimelineAsset::set_tracks(const TypedArray<TimelineTrack> &p_tracks) {
	tracks = p_tracks;
	emit_changed();
}

double TimelineAsset::get_duration() const {
	double end = 0.0;
	for (int i = 0; i < tracks.size(); i++) {
		Ref<TimelineTrack> track = tracks[i];
		if (track.is_valid()) {
			end = MAX(end, track->get_end());
		}
	}
	return end;
}

// Joins the track's target node path with a path used inside a clip's animation.
NodePath TimelineAsset::_retarget(const NodePath &p_target, const NodePath &p_source) {
	String target_node = p_target.get_concatenated_names();
	String source_node = p_source.get_concatenated_names();
	String node;
	if (target_node.is_empty() || target_node == ".") {
		node = source_node.is_empty() ? "." : source_node;
	} else if (source_node.is_empty() || source_node == ".") {
		node = target_node;
	} else {
		node = target_node + "/" + source_node;
	}
	String subnames = p_source.get_concatenated_subnames();
	return NodePath(subnames.is_empty() ? node : node + ":" + subnames);
}

void TimelineAsset::_compile_activation(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out) {
	String node = p_track->get_target().get_concatenated_names();
	if (node.is_empty()) {
		node = ".";
	}
	const int t = p_out->add_track(Animation::TYPE_VALUE);
	p_out->track_set_path(t, NodePath(node + ":visible"));
	// Booleans cannot be blended, and discrete updates do not re-apply when seeking backwards.
	// So the track uses nearest-key interpolation, with a hold key shortly before every change
	// so that the value switches exactly at the clip edges.
	p_out->value_track_set_update_mode(t, Animation::UPDATE_CONTINUOUS);
	p_out->track_set_interpolation_type(t, Animation::INTERPOLATION_NEAREST);

	Vector<Ref<TimelineClip>> clips;
	for (int i = 0; i < p_track->get_clips().size(); i++) {
		Ref<TimelineClip> clip = p_track->get_clips()[i];
		if (clip.is_valid() && clip->get_duration() > 0.0) {
			clips.push_back(clip);
		}
	}
	struct StartOrder {
		bool operator()(const Ref<TimelineClip> &p_a, const Ref<TimelineClip> &p_b) const {
			return p_a->get_start() < p_b->get_start();
		}
	};
	clips.sort_custom<StartOrder>();

	// Merge overlapping or touching clips into active intervals.
	Vector<Pair<double, double>> intervals;
	for (const Ref<TimelineClip> &clip : clips) {
		if (!intervals.is_empty() && clip->get_start() <= intervals[intervals.size() - 1].second) {
			intervals.write[intervals.size() - 1].second = MAX(intervals[intervals.size() - 1].second, clip->get_end());
		} else {
			intervals.push_back(Pair<double, double>(clip->get_start(), clip->get_end()));
		}
	}

	const double eps = 0.0005;
	p_out->track_insert_key(t, 0.0, false);
	for (const Pair<double, double> &iv : intervals) {
		if (iv.first - eps > 0.0) {
			p_out->track_insert_key(t, iv.first - eps, false);
		}
		p_out->track_insert_key(t, iv.first, true);
		p_out->track_insert_key(t, iv.second - eps, true);
		p_out->track_insert_key(t, iv.second, false);
	}
}

void TimelineAsset::_compile_animation(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out) {
	for (int c = 0; c < p_track->get_clips().size(); c++) {
		Ref<TimelineClip> clip = p_track->get_clips()[c];
		if (clip.is_null() || clip->get_animation().is_null() || clip->get_duration() <= 0.0) {
			continue;
		}
		Ref<Animation> src = clip->get_animation();
		const double from = clip->get_animation_offset();
		const double to = from + clip->get_duration();
		const double shift = clip->get_start() - from;

		for (int i = 0; i < src->get_track_count(); i++) {
			const Animation::TrackType type = src->track_get_type(i);
			const NodePath path = _retarget(p_track->get_target(), src->track_get_path(i));
			int t = p_out->find_track(path, type);
			if (t < 0) {
				t = p_out->add_track(type);
				p_out->track_set_path(t, path);
				p_out->track_set_interpolation_type(t, src->track_get_interpolation_type(i));
				p_out->track_set_interpolation_loop_wrap(t, src->track_get_interpolation_loop_wrap(i));
				if (type == Animation::TYPE_VALUE) {
					p_out->value_track_set_update_mode(t, src->value_track_get_update_mode(i));
				}
			}

			const int key_count = src->track_get_key_count(i);
			bool has_key_at_from = false;
			bool has_key_at_to = false;
			for (int k = 0; k < key_count; k++) {
				const double kt = src->track_get_key_time(i, k);
				has_key_at_from = has_key_at_from || Math::is_equal_approx(kt, from);
				has_key_at_to = has_key_at_to || Math::is_equal_approx(kt, to);
			}

			// Boundary keys keep the pose at the clip edges when the clip cuts through a segment.
			if (key_count > 0 && !has_key_at_from) {
				switch (type) {
					case Animation::TYPE_VALUE:
						p_out->track_insert_key(t, clip->get_start(), src->value_track_interpolate(i, from));
						break;
					case Animation::TYPE_POSITION_3D:
						p_out->position_track_insert_key(t, clip->get_start(), src->position_track_interpolate(i, from));
						break;
					case Animation::TYPE_ROTATION_3D:
						p_out->rotation_track_insert_key(t, clip->get_start(), src->rotation_track_interpolate(i, from));
						break;
					case Animation::TYPE_SCALE_3D:
						p_out->scale_track_insert_key(t, clip->get_start(), src->scale_track_interpolate(i, from));
						break;
					default:
						break;
				}
			}
			for (int k = 0; k < key_count; k++) {
				const double kt = src->track_get_key_time(i, k);
				if (kt >= from && kt <= to) {
					p_out->track_insert_key(t, kt + shift, src->track_get_key_value(i, k), src->track_get_key_transition(i, k));
				}
			}
			if (key_count > 0 && !has_key_at_to) {
				switch (type) {
					case Animation::TYPE_VALUE:
						p_out->track_insert_key(t, clip->get_end(), src->value_track_interpolate(i, to));
						break;
					case Animation::TYPE_POSITION_3D:
						p_out->position_track_insert_key(t, clip->get_end(), src->position_track_interpolate(i, to));
						break;
					case Animation::TYPE_ROTATION_3D:
						p_out->rotation_track_insert_key(t, clip->get_end(), src->rotation_track_interpolate(i, to));
						break;
					case Animation::TYPE_SCALE_3D:
						p_out->scale_track_insert_key(t, clip->get_end(), src->scale_track_interpolate(i, to));
						break;
					default:
						break;
				}
			}
		}
	}
}

void TimelineAsset::_compile_audio(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out) {
	String node = p_track->get_target().get_concatenated_names();
	if (node.is_empty()) {
		node = ".";
	}
	const int t = p_out->add_track(Animation::TYPE_AUDIO);
	p_out->track_set_path(t, NodePath(node));
	for (int i = 0; i < p_track->get_clips().size(); i++) {
		Ref<TimelineClip> clip = p_track->get_clips()[i];
		if (clip.is_null() || clip->get_audio().is_null() || clip->get_duration() <= 0.0) {
			continue;
		}
		// The audio track plays a stream from start_offset until (length - end_offset); cut the
		// stream so that it ends with the clip.
		const double offset = clip->get_animation_offset();
		const double length = clip->get_audio()->get_length();
		const double end_offset = length > 0.0 ? MAX(0.0, length - offset - clip->get_duration()) : 0.0;
		p_out->audio_track_insert_key(t, clip->get_start(), clip->get_audio(), offset, end_offset);
	}
}

void TimelineAsset::_compile_signal(const Ref<TimelineTrack> &p_track, const Ref<Animation> &p_out) {
	String node = p_track->get_target().get_concatenated_names();
	if (node.is_empty()) {
		node = ".";
	}
	const int t = p_out->add_track(Animation::TYPE_METHOD);
	p_out->track_set_path(t, NodePath(node));
	for (int i = 0; i < p_track->get_clips().size(); i++) {
		Ref<TimelineClip> clip = p_track->get_clips()[i];
		if (clip.is_null() || clip->get_method() == StringName()) {
			continue;
		}
		Dictionary key;
		key["method"] = clip->get_method();
		key["args"] = clip->get_arguments();
		p_out->track_insert_key(t, clip->get_start(), key);
	}
}

Ref<Animation> TimelineAsset::compile() const {
	Ref<Animation> out;
	out.instantiate();
	for (int i = 0; i < tracks.size(); i++) {
		Ref<TimelineTrack> track = tracks[i];
		if (track.is_null()) {
			continue;
		}
		switch (track->get_track_type()) {
			case TimelineTrack::TRACK_ACTIVATION:
				_compile_activation(track, out);
				break;
			case TimelineTrack::TRACK_ANIMATION:
				_compile_animation(track, out);
				break;
			case TimelineTrack::TRACK_AUDIO:
				_compile_audio(track, out);
				break;
			case TimelineTrack::TRACK_SIGNAL:
				_compile_signal(track, out);
				break;
		}
	}
	out->set_length(MAX(get_duration(), 0.001));
	return out;
}

void TimelineAsset::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_tracks", "tracks"), &TimelineAsset::set_tracks);
	ClassDB::bind_method(D_METHOD("get_tracks"), &TimelineAsset::get_tracks);
	ClassDB::bind_method(D_METHOD("get_duration"), &TimelineAsset::get_duration);
	ClassDB::bind_method(D_METHOD("compile"), &TimelineAsset::compile);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "tracks", PROPERTY_HINT_TYPE_STRING, String::num_int64(Variant::OBJECT) + "/" + String::num_int64(PROPERTY_HINT_RESOURCE_TYPE) + ":TimelineTrack"), "set_tracks", "get_tracks");
}
