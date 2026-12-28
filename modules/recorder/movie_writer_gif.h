/**************************************************************************/
/*  movie_writer_gif.h                                                    */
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

#include "core/io/file_access.h"
#include "core/templates/local_vector.h"
#include "servers/movie_writer/movie_writer.h"

// Animated GIF with a palette of its own for every frame (median cut), optional Floyd-Steinberg dithering and frame
// differencing (only the changed rectangle is stored, unchanged pixels are transparent). No audio.
class MovieWriterGIF : public MovieWriter {
	GDCLASS(MovieWriterGIF, MovieWriter)

	Ref<FileAccess> f;
	String path;
	Size2i size;
	uint32_t fps = 30;
	uint32_t input_frames = 0;
	uint32_t written_frames = 0;
	uint32_t step = 1; // Only every `step` frame is stored when the rate is above 50 frames per second.
	uint64_t delay_cs_done = 0;
	bool dither = true;
	int loops = 0;
	int max_colors = 255;
	int diff_threshold = 6; // Squared color distance below which an unchanged pixel stays transparent.

	LocalVector<uint8_t> previous; // RGB of the last stored frame as a viewer shows it.
	LocalVector<uint8_t> indices;
	LocalVector<uint8_t> work; // Dithering buffer, 3 values per pixel as 16 bit fixed point.

	struct Palette {
		uint8_t rgb[256][3];
		int count = 0;
	};

	void build_palette(const uint8_t *p_rgba, Palette &r_palette) const;
	void write_lzw(const uint8_t *p_indices, size_t p_count, int p_min_code_size);

protected:
	// These formats have no audio. The movie maker still needs an answer.
	virtual uint32_t get_audio_mix_rate() const override { return 48000; }
	virtual AuSE::SpeakerMode get_audio_speaker_mode() const override { return AuSE::SPEAKER_MODE_STEREO; }
	virtual void get_supported_extensions(List<String> *r_extensions) const override;

	virtual Error write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) override;
	virtual Error write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) override;
	virtual void write_end() override;

	virtual bool handles_file(const String &p_path) const override;

public:
	MovieWriterGIF();
};
