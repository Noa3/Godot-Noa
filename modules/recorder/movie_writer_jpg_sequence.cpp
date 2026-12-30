/**************************************************************************/
/*  movie_writer_jpg_sequence.cpp                                         */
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

#include "movie_writer_jpg_sequence.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"

uint32_t MovieWriterJPGSequence::get_audio_mix_rate() const {
	return mix_rate;
}

AuSE::SpeakerMode MovieWriterJPGSequence::get_audio_speaker_mode() const {
	return speaker_mode;
}

void MovieWriterJPGSequence::get_supported_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("jpg");
}

bool MovieWriterJPGSequence::handles_file(const String &p_path) const {
	return p_path.has_extension("jpg") || p_path.has_extension("jpeg");
}

String MovieWriterJPGSequence::zeros_str(uint32_t p_index) {
	return String::num_int64(p_index).pad_zeros(MAX_TRAILING_ZEROS);
}

Error MovieWriterJPGSequence::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	base_path = p_base_path.get_basename();
	if (base_path.is_relative_path()) {
		base_path = "res://" + base_path;
	}

	{
		// Remove existing files before writing anew.
		Ref<DirAccess> d = DirAccess::open(base_path.get_base_dir());
		ERR_FAIL_COND_V(d.is_null(), FAILED);
		const String file = base_path.get_file();
		uint32_t idx = 0;
		while (d->remove(file + zeros_str(idx++) + ".jpg") == OK) {
		}
	}

	f_wav = FileAccess::open(base_path + ".wav", FileAccess::WRITE_READ);
	ERR_FAIL_COND_V(f_wav.is_null(), ERR_CANT_OPEN);
	fps = p_fps;
	frame_count = 0;

	uint32_t channels = 2;
	switch (speaker_mode) {
		case AuSE::SPEAKER_MODE_STEREO:
			channels = 2;
			break;
		case AuSE::SPEAKER_SURROUND_31:
			channels = 4;
			break;
		case AuSE::SPEAKER_SURROUND_51:
			channels = 6;
			break;
		case AuSE::SPEAKER_SURROUND_71:
			channels = 8;
			break;
	}
	const uint32_t bits_per_sample = 32;
	const uint32_t blockalign = bits_per_sample / 8 * channels;
	audio_block_size = (mix_rate / fps) * blockalign;

	f_wav->store_buffer((const uint8_t *)"RIFF", 4);
	f_wav->store_32(4 + 8 + 16 + 8); // Updated at the end.
	f_wav->store_buffer((const uint8_t *)"WAVE", 4);
	f_wav->store_buffer((const uint8_t *)"fmt ", 4);
	f_wav->store_32(16);
	f_wav->store_16(1); // PCM.
	f_wav->store_16(channels);
	f_wav->store_32(mix_rate);
	f_wav->store_32(mix_rate * blockalign);
	f_wav->store_16(blockalign);
	f_wav->store_16(bits_per_sample);
	f_wav->store_buffer((const uint8_t *)"data", 4);
	f_wav->store_32(0);
	wav_data_size_pos = f_wav->get_position();
	return OK;
}

Error MovieWriterJPGSequence::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	ERR_FAIL_COND_V(f_wav.is_null(), ERR_UNCONFIGURED);

	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGB8 && img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGB8);
	}
	Vector<uint8_t> jpg = img->save_jpg_to_buffer(quality);
	ERR_FAIL_COND_V_MSG(jpg.is_empty(), ERR_CANT_CREATE, "Could not encode the JPG frame.");

	Ref<FileAccess> fi = FileAccess::open(base_path + zeros_str(frame_count) + ".jpg", FileAccess::WRITE);
	ERR_FAIL_COND_V(fi.is_null(), ERR_CANT_CREATE);
	fi->store_buffer(jpg.ptr(), jpg.size());
	f_wav->store_buffer((const uint8_t *)p_audio_data, audio_block_size);

	frame_count++;
	return OK;
}

void MovieWriterJPGSequence::write_end() {
	if (f_wav.is_valid()) {
		const uint32_t total_size = 4 + 8 + 16 + 8;
		const uint32_t datasize = f_wav->get_position() - wav_data_size_pos;
		f_wav->seek(4);
		f_wav->store_32(total_size + datasize);
		f_wav->seek(0x28);
		f_wav->store_32(datasize);
		f_wav.unref();
	}
}

MovieWriterJPGSequence::MovieWriterJPGSequence() {
	mix_rate = GLOBAL_GET("editor/movie_writer/mix_rate");
	speaker_mode = AuSE::SpeakerMode(int(GLOBAL_GET("editor/movie_writer/speaker_mode")));
	quality = CLAMP(float(GLOBAL_GET("editor/movie_writer/video_quality")), 0.01f, 1.0f);
}
