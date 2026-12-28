/**************************************************************************/
/*  audio_stream_disk.cpp                                                 */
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

#include "audio_stream_disk.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/io/file_access_pack.h"
#include "core/object/class_db.h"

AudioDiskStreamer *AudioDiskStreamer::singleton = nullptr;
Mutex AudioDiskStreamer::singleton_mutex;
std::atomic<uint64_t> AudioDiskStreamer::underruns{ 0 };
std::atomic<uint64_t> AudioDiskStreamer::blocks_decoded{ 0 };

static thread_local bool realtime_thread = false;

// ---------------------------------------------------------------------------------------------------------------
// AudioStreamDiskFile
// ---------------------------------------------------------------------------------------------------------------

bool AudioStreamDiskFile::needs_memory_copy(const String &p_path) {
	PackedData *packed = PackedData::get_singleton();
	return packed && packed->is_file_encrypted(p_path);
}

Ref<Resource> ResourceFormatLoaderAudioStreamDiskFile::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		if (r_error) {
			*r_error = ERR_CANT_OPEN;
		}
		return Ref<Resource>();
	}
	Ref<AudioStreamDiskFile> file;
	file.instantiate();
	file->set_size((int64_t)f->get_length());
	if (r_error) {
		*r_error = OK;
	}
	return file;
}

void ResourceFormatLoaderAudioStreamDiskFile::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back(AudioStreamDiskFile::EXTENSION);
}

bool ResourceFormatLoaderAudioStreamDiskFile::handles_type(const String &p_type) const {
	return p_type == "AudioStreamDiskFile";
}

String ResourceFormatLoaderAudioStreamDiskFile::get_resource_type(const String &p_path) const {
	if (p_path.get_extension().to_lower() == AudioStreamDiskFile::EXTENSION) {
		return "AudioStreamDiskFile";
	}
	return String();
}

// ---------------------------------------------------------------------------------------------------------------
// AudioDiskPipe
// ---------------------------------------------------------------------------------------------------------------

AudioDiskPipe::AudioDiskPipe(const Ref<AudioStream> &p_stream, AudioStreamDiskSource *p_source, int p_block_count) {
	stream = p_stream;
	source = p_source;
	block_count = MAX(p_block_count, 2);
	blocks = memnew_arr(Block, block_count);
	AudioFrame *frames = memnew_arr(AudioFrame, (size_t)block_count * BLOCK_FRAMES);
	for (int i = 0; i < block_count; i++) {
		blocks[i].data = frames + (size_t)i * BLOCK_FRAMES;
	}
}

AudioDiskPipe::~AudioDiskPipe() {
	if (blocks) {
		memdelete_arr(blocks[0].data);
		memdelete_arr(blocks);
	}
}

void AudioDiskPipe::_wake() {
	AudioDiskStreamer *s = streamer.load();
	if (s && !wake_flag.exchange(true)) {
		s->wake();
	}
}

void AudioDiskPipe::request_start(double p_from_pos) {
	target.store(p_from_pos);
	start_pending.store(true);
	stopped.store(false);
	epoch.fetch_add(1);
	wake_flag.store(true);
	AudioDiskStreamer *s = streamer.load();
	if (s) {
		s->wake();
	}
}

void AudioDiskPipe::request_seek(double p_pos) {
	target.store(p_pos);
	epoch.fetch_add(1);
	wake_flag.store(true);
	AudioDiskStreamer *s = streamer.load();
	if (s) {
		s->wake();
	}
}

void AudioDiskPipe::set_looping(int p_looping) {
	looping.store(p_looping);
}

void AudioDiskPipe::_fill_block(Block &r_block) {
	r_block.epoch = worker_epoch;
	r_block.start_pos = decoder->get_playback_position();
	r_block.loops = loop_base + decoder->get_loop_count();
	r_block.eof = false;

	int n = 0;
	while (n < BLOCK_FRAMES) {
		const int chunk = MIN((int)SUBSTEP_FRAMES, BLOCK_FRAMES - n);
		const int loops_before = decoder->get_loop_count();
		int got = decoder->mix_source_frames(r_block.data + n, chunk);
		if (got < 0) {
			got = 0;
		}
		n += got;
		if (!decoder->is_playing() || got < chunk) {
			// The end of the stream, or a decoding error (the codecs return fewer frames than asked for only then).
			r_block.eof = true;
			eof = true;
			break;
		}
		if (decoder->get_loop_count() != loops_before) {
			// Looped: end the block here so that the position and loop count of a block are exact at its start.
			break;
		}
	}
	r_block.frames = n;
}

bool AudioDiskPipe::service(int p_max_blocks) {
	MutexLock lock(mutex);
	if (closed.load() || failed || stopped.load()) {
		return false;
	}

	if (decoder.is_null()) {
		decoder = source->create_disk_decoder();
		if (decoder.is_null()) {
			failed = true;
			return false;
		}
		// The decoder is read with mix_source_frames() only. Its start() must not keep 128 frames for a resampler of its own.
		decoder->set_decode_only(true);
		applied_looping = -2;
	}

	int produced = 0;
	while (true) {
		const uint32_t e = epoch.load();
		if (e != worker_epoch) {
			worker_epoch = e;
			const double t = target.load();
			if (start_pending.exchange(false)) {
				decoder->start(t);
				loop_base = 0;
			} else if (decoder->is_playing()) {
				decoder->seek(t);
			} else {
				// The decoder reached the end of the file while the playback is still playing out what was
				// buffered: start it again, and keep counting the loops of the playback.
				loop_base += decoder->get_loop_count();
				decoder->start(t);
			}
			eof = false;
		}

		const int l = looping.load();
		if (l != applied_looping) {
			applied_looping = l;
			decoder->set_parameter(SNAME("looping"), l < 0 ? Variant() : Variant(l != 0));
		}

		if (eof || produced >= p_max_blocks || stopped.load()) {
			break;
		}
		const uint32_t t = tail.load();
		if (t - head.load() >= (uint32_t)block_count) {
			break;
		}

		_fill_block(blocks[t % block_count]);
		tail.store(t + 1);
		produced++;
		AudioDiskStreamer::blocks_decoded.fetch_add(1, std::memory_order_relaxed);
	}
	return produced > 0;
}

// ---------------------------------------------------------------------------------------------------------------
// AudioDiskStreamer
// ---------------------------------------------------------------------------------------------------------------

AudioDiskStreamer *AudioDiskStreamer::get_or_create() {
#ifdef THREADS_ENABLED
	MutexLock lock(singleton_mutex);
	if (!singleton) {
		singleton = memnew(AudioDiskStreamer);
		Thread::Settings settings;
		settings.priority = Thread::PRIORITY_HIGH; // It feeds the audio thread, so it should not queue behind game threads.
		singleton->thread.start(_thread_func, singleton, settings);
	}
	return singleton;
#else
	return nullptr;
#endif
}

void AudioDiskStreamer::shutdown() {
	MutexLock lock(singleton_mutex);
	if (!singleton) {
		return;
	}
	AudioDiskStreamer *s = singleton;
	singleton = nullptr;
	memdelete(s);
}

Dictionary AudioDiskStreamer::get_stats() {
	Dictionary d;
	d["underruns"] = (int64_t)underruns.load();
	d["blocks_decoded"] = (int64_t)blocks_decoded.load();
	int64_t count = 0;
	int64_t bytes = 0;
	{
		MutexLock lock(singleton_mutex);
		if (singleton) {
			MutexLock list_lock(singleton->list_mutex);
			for (AudioDiskPipe *p : singleton->pipes) {
				if (!p->closed.load()) {
					count++;
					bytes += (int64_t)p->block_count * AudioDiskPipe::BLOCK_FRAMES * (int64_t)sizeof(AudioFrame);
				}
			}
		}
	}
	d["streams"] = count;
	d["buffer_bytes"] = bytes;
	d["threaded"] = singleton != nullptr;
	return d;
}

void AudioDiskStreamer::_thread_func(void *p_self) {
	static_cast<AudioDiskStreamer *>(p_self)->_run();
}

void AudioDiskStreamer::_run() {
	Thread::set_name("AudioDiskStreamer");
	while (true) {
		semaphore.wait();
		if (exit_requested.load()) {
			break;
		}
		// Several wake-ups that arrived together are served by one pass.
		while (semaphore.try_wait()) {
		}

		LocalVector<AudioDiskPipe *> work;
		LocalVector<AudioDiskPipe *> dead;
		{
			MutexLock lock(list_mutex);
			for (int i = (int)pipes.size() - 1; i >= 0; i--) {
				if (pipes[i]->closed.load()) {
					dead.push_back(pipes[i]);
					pipes.remove_at_unordered(i);
				} else {
					work.push_back(pipes[i]);
				}
			}
		}
		for (AudioDiskPipe *p : dead) {
			memdelete(p);
		}
		for (AudioDiskPipe *p : work) {
			p->wake_flag.store(false);
			p->service(p->block_count);
		}
	}
}

void AudioDiskStreamer::add_pipe(AudioDiskPipe *p_pipe) {
	p_pipe->streamer.store(this);
	MutexLock lock(list_mutex);
	pipes.push_back(p_pipe);
}

void AudioDiskStreamer::wake() {
	semaphore.post();
}

AudioDiskStreamer::~AudioDiskStreamer() {
#ifdef THREADS_ENABLED
	if (thread.is_started()) {
		exit_requested.store(true);
		semaphore.post();
		thread.wait_to_finish();
	}
#endif
	MutexLock lock(list_mutex);
	for (AudioDiskPipe *p : pipes) {
		if (p->closed.load()) {
			memdelete(p);
		} else {
			// Still owned by its playback, which will now free it itself.
			p->streamer.store(nullptr);
		}
	}
	pipes.clear();
}

// ---------------------------------------------------------------------------------------------------------------
// AudioStreamPlaybackDisk
// ---------------------------------------------------------------------------------------------------------------

void AudioStreamPlaybackDisk::mark_realtime_thread() {
	if (!realtime_thread && !Thread::is_main_thread()) {
		realtime_thread = true;
	}
}

bool AudioStreamPlaybackDisk::is_realtime_thread() {
	return realtime_thread;
}

Ref<AudioStreamPlaybackDisk> AudioStreamPlaybackDisk::create(const Ref<AudioStream> &p_stream, AudioStreamDiskSource *p_source) {
	ERR_FAIL_COND_V(p_stream.is_null() || !p_source, Ref<AudioStreamPlaybackDisk>());

	int buffer_ms = 500;
	if (ProjectSettings::get_singleton() && ProjectSettings::get_singleton()->has_setting("audio/streaming/buffer_ms")) {
		buffer_ms = GLOBAL_GET("audio/streaming/buffer_ms");
	}
	const double rate = MAX(8000.0f, p_source->get_disk_sample_rate());
	const int block_count = CLAMP((int)Math::ceil(buffer_ms * 0.001 * rate / AudioDiskPipe::BLOCK_FRAMES), 4, 256);

	Ref<AudioStreamPlaybackDisk> playback;
	playback.instantiate();
	playback->stream = p_stream;
	playback->source = p_source;
	playback->pipe = memnew(AudioDiskPipe(p_stream, p_source, block_count));
	AudioDiskStreamer *streamer = AudioDiskStreamer::get_or_create();
	if (streamer) {
		streamer->add_pipe(playback->pipe);
	}
	return playback;
}

AudioStreamPlaybackDisk::~AudioStreamPlaybackDisk() {
	if (!pipe) {
		return;
	}
	// Never wait here: this can run on the audio thread. The worker frees the pipe (and closes the file) when it
	// next looks at its list.
	AudioDiskStreamer *s = pipe->streamer.load();
	if (s) {
		pipe->closed.store(true);
		s->wake();
	} else {
		memdelete(pipe);
	}
	pipe = nullptr;
}

float AudioStreamPlaybackDisk::get_stream_sampling_rate() {
	return source->get_disk_sample_rate();
}

void AudioStreamPlaybackDisk::start(double p_from_pos) {
	if (p_from_pos >= stream->get_length() || p_from_pos < 0) {
		p_from_pos = 0;
	}
	loops.store(0);
	position.store(p_from_pos);
	active.store(true);
	pipe->request_start(p_from_pos);
	begin_resample();
	if (Thread::is_main_thread()) {
		// Have the first blocks ready before the first mix, so that the sound starts as fast as one from memory.
		pipe->service(2);
	}
}

void AudioStreamPlaybackDisk::stop() {
	active.store(false);
	pipe->stopped.store(true);
}

bool AudioStreamPlaybackDisk::is_playing() const {
	return active.load();
}

int AudioStreamPlaybackDisk::get_loop_count() const {
	return loops.load();
}

bool AudioStreamPlaybackDisk::get_loop_range(double &r_begin, double &r_end) const {
	if (stream.is_null() || !(looping_override ? looping : stream->has_loop())) {
		return false;
	}
	r_begin = source->get_disk_loop_offset();
	r_end = stream->get_length();
	return r_end > r_begin;
}

double AudioStreamPlaybackDisk::get_playback_position() const {
	return position.load();
}

void AudioStreamPlaybackDisk::seek(double p_time) {
	if (!active.load()) {
		return;
	}
	if (p_time >= stream->get_length() || p_time < 0) {
		p_time = 0;
	}
	position.store(p_time);
	pipe->request_seek(p_time);
	if (Thread::is_main_thread()) {
		pipe->service(2);
	}
}

void AudioStreamPlaybackDisk::tag_used_streams() {
	stream->tag_used(get_playback_position());
}

void AudioStreamPlaybackDisk::set_parameter(const StringName &p_name, const Variant &p_value) {
	if (p_name == SNAME("looping")) {
		if (p_value == Variant()) {
			looping_override = false;
			looping = false;
			pipe->set_looping(-1);
		} else {
			looping_override = true;
			looping = p_value;
			pipe->set_looping(looping ? 1 : 0);
		}
	}
}

Variant AudioStreamPlaybackDisk::get_parameter(const StringName &p_name) const {
	if (looping_override && p_name == SNAME("looping")) {
		return looping;
	}
	return Variant();
}

AudioDiskPipe::Block *AudioStreamPlaybackDisk::_peek() {
	const uint32_t t = pipe->tail.load();
	uint32_t h = pipe->head.load();
	while (h != t) {
		AudioDiskPipe::Block *b = &pipe->blocks[h % pipe->block_count];
		const int32_t diff = (int32_t)(b->epoch - consumer_epoch);
		if (diff < 0) {
			// Decoded for a position that was replaced by a seek in the meantime.
			h++;
			pipe->head.store(h);
			current_offset = 0;
			continue;
		}
		if (diff > 0) {
			// A newer request than the one this playback has seen: everything before it is obsolete.
			consumer_epoch = b->epoch;
			current_offset = 0;
		}
		return b;
	}
	return nullptr;
}

void AudioStreamPlaybackDisk::_pop() {
	const uint32_t h = pipe->head.load() + 1;
	pipe->head.store(h);
	current_offset = 0;
	if (pipe->tail.load() - h <= (uint32_t)pipe->block_count / 2) {
		pipe->_wake();
	}
}

int AudioStreamPlaybackDisk::_mix_internal(AudioFrame *p_buffer, int p_frames) {
	if (!active.load()) {
		return 0;
	}

	const uint32_t requested_epoch = pipe->epoch.load();
	if ((int32_t)(requested_epoch - consumer_epoch) > 0) {
		consumer_epoch = requested_epoch;
		current_offset = 0;
		refilling = true;
	}

	const bool may_wait = !is_realtime_thread() || !pipe->streamer.load();
	const double rate = source->get_disk_sample_rate();

	int done = 0;
	while (done < p_frames) {
		AudioDiskPipe::Block *b = _peek();
		if (!b) {
			if (may_wait) {
				// A thread that may wait decodes the next block itself.
				if (pipe->service(1) || pipe->tail.load() != pipe->head.load()) {
					// Decoded one, or the worker was faster and has blocks ready.
					continue;
				}
				// Nothing more to decode: the stream is over (its last block was consumed and popped), or its decoder failed.
				for (int i = done; i < p_frames; i++) {
					p_buffer[i] = AudioFrame(0, 0);
				}
				active.store(false);
				return done;
			}
			// The worker is late. Play silence and carry on from the same position when its data is there.
			if (!refilling) {
				AudioDiskStreamer::underruns.fetch_add(1, std::memory_order_relaxed);
			}
			for (int i = done; i < p_frames; i++) {
				p_buffer[i] = AudioFrame(0, 0);
			}
			pipe->_wake();
			return p_frames;
		}
		refilling = false;

		const int n = MIN(p_frames - done, b->frames - current_offset);
		if (n > 0) {
			memcpy(p_buffer + done, b->data + current_offset, sizeof(AudioFrame) * n);
			current_offset += n;
			done += n;
		}
		position.store(b->start_pos + double(current_offset) / rate);
		loops.store(b->loops);

		if (current_offset >= b->frames) {
			const bool was_last = b->eof;
			_pop();
			if (was_last) {
				for (int i = done; i < p_frames; i++) {
					p_buffer[i] = AudioFrame(0, 0);
				}
				active.store(false);
				return done;
			}
		}
	}
	return done;
}
