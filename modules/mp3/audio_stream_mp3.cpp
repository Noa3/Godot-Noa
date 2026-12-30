/**************************************************************************/
/*  audio_stream_mp3.cpp                                                  */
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

#define DR_MP3_FLOAT_OUTPUT
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO

#include "audio_stream_mp3.h"

#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "core/object/class_db.h"
#include "servers/audio/audio_server.h"

#include <thirdparty/dr_libs/dr_bridge.h>

static size_t _mp3_file_read(void *p_user, void *p_out, size_t p_bytes) {
	return static_cast<FileAccess *>(p_user)->get_buffer((uint8_t *)p_out, p_bytes);
}

static drmp3_bool32 _mp3_file_seek(void *p_user, int p_offset, drmp3_seek_origin p_origin) {
	FileAccess *f = static_cast<FileAccess *>(p_user);
	switch (p_origin) {
		case DRMP3_SEEK_SET: {
			f->seek(p_offset);
		} break;
		case DRMP3_SEEK_CUR: {
			f->seek(f->get_position() + p_offset);
		} break;
		case DRMP3_SEEK_END: {
			f->seek_end(p_offset);
		} break;
	}
	return DRMP3_TRUE;
}

static drmp3_bool32 _mp3_file_tell(void *p_user, drmp3_int64 *r_cursor) {
	*r_cursor = static_cast<FileAccess *>(p_user)->get_position();
	return DRMP3_TRUE;
}

int AudioStreamPlaybackMP3::_mix_internal(AudioFrame *p_buffer, int p_frames) {
	if (!active) {
		return 0;
	}

	int todo = p_frames;

	int frames_mixed_this_step = p_frames;

	int beat_length_frames = -1;
	bool use_loop = looping_override ? looping : mp3_stream->loop;

	bool beat_loop = use_loop && mp3_stream->get_bpm() > 0 && mp3_stream->get_beat_count() > 0;
	if (beat_loop) {
		beat_length_frames = mp3_stream->get_beat_count() * mp3_stream->sample_rate * 60 / mp3_stream->get_bpm();
	}

	while (todo && active) {
		drmp3d_sample_t buf_frame[2];

		int samples_mixed = drmp3_read_pcm_frames_f32(&mp3d, 1, buf_frame);

		if (samples_mixed) {
			p_buffer[p_frames - todo] = AudioFrame(buf_frame[0], buf_frame[mp3d.channels - 1]);
			if (loop_fade_remaining < FADE_SIZE) {
				p_buffer[p_frames - todo] += loop_fade[loop_fade_remaining] * (float(FADE_SIZE - loop_fade_remaining) / float(FADE_SIZE));
				loop_fade_remaining++;
			}
			--todo;
			++frames_mixed;

			if (beat_loop && (int)frames_mixed >= beat_length_frames) {
				for (int i = 0; i < FADE_SIZE; i++) {
					samples_mixed = drmp3_read_pcm_frames_f32(&mp3d, 1, buf_frame);
					loop_fade[i] = AudioFrame(buf_frame[0], buf_frame[mp3d.channels - 1]);
					if (!samples_mixed) {
						break;
					}
				}
				loop_fade_remaining = 0;
				seek(mp3_stream->loop_offset);
				loops++;
			}
		}

		else {
			//EOF
			if (use_loop) {
				seek(mp3_stream->loop_offset);
				loops++;
			} else {
				frames_mixed_this_step = p_frames - todo;
				//fill remainder with silence
				for (int i = p_frames - todo; i < p_frames; i++) {
					p_buffer[i] = AudioFrame(0, 0);
				}
				active = false;
				todo = 0;
			}
		}
	}
	return frames_mixed_this_step;
}

float AudioStreamPlaybackMP3::get_stream_sampling_rate() {
	return mp3_stream->sample_rate;
}

void AudioStreamPlaybackMP3::start(double p_from_pos) {
	active = true;
	seek(p_from_pos);
	loops = 0;
	begin_resample();
}

void AudioStreamPlaybackMP3::stop() {
	active = false;
}

bool AudioStreamPlaybackMP3::is_playing() const {
	return active;
}

int AudioStreamPlaybackMP3::get_loop_count() const {
	return loops;
}

bool AudioStreamPlaybackMP3::get_loop_range(double &r_begin, double &r_end) const {
	if (mp3_stream.is_null() || !(looping_override ? looping : mp3_stream->loop)) {
		return false;
	}
	r_begin = mp3_stream->get_loop_offset();
	r_end = mp3_stream->get_length();
	return r_end > r_begin;
}

double AudioStreamPlaybackMP3::get_playback_position() const {
	return double(frames_mixed) / mp3_stream->sample_rate;
}

void AudioStreamPlaybackMP3::seek(double p_time) {
	if (!active) {
		return;
	}

	if (p_time >= mp3_stream->get_length()) {
		p_time = 0;
	}

	frames_mixed = uint32_t(mp3_stream->sample_rate * p_time);
	drmp3_seek_to_pcm_frame(&mp3d, (uint64_t)frames_mixed);
}

void AudioStreamPlaybackMP3::tag_used_streams() {
	mp3_stream->tag_used(get_playback_position());
}

void AudioStreamPlaybackMP3::set_is_sample(bool p_is_sample) {
	_is_sample = p_is_sample;
}

bool AudioStreamPlaybackMP3::get_is_sample() const {
	return _is_sample;
}

Ref<AudioSamplePlayback> AudioStreamPlaybackMP3::get_sample_playback() const {
	return sample_playback;
}

void AudioStreamPlaybackMP3::set_sample_playback(const Ref<AudioSamplePlayback> &p_playback) {
	sample_playback = p_playback;
	if (sample_playback.is_valid()) {
		sample_playback->stream_playback = Ref<AudioStreamPlayback>(this);
	}
}

void AudioStreamPlaybackMP3::set_parameter(const StringName &p_name, const Variant &p_value) {
	if (p_name == SNAME("looping")) {
		if (p_value == Variant()) {
			looping_override = false;
			looping = false;
		} else {
			looping_override = true;
			looping = p_value;
		}
	}
}

Variant AudioStreamPlaybackMP3::get_parameter(const StringName &p_name) const {
	if (looping_override && p_name == SNAME("looping")) {
		return looping;
	}
	return Variant();
}

AudioStreamPlaybackMP3::~AudioStreamPlaybackMP3() {
	drmp3_uninit(&mp3d);
}

bool AudioStreamMP3::_use_memory_fallback() {
	MutexLock lock(memory_mutex);
	if (memory_fallback == 0) {
		memory_fallback = 1;
		const String path = stream_file.is_valid() ? stream_file->get_path() : String();
		if (data.is_empty() && !path.is_empty() && AudioStreamDiskFile::needs_memory_copy(path)) {
			const Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(path);
			if (!bytes.is_empty()) {
				WARN_PRINT(vformat("'%s' is in an encrypted PCK, where every open file is decrypted into memory, so it cannot be streamed from disk. It is kept in memory instead.", path));
				data = bytes;
				memory_fallback = 2;
			}
		}
	}
	return memory_fallback == 2;
}

Ref<AudioStreamPlayback> AudioStreamMP3::instantiate_playback() {
	Ref<AudioStreamPlaybackMP3> mp3s;

	if (is_streamed() && !_use_memory_fallback()) {
		return AudioStreamPlaybackDisk::create(Ref<AudioStream>(this), this);
	}

	ERR_FAIL_COND_V_MSG(data.is_empty(), mp3s,
			"This AudioStreamMP3 does not have an audio file assigned "
			"to it. AudioStreamMP3 should not be created from the "
			"inspector or with `.new()`. Instead, load an audio file.");

	mp3s.instantiate();
	mp3s->mp3_stream = Ref<AudioStreamMP3>(this);

	int success = drmp3_init_memory(&mp3s->mp3d, data.ptr(), data.size(), (drmp3_allocation_callbacks *)&dr_alloc_calls);

	if (success && !seek_table.is_empty()) {
		drmp3_bind_seek_table(&mp3s->mp3d, seek_table.size(), seek_table.ptr());
	}

	mp3s->frames_mixed = 0;
	mp3s->active = false;
	mp3s->loops = 0;

	ERR_FAIL_COND_V(!success, Ref<AudioStreamPlaybackMP3>());

	return mp3s;
}

Ref<AudioStreamPlaybackResampled> AudioStreamMP3::create_disk_decoder() const {
	ERR_FAIL_COND_V(stream_file.is_null(), Ref<AudioStreamPlaybackResampled>());
	Ref<FileAccess> f = FileAccess::open(stream_file->get_path(), FileAccess::READ);
	ERR_FAIL_COND_V_MSG(f.is_null(), Ref<AudioStreamPlaybackResampled>(), vformat("Can't open the audio file '%s' to stream it.", stream_file->get_path()));

	Ref<AudioStreamPlaybackMP3> mp3s;
	mp3s.instantiate();
	mp3s->mp3_stream = Ref<AudioStreamMP3>(const_cast<AudioStreamMP3 *>(this));
	mp3s->file = f;

	const int success = drmp3_init(&mp3s->mp3d, _mp3_file_read, _mp3_file_seek, _mp3_file_tell, nullptr, f.ptr(), (drmp3_allocation_callbacks *)&dr_alloc_calls);
	ERR_FAIL_COND_V_MSG(!success, Ref<AudioStreamPlaybackResampled>(), vformat("Failed to decode the mp3 file '%s'.", stream_file->get_path()));
	if (!seek_table.is_empty()) {
		drmp3_bind_seek_table(&mp3s->mp3d, seek_table.size(), const_cast<drmp3_seek_point *>(seek_table.ptr()));
	}

	mp3s->frames_mixed = 0;
	mp3s->active = false;
	mp3s->loops = 0;
	return mp3s;
}

bool AudioStreamMP3::is_streamed() const {
	return stream_file.is_valid();
}

void AudioStreamMP3::make_streamed(const Ref<Resource> &p_file) {
	ERR_FAIL_COND(p_file.is_null());
	stream_file = p_file;
	data.reset();
}

void AudioStreamMP3::set_stream_file(const Ref<Resource> &p_file) {
	stream_file = p_file;
}

Ref<Resource> AudioStreamMP3::get_stream_file() const {
	return stream_file;
}

// Layout of the stream info: version, sampling rate, channels, length, number of seek points, then per seek point
// the byte position, PCM frame index, MP3 frames to discard and PCM frames to discard.
void AudioStreamMP3::set_stream_info(const Vector<uint8_t> &p_info) {
	if (p_info.is_empty()) {
		return;
	}
	const uint8_t *r = p_info.ptr();
	ERR_FAIL_COND(p_info.size() < 24);
	ERR_FAIL_COND_MSG(decode_uint32(r) != 1, "Unknown MP3 stream info version.");
	sample_rate = decode_uint32(r + 4);
	channels = decode_uint32(r + 8);
	length = (float)decode_double(r + 12);
	const uint32_t count = decode_uint32(r + 20);
	ERR_FAIL_COND((uint64_t)p_info.size() < 24 + (uint64_t)count * 20);
	seek_table.resize(count);
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *e = r + 24 + (size_t)i * 20;
		seek_table[i].seekPosInBytes = decode_uint64(e);
		seek_table[i].pcmFrameIndex = decode_uint64(e + 8);
		seek_table[i].mp3FramesToDiscard = decode_uint16(e + 16);
		seek_table[i].pcmFramesToDiscard = decode_uint16(e + 18);
	}
}

Vector<uint8_t> AudioStreamMP3::get_stream_info() const {
	Vector<uint8_t> info;
	if (!is_streamed()) {
		return info;
	}
	info.resize(24 + (size_t)seek_table.size() * 20);
	uint8_t *w = info.ptrw();
	encode_uint32(1, w);
	encode_uint32((uint32_t)sample_rate, w + 4);
	encode_uint32((uint32_t)channels, w + 8);
	encode_double((double)length, w + 12);
	encode_uint32(seek_table.size(), w + 20);
	for (uint32_t i = 0; i < seek_table.size(); i++) {
		uint8_t *e = w + 24 + (size_t)i * 20;
		encode_uint64(seek_table[i].seekPosInBytes, e);
		encode_uint64(seek_table[i].pcmFrameIndex, e + 8);
		encode_uint16(seek_table[i].mp3FramesToDiscard, e + 16);
		encode_uint16(seek_table[i].pcmFramesToDiscard, e + 18);
	}
	return info;
}

void AudioStreamMP3::set_data(const Vector<uint8_t> &p_data) {
	if (p_data.is_empty() && is_streamed()) {
		// The stored resource of a streamed stream has no data; it is read from the file.
		return;
	}
	drmp3 *mp3d = memnew(drmp3);
	int success = drmp3_init_memory(mp3d, p_data.ptr(), p_data.size(), (drmp3_allocation_callbacks *)&dr_alloc_calls);
	if (!success || mp3d->sampleRate == 0) {
		memdelete(mp3d);
		ERR_FAIL_MSG("Failed to decode mp3 file. Make sure it is a valid mp3 audio file.");
	}

	drmp3_uint64 pcm_frames;
	drmp3_uint64 mp3_frames;
	drmp3_get_mp3_and_pcm_frame_count(mp3d, &mp3_frames, &pcm_frames);

	channels = mp3d->channels;
	sample_rate = mp3d->sampleRate;
	length = float(pcm_frames) / (mp3d->sampleRate);

	// Initialize seek table.
	drmp3_uint32 seek_count = mp3_frames / 20;
	seek_table.resize(seek_count);
	if (!drmp3_calculate_seek_points(mp3d, &seek_count, seek_table.ptr())) {
		seek_table.reset();
	}

	drmp3_uninit(mp3d);
	memdelete(mp3d);

	data = p_data;
}

Vector<uint8_t> AudioStreamMP3::get_data() const {
	return Vector<uint8_t>(data);
}

void AudioStreamMP3::set_loop(bool p_enable) {
	loop = p_enable;
}

bool AudioStreamMP3::has_loop() const {
	return loop;
}

void AudioStreamMP3::set_loop_offset(double p_seconds) {
	loop_offset = p_seconds;
}

double AudioStreamMP3::get_loop_offset() const {
	return loop_offset;
}

double AudioStreamMP3::get_length() const {
	return length;
}

bool AudioStreamMP3::is_monophonic() const {
	return false;
}

void AudioStreamMP3::get_parameter_list(List<Parameter> *r_parameters) {
	r_parameters->push_back(Parameter(PropertyInfo(Variant::BOOL, "looping", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_DEFAULT | PROPERTY_USAGE_CHECKABLE), Variant()));
}

void AudioStreamMP3::set_bpm(double p_bpm) {
	ERR_FAIL_COND(p_bpm < 0);
	bpm = p_bpm;
	emit_changed();
}

double AudioStreamMP3::get_bpm() const {
	return bpm;
}

void AudioStreamMP3::set_beat_count(int p_beat_count) {
	ERR_FAIL_COND(p_beat_count < 0);
	beat_count = p_beat_count;
	emit_changed();
}

int AudioStreamMP3::get_beat_count() const {
	return beat_count;
}

void AudioStreamMP3::set_bar_beats(int p_bar_beats) {
	ERR_FAIL_COND(p_bar_beats < 0);
	bar_beats = p_bar_beats;
	emit_changed();
}

int AudioStreamMP3::get_bar_beats() const {
	return bar_beats;
}

Ref<AudioSample> AudioStreamMP3::generate_sample() const {
	const int mix_rate = AudioServer::get_singleton()->get_mix_rate();
	Ref<AudioSample> sample;
	sample.instantiate();
	sample->stream = this;
	sample->loop_mode = loop ? AudioSample::LoopMode::LOOP_FORWARD : AudioSample::LoopMode::LOOP_DISABLED;
	sample->sample_rate = mix_rate;
	sample->loop_begin = Math::round(loop_offset * mix_rate);
	sample->loop_end = 0;
	return sample;
}

Ref<AudioStreamMP3> AudioStreamMP3::load_from_buffer(const Vector<uint8_t> &p_stream_data) {
	Ref<AudioStreamMP3> mp3_stream;
	mp3_stream.instantiate();
	mp3_stream->set_data(p_stream_data);
	ERR_FAIL_COND_V_MSG(mp3_stream->get_data().is_empty(), Ref<AudioStreamMP3>(), "MP3 decoding failed. Check that your data is a valid MP3 audio stream.");
	return mp3_stream;
}

Ref<AudioStreamMP3> AudioStreamMP3::load_from_file(const String &p_path) {
	const Vector<uint8_t> stream_data = FileAccess::get_file_as_bytes(p_path);
	ERR_FAIL_COND_V_MSG(stream_data.is_empty(), Ref<AudioStreamMP3>(), vformat("Cannot open file '%s'.", p_path));
	return load_from_buffer(stream_data);
}

void AudioStreamMP3::_bind_methods() {
	ClassDB::bind_static_method("AudioStreamMP3", D_METHOD("load_from_buffer", "stream_data"), &AudioStreamMP3::load_from_buffer);
	ClassDB::bind_static_method("AudioStreamMP3", D_METHOD("load_from_file", "path"), &AudioStreamMP3::load_from_file);

	ClassDB::bind_method(D_METHOD("set_data", "data"), &AudioStreamMP3::set_data);
	ClassDB::bind_method(D_METHOD("get_data"), &AudioStreamMP3::get_data);

	ClassDB::bind_method(D_METHOD("set_stream_file", "file"), &AudioStreamMP3::set_stream_file);
	ClassDB::bind_method(D_METHOD("get_stream_file"), &AudioStreamMP3::get_stream_file);
	ClassDB::bind_method(D_METHOD("set_stream_info", "info"), &AudioStreamMP3::set_stream_info);
	ClassDB::bind_method(D_METHOD("get_stream_info"), &AudioStreamMP3::get_stream_info);
	ClassDB::bind_method(D_METHOD("is_streamed"), &AudioStreamMP3::is_streamed);

	ClassDB::bind_method(D_METHOD("set_loop", "enable"), &AudioStreamMP3::set_loop);
	ClassDB::bind_method(D_METHOD("has_loop"), &AudioStreamMP3::has_loop);

	ClassDB::bind_method(D_METHOD("set_loop_offset", "seconds"), &AudioStreamMP3::set_loop_offset);
	ClassDB::bind_method(D_METHOD("get_loop_offset"), &AudioStreamMP3::get_loop_offset);

	ClassDB::bind_method(D_METHOD("set_bpm", "bpm"), &AudioStreamMP3::set_bpm);
	ClassDB::bind_method(D_METHOD("get_bpm"), &AudioStreamMP3::get_bpm);

	ClassDB::bind_method(D_METHOD("set_beat_count", "count"), &AudioStreamMP3::set_beat_count);
	ClassDB::bind_method(D_METHOD("get_beat_count"), &AudioStreamMP3::get_beat_count);

	ClassDB::bind_method(D_METHOD("set_bar_beats", "count"), &AudioStreamMP3::set_bar_beats);
	ClassDB::bind_method(D_METHOD("get_bar_beats"), &AudioStreamMP3::get_bar_beats);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "data", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_data", "get_data");
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "stream_file", PROPERTY_HINT_RESOURCE_TYPE, "Resource", PROPERTY_USAGE_NO_EDITOR), "set_stream_file", "get_stream_file");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_BYTE_ARRAY, "stream_info", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_stream_info", "get_stream_info");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bpm", PROPERTY_HINT_RANGE, "0,400,0.01,or_greater"), "set_bpm", "get_bpm");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "beat_count", PROPERTY_HINT_RANGE, "0,512,1,or_greater"), "set_beat_count", "get_beat_count");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bar_beats", PROPERTY_HINT_RANGE, "2,32,1,or_greater"), "set_bar_beats", "get_bar_beats");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "loop"), "set_loop", "has_loop");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "loop_offset"), "set_loop_offset", "get_loop_offset");
}
