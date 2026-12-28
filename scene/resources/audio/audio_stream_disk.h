/**************************************************************************/
/*  audio_stream_disk.h                                                   */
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

// Godot-Noa: streaming of long audio (music, speech, ambience) from disk. See docs/godot-noa/AUDIO_STREAMING.md.
//
// A streamed AudioStream does not keep its compressed file in memory. Its playback (AudioStreamPlaybackDisk) is
// a thin consumer: a worker thread owns the real decoder (the normal playback class of the codec, reading from a
// file), decodes ahead into a ring of PCM blocks and the audio thread only copies finished blocks out of that
// ring. The audio thread never reads a file, never decodes and never waits for the worker. If the worker is late,
// the playback outputs silence and carries on at the same position when data is back (an underrun, counted in
// AudioServer.get_disk_stream_stats()).

#include "core/io/resource.h"
#include "core/io/resource_loader.h"
#include "core/os/mutex.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/local_vector.h"
#include "core/variant/dictionary.h"
#include "scene/resources/audio/audio_stream.h"

#include <atomic>

class AudioDiskStreamer;

// The file of a streamed stream, next to the imported resource (res://.godot/imported/<name>.audiodata): a plain copy
// of the source file (MP3 or Ogg) that is read while the sound plays. The resource itself holds nothing but the
// path, so that the imported stream lists it as a dependency and an export takes the file along, while loading the
// stream does not read it.
class AudioStreamDiskFile : public Resource {
	GDCLASS(AudioStreamDiskFile, Resource);

	int64_t size = 0;

public:
	static constexpr const char *EXTENSION = "audiodata";

	void set_size(int64_t p_size) { size = p_size; }
	int64_t get_size() const { return size; }

	// True when reading this file would copy all of it into memory for every open handle (a file in an encrypted
	// PCK). Streaming then saves nothing, so the streams load the file into memory once instead.
	static bool needs_memory_copy(const String &p_path);
};

class ResourceFormatLoaderAudioStreamDiskFile : public ResourceFormatLoader {
	GDSOFTCLASS(ResourceFormatLoaderAudioStreamDiskFile, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &p_path, const String &p_original_path = "", Error *r_error = nullptr, bool p_use_sub_threads = false, float *r_progress = nullptr, CacheMode p_cache_mode = CACHE_MODE_REUSE) override;
	virtual void get_recognized_extensions(List<String> *p_extensions) const override;
	virtual bool handles_type(const String &p_type) const override;
	virtual String get_resource_type(const String &p_path) const override;
};

// Implemented by the streams that can be played from disk (AudioStreamMP3, AudioStreamOggVorbis).
class AudioStreamDiskSource {
public:
	// Creates the decoder that reads the stream from its file. It is called on the worker thread, never on the
	// audio thread, because it opens the file. The decoder is an ordinary playback of the codec; only its
	// mix_source_frames(), start(), seek() and parameter calls are used, all on the worker thread.
	virtual Ref<AudioStreamPlaybackResampled> create_disk_decoder() const = 0;
	virtual float get_disk_sample_rate() const = 0;
	virtual double get_disk_loop_offset() const = 0;

	virtual ~AudioStreamDiskSource() {}
};

// The ring of decoded blocks between the worker and the audio thread, and the commands the other way.
// Internal; use AudioStreamPlaybackDisk.
class AudioDiskPipe {
	friend class AudioDiskStreamer;
	friend class AudioStreamPlaybackDisk;

public:
	enum {
		BLOCK_FRAMES = 1024,
		SUBSTEP_FRAMES = 64, // The decoder is asked for this many frames at a time, so a loop point ends a block within 1.5 ms.
	};

	struct Block {
		AudioFrame *data = nullptr;
		int frames = 0;
		uint32_t epoch = 0;
		double start_pos = 0; // In seconds, of the first frame.
		int loops = 0;
		bool eof = false; // The stream ended in or right after this block.
	};

private:
	Ref<AudioStream> stream;
	AudioStreamDiskSource *source = nullptr;
	std::atomic<AudioDiskStreamer *> streamer{ nullptr };

	// Worker side (under mutex).
	Mutex mutex;
	Ref<AudioStreamPlaybackResampled> decoder;
	uint32_t worker_epoch = 0;
	bool eof = false;
	bool failed = false;
	int loop_base = 0;
	int applied_looping = -2;

	// Ring. head belongs to the audio thread, tail to the worker; both run free and wrap.
	int block_count = 0;
	Block *blocks = nullptr;
	std::atomic<uint32_t> head{ 0 };
	std::atomic<uint32_t> tail{ 0 };

	// Commands from the user thread.
	std::atomic<uint32_t> epoch{ 0 }; // Counts start() and seek() requests. A block belongs to the epoch it was decoded for.
	std::atomic<double> target{ 0 };
	std::atomic<bool> start_pending{ false };
	std::atomic<bool> stopped{ true };
	std::atomic<int> looping{ -1 }; // -1 stream default, 0 off, 1 on.

	std::atomic<bool> closed{ false };
	std::atomic<bool> wake_flag{ false };

	void _fill_block(Block &r_block);
	void _wake();

public:
	// Decodes up to p_max_blocks blocks. Returns whether it decoded any. Called by the worker, and by a
	// playback that mixes on a thread that may wait (see AudioStreamPlaybackDisk).
	bool service(int p_max_blocks);

	void request_start(double p_from_pos);
	void request_seek(double p_pos);
	void set_looping(int p_looping);

	uint32_t get_epoch() const { return epoch.load(); }
	int get_block_count() const { return block_count; }
	bool has_failed() const { return failed; }

	AudioDiskPipe(const Ref<AudioStream> &p_stream, AudioStreamDiskSource *p_source, int p_block_count);
	~AudioDiskPipe();
};

// The worker thread that decodes ahead for all streamed playbacks.
class AudioDiskStreamer {
	friend class AudioDiskPipe;
	friend class AudioStreamPlaybackDisk;

	static AudioDiskStreamer *singleton;
	static Mutex singleton_mutex;

	static std::atomic<uint64_t> underruns;
	static std::atomic<uint64_t> blocks_decoded;

	Thread thread;
	Semaphore semaphore;
	Mutex list_mutex;
	LocalVector<AudioDiskPipe *> pipes;
	std::atomic<bool> exit_requested{ false };

	static void _thread_func(void *p_self);
	void _run();

public:
	// Returns null on platforms without threads. Playbacks then decode on the thread that mixes.
	static AudioDiskStreamer *get_or_create();
	static AudioDiskStreamer *get_singleton() { return singleton; }
	static void shutdown();
	static Dictionary get_stats();

	void add_pipe(AudioDiskPipe *p_pipe);
	void wake();

	~AudioDiskStreamer();
};

class AudioStreamPlaybackDisk : public AudioStreamPlaybackResampled {
	GDCLASS(AudioStreamPlaybackDisk, AudioStreamPlaybackResampled);

	AudioDiskPipe *pipe = nullptr;
	Ref<AudioStream> stream;
	AudioStreamDiskSource *source = nullptr;

	std::atomic<bool> active{ false };
	std::atomic<double> position{ 0 };
	std::atomic<int> loops{ 0 };
	bool looping_override = false;
	bool looping = false;

	// Audio thread only.
	uint32_t consumer_epoch = 0;
	int current_offset = 0;
	bool refilling = true;

	AudioDiskPipe::Block *_peek();
	void _pop();

protected:
	virtual int _mix_internal(AudioFrame *p_buffer, int p_frames) override;
	virtual float get_stream_sampling_rate() override;

public:
	static Ref<AudioStreamPlaybackDisk> create(const Ref<AudioStream> &p_stream, AudioStreamDiskSource *p_source);

	// Called at the start of every audio callback. A thread that is marked here must never wait, so when its
	// data is late it plays silence. Any other thread (the editor's waveform preview, the movie writer, a script
	// calling mix_audio) decodes on the spot instead, which gives the same samples as a stream in memory. The
	// main thread is never marked.
	static void mark_realtime_thread();
	static bool is_realtime_thread();

	virtual void start(double p_from_pos = 0.0) override;
	virtual void stop() override;
	virtual bool is_playing() const override;

	virtual int get_loop_count() const override;
	virtual bool get_loop_range(double &r_begin, double &r_end) const override;

	virtual double get_playback_position() const override;
	virtual void seek(double p_time) override;

	virtual void tag_used_streams() override;

	virtual void set_parameter(const StringName &p_name, const Variant &p_value) override;
	virtual Variant get_parameter(const StringName &p_name) const override;

	AudioStreamPlaybackDisk() {}
	~AudioStreamPlaybackDisk();
};
