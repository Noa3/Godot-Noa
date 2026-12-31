/**************************************************************************/
/*  test_audio_stream_disk.cpp                                            */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_audio_stream_disk)

#include "core/os/os.h"
#include "scene/resources/audio/audio_stream_disk.h"

namespace TestAudioStreamDisk {

// A decoder that counts: frame k is (k + 1, -(k + 1)). Zero never occurs, so silence is recognizable. The stream
// has a sampling rate of 1000 Hz, so a position in seconds is a frame index divided by 1000.
class CountingPlayback : public AudioStreamPlaybackResampled {
	GDCLASS(CountingPlayback, AudioStreamPlaybackResampled);

	int64_t length_frames = 0;
	int64_t loop_start = 0;
	bool use_loop = false;
	bool override_set = false;
	bool override_value = false;
	int64_t position = 0;
	bool active = false;
	int loops = 0;

protected:
	virtual int _mix_internal(AudioFrame *p_buffer, int p_frames) override {
		if (!active) {
			return 0;
		}
		const bool do_loop = override_set ? override_value : use_loop;
		int done = 0;
		while (done < p_frames && active) {
			if (position >= length_frames) {
				if (do_loop) {
					position = loop_start;
					loops++;
					continue;
				}
				active = false;
				break;
			}
			p_buffer[done] = AudioFrame((float)(position + 1), -(float)(position + 1));
			position++;
			done++;
		}
		for (int i = done; i < p_frames; i++) {
			p_buffer[i] = AudioFrame(0, 0);
		}
		return done;
	}

public:
	void setup(int64_t p_length, bool p_loop, int64_t p_loop_start) {
		length_frames = p_length;
		use_loop = p_loop;
		loop_start = p_loop_start;
	}
	virtual void start(double p_from_pos = 0.0) override {
		active = true;
		position = (int64_t)Math::round(p_from_pos * 1000.0);
		loops = 0;
	}
	virtual void stop() override { active = false; }
	virtual bool is_playing() const override { return active; }
	virtual int get_loop_count() const override { return loops; }
	virtual double get_playback_position() const override { return position / 1000.0; }
	virtual void seek(double p_time) override {
		if (active) {
			position = (int64_t)Math::round(p_time * 1000.0);
		}
	}
	virtual void set_parameter(const StringName &p_name, const Variant &p_value) override {
		if (p_name == SNAME("looping")) {
			override_set = p_value != Variant();
			override_value = override_set ? bool(p_value) : false;
		}
	}
	virtual float get_stream_sampling_rate() override { return 1000.0f; }
};

class CountingStream : public AudioStream, public AudioStreamDiskSource {
	GDCLASS(CountingStream, AudioStream);

public:
	int64_t length_frames = 5000;
	bool loop = false;
	int64_t loop_start = 0;
	SafeNumeric<int> decoders_created;

	virtual Ref<AudioStreamPlayback> instantiate_playback() override { return AudioStreamPlaybackDisk::create(Ref<AudioStream>(this), this); }
	virtual double get_length() const override { return length_frames / 1000.0; }
	virtual bool has_loop() const override { return loop; }
	virtual Ref<AudioStreamPlaybackResampled> create_disk_decoder() const override {
		const_cast<CountingStream *>(this)->decoders_created.increment();
		Ref<CountingPlayback> p;
		p.instantiate();
		p->setup(length_frames, loop, loop_start);
		return p;
	}
	virtual float get_disk_sample_rate() const override { return 1000.0f; }
	virtual double get_disk_loop_offset() const override { return loop_start / 1000.0; }
};

// Mixes p_total frames in uneven pieces, the way the resampler asks for them. Returns what was written.
static Vector<AudioFrame> mix_all(const Ref<AudioStreamPlayback> &p_playback, int p_total, bool *r_finished = nullptr) {
	Ref<AudioStreamPlaybackResampled> r = p_playback;
	Vector<AudioFrame> out;
	static const int sizes[] = { 1, 7, 128, 33, 500, 1024, 3, 257 };
	int i = 0;
	int remaining = p_total;
	AudioFrame buffer[1024];
	while (remaining > 0) {
		const int ask = MIN(remaining, sizes[i++ % 8]);
		const int got = r->mix_source_frames(buffer, ask);
		for (int k = 0; k < got; k++) {
			out.push_back(buffer[k]);
		}
		remaining -= ask;
		if (got < ask) {
			if (r_finished) {
				*r_finished = true;
			}
			break;
		}
	}
	return out;
}

// A playback that the tests read with mix_source_frames(): the resampler is not used, so its priming is off.
static Ref<AudioStreamPlayback> make_playback(const Ref<AudioStream> &p_stream) {
	Ref<AudioStreamPlayback> playback = p_stream->instantiate_playback();
	Ref<AudioStreamPlaybackResampled> r = playback;
	r->set_decode_only(true);
	return playback;
}

struct StreamerGuard {
	~StreamerGuard() { AudioDiskStreamer::shutdown(); }
};

TEST_SUITE("[AudioStreamDisk]") {
	TEST_CASE("[AudioStreamDisk] A streamed playback delivers exactly the frames of its decoder") {
		StreamerGuard guard;
		Ref<CountingStream> stream;
		stream.instantiate();
		stream->length_frames = 5000;

		Ref<AudioStreamPlayback> playback = make_playback(stream);
		REQUIRE(playback.is_valid());
		playback->start(0.0);
		CHECK(playback->is_playing());

		bool finished = false;
		const Vector<AudioFrame> out = mix_all(playback, 6000, &finished);
		CHECK(finished);
		REQUIRE(out.size() == 5000);
		for (int i = 0; i < out.size(); i++) {
			REQUIRE(out[i].left == (float)(i + 1));
			REQUIRE(out[i].right == -(float)(i + 1));
		}
		CHECK_FALSE(playback->is_playing());
	}

	TEST_CASE("[AudioStreamDisk] Starting in the middle and seeking") {
		StreamerGuard guard;
		Ref<CountingStream> stream;
		stream.instantiate();
		stream->length_frames = 5000;

		Ref<AudioStreamPlayback> playback = make_playback(stream);
		playback->start(1.5); // Frame 1500.
		Vector<AudioFrame> out = mix_all(playback, 100);
		REQUIRE(out.size() == 100);
		CHECK(out[0].left == 1501.0f);
		CHECK(out[99].left == 1600.0f);
		CHECK(playback->get_playback_position() == doctest::Approx(1.6));

		// Seek far (past what is buffered) and back.
		playback->seek(4.0);
		out = mix_all(playback, 50);
		REQUIRE(out.size() == 50);
		CHECK(out[0].left == 4001.0f);
		CHECK(out[49].left == 4050.0f);
		playback->seek(0.25);
		out = mix_all(playback, 10);
		REQUIRE(out.size() == 10);
		CHECK(out[0].left == 251.0f);
		CHECK(playback->get_playback_position() == doctest::Approx(0.26));
	}

	TEST_CASE("[AudioStreamDisk] Loops without a gap and counts them") {
		StreamerGuard guard;
		Ref<CountingStream> stream;
		stream.instantiate();
		stream->length_frames = 3000;
		stream->loop = true;
		stream->loop_start = 500;

		Ref<AudioStreamPlayback> playback = make_playback(stream);
		playback->start(0.0);
		const Vector<AudioFrame> out = mix_all(playback, 3000 + 2500 * 2 + 10);
		REQUIRE(out.size() == 3000 + 2500 * 2 + 10);
		int64_t expected = 0;
		for (int i = 0; i < out.size(); i++) {
			REQUIRE(out[i].left == (float)(expected + 1));
			expected++;
			if (expected >= 3000) {
				expected = 500;
			}
		}
		CHECK(playback->get_loop_count() == 2);
		double begin = 0, end = 0;
		CHECK(playback->get_loop_range(begin, end));
		CHECK(begin == doctest::Approx(0.5));
		CHECK(end == doctest::Approx(3.0));
		// The "looping" parameter overrides the stream.
		playback->set_parameter(SNAME("looping"), false);
		CHECK_FALSE(playback->get_loop_range(begin, end));
	}

	TEST_CASE("[AudioStreamDisk] An audio thread that must not wait plays silence when data is late, and loses no frame") {
#ifdef THREADS_ENABLED
		StreamerGuard guard;
		Ref<CountingStream> stream;
		stream.instantiate();
		stream->length_frames = 200000;

		struct Job {
			Ref<AudioStreamPlayback> playback;
			Vector<AudioFrame> collected;
			int silent_chunks = 0;
		} job;
		job.playback = make_playback(stream);

		Thread audio_thread;
		audio_thread.start(
				[](void *p_job) {
					Job *j = static_cast<Job *>(p_job);
					AudioStreamPlaybackDisk::mark_realtime_thread();
					Ref<AudioStreamPlaybackResampled> r = j->playback;
					j->playback->start(0.0);
					AudioFrame buffer[128];
					const uint64_t deadline = OS::get_singleton()->get_ticks_msec() + 20000;
					while (j->playback->is_playing() && OS::get_singleton()->get_ticks_msec() < deadline) {
						const int got = r->mix_source_frames(buffer, 128);
						bool all_silent = true;
						for (int i = 0; i < got; i++) {
							if (buffer[i].left != 0.0f) {
								all_silent = false;
								j->collected.push_back(buffer[i]);
							}
						}
						if (all_silent) {
							j->silent_chunks++;
							OS::get_singleton()->delay_usec(200);
						}
					}
				},
				&job);
		audio_thread.wait_to_finish();

		REQUIRE(job.collected.size() == 200000);
		for (int i = 0; i < job.collected.size(); i++) {
			REQUIRE(job.collected[i].left == (float)(i + 1));
		}
		// The decoder was created by the worker, never by the audio thread.
		CHECK(stream->decoders_created.get() == 1);
		const Dictionary stats = AudioDiskStreamer::get_stats();
		CHECK(bool(stats["threaded"]));
#endif
	}

	TEST_CASE("[AudioStreamDisk] Playbacks that are dropped are cleaned up by the worker") {
#ifdef THREADS_ENABLED
		StreamerGuard guard;
		Ref<CountingStream> stream;
		stream.instantiate();
		for (int i = 0; i < 50; i++) {
			Ref<AudioStreamPlayback> playback = make_playback(stream);
			playback->start(0.0);
			mix_all(playback, 300);
		}
		// The worker removes closed playbacks when it next runs.
		bool empty = false;
		for (int wait = 0; wait < 200 && !empty; wait++) {
			OS::get_singleton()->delay_usec(10000);
			empty = int64_t(AudioDiskStreamer::get_stats()["streams"]) == 0;
		}
		CHECK(empty);
		// The stream is only referenced by this test again once the worker has freed the pipes.
		for (int wait = 0; wait < 200 && stream->get_reference_count() != 1; wait++) {
			OS::get_singleton()->delay_usec(10000);
		}
		CHECK(stream->get_reference_count() == 1);
#endif
	}
}

} // namespace TestAudioStreamDisk
