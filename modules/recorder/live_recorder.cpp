/**************************************************************************/
/*  live_recorder.cpp                                                     */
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

#include "live_recorder.h"

#include "core/config/engine.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "servers/audio/audio_server.h"
#include "servers/audio/effects/audio_effect_capture.h"
#include "servers/movie_writer/movie_writer.h"
#include "servers/rendering/rendering_server.h"

void LiveRecorder::_thread_func(void *p_self) {
	static_cast<LiveRecorder *>(p_self)->_worker();
}

void LiveRecorder::_worker() {
	while (true) {
		semaphore.wait();
		QueuedFrame frame;
		bool have = false;
		bool exit = false;
		{
			MutexLock lock(mutex);
			if (!queue.is_empty()) {
				frame = queue[0];
				queue.remove_at(0);
				have = true;
			} else {
				exit = worker_exit;
			}
		}
		if (have) {
			if (!worker_failed) {
				const Error err = writer->write_frame(frame.image, frame.audio.ptr());
				if (err != OK) {
					worker_failed = true;
					ERR_PRINT(vformat("LiveRecorder: the writer failed (error %d), recording stops.", int(err)));
				} else {
					frames_written++;
				}
			}
		} else if (exit) {
			return;
		}
	}
}

void LiveRecorder::_pull_audio() {
	if (!with_audio || capture.is_null()) {
		return;
	}
	const int available = capture->get_frames_available();
	if (available <= 0) {
		return;
	}
	const PackedVector2Array in = capture->get_buffer(available);
	const double ratio = double(AudioServer::get_singleton()->get_mix_rate()) / double(writer_rate); // Input frames per output frame.
	const int n = in.size();
	// Index 0 of the working array is the last frame of the previous chunk.
	auto sample = [&](int i) -> Vector2 { return i == 0 ? Vector2(prev_l, prev_r) : in[i - 1]; };
	auto push = [&](const Vector2 &v) {
		for (uint32_t c = 0; c < channels; c++) {
			const float f = c == 0 ? v.x : (c == 1 ? v.y : 0.0f);
			fifo.push_back(int32_t(CLAMP(double(f), -1.0, 1.0) * 2147483520.0));
		}
	};
	if (Math::is_equal_approx(ratio, 1.0)) {
		for (int i = 0; i < n; i++) {
			push(in[i]);
		}
	} else {
		while (resample_pos < n) {
			const int i0 = int(resample_pos);
			const float frac = float(resample_pos - i0);
			push(sample(i0).lerp(sample(i0 + 1), frac));
			resample_pos += ratio;
		}
		resample_pos -= n;
	}
	if (n > 0) {
		prev_l = in[n - 1].x;
		prev_r = in[n - 1].y;
	}
	// Never keep more than half a second of surplus: the sound card and the frame clock drift a little.
	const uint64_t surplus_limit = uint64_t(writer_rate / 2 + block_frames) * channels;
	const uint64_t pending = fifo.size() - fifo_read;
	if (pending > surplus_limit) {
		fifo_read += pending - surplus_limit;
	}
}

void LiveRecorder::_on_frame_post_draw() {
	if (!recording || worker_failed) {
		if (recording && worker_failed) {
			call_deferred("stop");
		}
		return;
	}
	_pull_audio();

	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	if (!begun) {
		// The first picture decides the size and starts the clock.
		Ref<Image> first = MovieWriter::grab_viewport(source, output_size);
		if (first.is_null()) {
			return;
		}
		movie_size = first->get_size();
		if (writer->write_begin(movie_size, fps, path) != OK) {
			ERR_PRINT("LiveRecorder: the writer could not start.");
			worker_failed = true;
			return;
		}
		begun = true;
		start_usec = now;
		last_image = first;
		thread.start(_thread_func, this);
	}

	const uint64_t should_have = (now - start_usec) * fps / 1000000 + 1;
	if (should_have <= emitted) {
		return;
	}
	uint64_t due = should_have - emitted;
	{
		MutexLock lock(mutex);
		if (int(queue.size()) >= max_queue) {
			// The encoder is behind: skip this picture, the next one repeats the newest.
			// Count each missed timeline slot once, not once per drawn frame.
			frames_skipped += should_have - MAX(emitted, skip_counted_to);
			skip_counted_to = should_have;
			return;
		}
	}
	Ref<Image> image = MovieWriter::grab_viewport(source, movie_size);
	if (image.is_valid()) {
		last_image = image;
		frames_captured++;
	}
	due = MIN(due, uint64_t(fps) * 5); // Do not flood the queue after a long stall.
	for (uint64_t i = 0; i < due; i++) {
		QueuedFrame f;
		f.image = last_image;
		if (i > 0 || image.is_null()) {
			frames_repeated++;
		}
		if (with_audio) {
			const uint64_t need = uint64_t(block_frames) * channels;
			f.audio.resize(need);
			const uint64_t have = fifo.size() - fifo_read;
			const uint64_t take = MIN(have, need);
			for (uint64_t k = 0; k < take; k++) {
				f.audio[k] = fifo[fifo_read + k];
			}
			for (uint64_t k = take; k < need; k++) {
				f.audio[k] = 0;
			}
			if (take < need) {
				audio_underruns++;
			}
			fifo_read += take;
			if (fifo_read > (1u << 20)) {
				// Drop the part that was used.
				const uint64_t rest = fifo.size() - fifo_read;
				for (uint64_t k = 0; k < rest; k++) {
					fifo[k] = fifo[fifo_read + k];
				}
				fifo.resize(rest);
				fifo_read = 0;
			}
		} else {
			f.audio.resize(uint64_t(block_frames) * channels);
			for (uint32_t k = 0; k < f.audio.size(); k++) {
				f.audio[k] = 0;
			}
		}
		{
			MutexLock lock(mutex);
			queue.push_back(f);
		}
		semaphore.post();
		emitted++;
	}
}

Error LiveRecorder::start(const String &p_path, const Dictionary &p_options) {
	ERR_FAIL_COND_V_MSG(recording, ERR_BUSY, "Already recording.");
	ERR_FAIL_COND_V_MSG(MovieWriter::get_active() != nullptr, ERR_BUSY, "The Movie Maker is active; live recording is for normal runs.");
	writer = MovieWriter::find_writer_for_file(p_path);
	ERR_FAIL_NULL_V_MSG(writer, ERR_UNAVAILABLE, vformat("No movie writer for '%s' (for .mp4, .mkv, .webm and .mov an ffmpeg is needed).", p_path.get_file()));

	path = p_path;
	source = p_options.get("source", RID());
	output_size = p_options.get("size", Size2i());
	fps = p_options.get("fps", 30);
	with_audio = p_options.get("audio", true);
	max_queue = p_options.get("max_queue", 8);
	ERR_FAIL_COND_V(fps < 1 || fps > 300, ERR_INVALID_PARAMETER);

	writer_rate = writer->get_audio_mix_rate();
	switch (writer->get_audio_speaker_mode()) {
		case AuSE::SPEAKER_SURROUND_31:
			channels = 4;
			break;
		case AuSE::SPEAKER_SURROUND_51:
			channels = 6;
			break;
		case AuSE::SPEAKER_SURROUND_71:
			channels = 8;
			break;
		default:
			channels = 2;
	}
	block_frames = writer_rate / fps;

	begun = false;
	emitted = 0;
	skip_counted_to = 0;
	frames_captured = frames_written = frames_skipped = frames_repeated = audio_underruns = 0;
	worker_exit = false;
	worker_failed = false;
	queue.clear();
	fifo.clear();
	fifo_read = 0;
	resample_pos = 0.0;
	prev_l = prev_r = 0.0f;

	if (with_audio) {
		capture.instantiate();
		capture->set_buffer_length(0.5f);
		AudioServer *as = AudioServer::get_singleton();
		bus_effect_index = as->get_bus_effect_count(0);
		as->add_bus_effect(0, capture);
	}
	recording = true;
	RenderingServer::get_singleton()->connect("frame_post_draw", callable_mp(this, &LiveRecorder::_on_frame_post_draw));
	return OK;
}

void LiveRecorder::_release_audio() {
	if (capture.is_valid()) {
		AudioServer *as = AudioServer::get_singleton();
		for (int i = 0; i < as->get_bus_effect_count(0); i++) {
			if (as->get_bus_effect(0, i) == capture) {
				as->remove_bus_effect(0, i);
				break;
			}
		}
		capture.unref();
	}
}

void LiveRecorder::stop() {
	if (!recording) {
		return;
	}
	recording = false;
	Callable cb = callable_mp(this, &LiveRecorder::_on_frame_post_draw);
	if (RenderingServer::get_singleton() && RenderingServer::get_singleton()->is_connected("frame_post_draw", cb)) {
		RenderingServer::get_singleton()->disconnect("frame_post_draw", cb);
	}
	_release_audio();
	if (begun) {
		{
			MutexLock lock(mutex);
			worker_exit = true;
		}
		semaphore.post();
		if (thread.is_started()) {
			thread.wait_to_finish();
		}
		// Frames queued before the exit flag are written first: the worker only exits when the queue is empty.
		writer->write_end();
		begun = false;
	}
	last_image.unref();
}

Dictionary LiveRecorder::get_stats() const {
	Dictionary d;
	d["recording"] = recording;
	d["frames_captured"] = int64_t(frames_captured);
	d["frames_written"] = int64_t(frames_written);
	d["frames_repeated"] = int64_t(frames_repeated);
	d["frames_skipped"] = int64_t(frames_skipped);
	d["audio_underruns"] = int64_t(audio_underruns);
	d["size"] = movie_size;
	d["seconds"] = begun ? double(OS::get_singleton()->get_ticks_usec() - start_usec) / 1000000.0 : 0.0;
	d["failed"] = worker_failed;
	return d;
}

void LiveRecorder::_bind_methods() {
	ClassDB::bind_method(D_METHOD("start", "path", "options"), &LiveRecorder::start, DEFVAL(Dictionary()));
	ClassDB::bind_method(D_METHOD("stop"), &LiveRecorder::stop);
	ClassDB::bind_method(D_METHOD("is_recording"), &LiveRecorder::is_recording);
	ClassDB::bind_method(D_METHOD("get_stats"), &LiveRecorder::get_stats);
}

LiveRecorder::LiveRecorder() {}

LiveRecorder::~LiveRecorder() {
	stop();
}
