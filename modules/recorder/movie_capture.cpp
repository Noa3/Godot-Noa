/**************************************************************************/
/*  movie_capture.cpp                                                     */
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

#include "movie_capture.h"

#include "movie_writer_ffmpeg.h"

#include "core/object/class_db.h"
#include "servers/movie_writer/movie_writer.h"

MovieCapture *MovieCapture::singleton = nullptr;

MovieWriter *MovieCapture::_writer(bool p_warn) const {
	MovieWriter *w = MovieWriter::get_active();
	if (!w && p_warn) {
		WARN_PRINT_ONCE("MovieCapture: Movie Maker is not active. Start the game with --write-movie <file> (or turn on Movie Maker mode in the editor).");
	}
	return w;
}

bool MovieCapture::is_available() const {
	MovieWriter *w = _writer(false);
	return w && !w->is_finished() && !w->has_failed();
}

bool MovieCapture::is_recording() const {
	MovieWriter *w = _writer(false);
	return w && !w->is_finished() && (w->is_capturing() || w->is_frame_in_progress());
}

void MovieCapture::start() {
	if (MovieWriter *w = _writer()) {
		w->set_capturing(true);
	}
}

void MovieCapture::stop() {
	if (MovieWriter *w = _writer()) {
		// A movie frame that is already in progress is completed first.
		w->set_capturing(false);
	}
}

void MovieCapture::finish() {
	if (MovieWriter *w = _writer()) {
		w->set_capturing(false);
		w->finish();
	}
}

void MovieCapture::set_source_viewport(RID p_viewport) {
	if (MovieWriter *w = _writer()) {
		w->set_source_viewport(p_viewport);
	}
}

RID MovieCapture::get_source_viewport() const {
	MovieWriter *w = _writer(false);
	return w ? w->get_source_viewport() : RID();
}

void MovieCapture::set_output_size(const Size2i &p_size) {
	if (MovieWriter *w = _writer()) {
		ERR_FAIL_COND_MSG(w->has_begun(), "The movie size can not change after the first frame was written.");
		w->set_output_size(p_size);
	}
}

Size2i MovieCapture::get_output_size() const {
	MovieWriter *w = _writer(false);
	return w ? w->get_output_size() : Size2i();
}

void MovieCapture::set_samples_per_frame(int p_samples) {
	if (MovieWriter *w = _writer()) {
		ERR_FAIL_COND_MSG(w->is_frame_in_progress(), "Samples per frame can only change between movie frames.");
		w->set_samples_per_frame(p_samples);
	}
}

int MovieCapture::get_samples_per_frame() const {
	MovieWriter *w = _writer(false);
	return w ? w->get_samples_per_frame() : 1;
}

void MovieCapture::set_shutter(float p_shutter) {
	if (MovieWriter *w = _writer()) {
		w->set_shutter(p_shutter);
	}
}

float MovieCapture::get_shutter() const {
	MovieWriter *w = _writer(false);
	return w ? w->get_shutter() : 1.0f;
}

void MovieCapture::set_settle_frames(int p_frames) {
	if (MovieWriter *w = _writer()) {
		w->set_settle_frames(p_frames);
	}
}

int MovieCapture::get_settle_frames() const {
	MovieWriter *w = _writer(false);
	return w ? w->get_settle_frames() : 0;
}

void MovieCapture::set_min_free_space_mb(int p_mb) {
	if (MovieWriter *w = _writer()) {
		w->set_min_free_space(int64_t(p_mb) * 1024 * 1024);
	}
}

int MovieCapture::get_min_free_space_mb() const {
	MovieWriter *w = _writer(false);
	return w ? int(w->get_min_free_space() / (1024 * 1024)) : 0;
}

String MovieCapture::find_ffmpeg() const {
	return MovieWriterFFmpeg::find_ffmpeg();
}

PackedStringArray MovieCapture::get_ffmpeg_encoders() const {
	PackedStringArray out;
	for (const String &e : MovieWriterFFmpeg::list_encoders()) {
		out.push_back(e);
	}
	return out;
}

int MovieCapture::get_fps() const {
	MovieWriter *w = _writer(false);
	return w ? int(w->get_fps()) : 0;
}

int64_t MovieCapture::get_frames_written() const {
	MovieWriter *w = _writer(false);
	return w ? int64_t(w->get_frames_written()) : 0;
}

double MovieCapture::get_recorded_time() const {
	MovieWriter *w = _writer(false);
	return w && w->get_fps() ? double(w->get_frames_written()) / double(w->get_fps()) : 0.0;
}

Dictionary MovieCapture::get_info() const {
	Dictionary d;
	MovieWriter *w = _writer(false);
	d["available"] = w != nullptr;
	if (w) {
		d["recording"] = is_recording();
		d["fps"] = int(w->get_fps());
		d["frames_written"] = int64_t(w->get_frames_written());
		d["size"] = w->get_movie_size();
		d["begun"] = w->has_begun();
		d["failed"] = w->has_failed();
		d["finished"] = w->is_finished();
		d["samples_per_frame"] = w->get_samples_per_frame();
		d["settle_frames"] = w->get_settle_frames();
	}
	return d;
}

void MovieCapture::_bind_methods() {
	ClassDB::bind_method(D_METHOD("is_available"), &MovieCapture::is_available);
	ClassDB::bind_method(D_METHOD("is_recording"), &MovieCapture::is_recording);
	ClassDB::bind_method(D_METHOD("start"), &MovieCapture::start);
	ClassDB::bind_method(D_METHOD("stop"), &MovieCapture::stop);
	ClassDB::bind_method(D_METHOD("finish"), &MovieCapture::finish);

	ClassDB::bind_method(D_METHOD("set_source_viewport", "viewport"), &MovieCapture::set_source_viewport);
	ClassDB::bind_method(D_METHOD("get_source_viewport"), &MovieCapture::get_source_viewport);
	ClassDB::bind_method(D_METHOD("set_output_size", "size"), &MovieCapture::set_output_size);
	ClassDB::bind_method(D_METHOD("get_output_size"), &MovieCapture::get_output_size);
	ClassDB::bind_method(D_METHOD("set_samples_per_frame", "samples"), &MovieCapture::set_samples_per_frame);
	ClassDB::bind_method(D_METHOD("get_samples_per_frame"), &MovieCapture::get_samples_per_frame);
	ClassDB::bind_method(D_METHOD("set_shutter", "shutter"), &MovieCapture::set_shutter);
	ClassDB::bind_method(D_METHOD("get_shutter"), &MovieCapture::get_shutter);
	ClassDB::bind_method(D_METHOD("set_settle_frames", "frames"), &MovieCapture::set_settle_frames);
	ClassDB::bind_method(D_METHOD("get_settle_frames"), &MovieCapture::get_settle_frames);
	ClassDB::bind_method(D_METHOD("set_min_free_space_mb", "megabytes"), &MovieCapture::set_min_free_space_mb);
	ClassDB::bind_method(D_METHOD("get_min_free_space_mb"), &MovieCapture::get_min_free_space_mb);

	ClassDB::bind_method(D_METHOD("find_ffmpeg"), &MovieCapture::find_ffmpeg);
	ClassDB::bind_method(D_METHOD("get_ffmpeg_encoders"), &MovieCapture::get_ffmpeg_encoders);

	ClassDB::bind_method(D_METHOD("get_fps"), &MovieCapture::get_fps);
	ClassDB::bind_method(D_METHOD("get_frames_written"), &MovieCapture::get_frames_written);
	ClassDB::bind_method(D_METHOD("get_recorded_time"), &MovieCapture::get_recorded_time);
	ClassDB::bind_method(D_METHOD("get_info"), &MovieCapture::get_info);

	ADD_PROPERTY(PropertyInfo(Variant::RID, "source_viewport"), "set_source_viewport", "get_source_viewport");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR2I, "output_size"), "set_output_size", "get_output_size");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "samples_per_frame", PROPERTY_HINT_RANGE, "1,256,1"), "set_samples_per_frame", "get_samples_per_frame");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "shutter", PROPERTY_HINT_RANGE, "0.01,1.0,0.01"), "set_shutter", "get_shutter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "settle_frames", PROPERTY_HINT_RANGE, "0,4096,1"), "set_settle_frames", "get_settle_frames");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "min_free_space_mb", PROPERTY_HINT_RANGE, "0,1048576,1"), "set_min_free_space_mb", "get_min_free_space_mb");
}

MovieCapture::MovieCapture() {
	singleton = this;
}

MovieCapture::~MovieCapture() {
	singleton = nullptr;
}
