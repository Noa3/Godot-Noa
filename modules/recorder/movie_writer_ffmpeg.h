/**************************************************************************/
/*  movie_writer_ffmpeg.h                                                 */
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
#include "servers/movie_writer/movie_writer.h"

// Video files through an ffmpeg that the developer installed (never bundled, never downloaded): the frames go to the
// standard input of an ffmpeg process as raw RGB, the audio is written as WAV and joined at the end. The program is run
// without a shell, with its arguments as a list, and only the path the developer chose or what is on PATH.
class MovieWriterFFmpeg : public MovieWriter {
	GDCLASS(MovieWriterFFmpeg, MovieWriter)

public:
	enum Codec {
		CODEC_AUTO,
		CODEC_AV1,
		CODEC_VP9,
		CODEC_H264,
		CODEC_H265,
		CODEC_PRORES,
		CODEC_CUSTOM,
	};

private:
	uint32_t mix_rate = 48000;
	AuSE::SpeakerMode speaker_mode = AuSE::SPEAKER_MODE_STEREO;

	String ffmpeg;
	String final_path;
	String video_path;
	String wav_path;
	String extension;
	Ref<FileAccess> stdin_pipe;
	Ref<FileAccess> stderr_pipe;
	int64_t pid = 0;
	Ref<FileAccess> f_wav;
	int64_t wav_data_size_pos = 0;
	uint32_t audio_block_size = 0;
	uint32_t fps = 30;
	Size2i size;
	Codec codec = CODEC_AUTO;
	bool with_audio = true;
	bool ten_bit = false;
	float quality = 0.75;
	PackedStringArray extra_args;
	String encoder_used;
	String pix_used;
	String audio_encoder;

	Vector<String> available_encoders() const;
	bool build_video_args(List<String> &r_args);
	void finish_process();

	static String cached_path;
	static bool cached_path_valid;
	static Vector<String> cached_encoders;
	static String cached_encoders_for;

protected:
	virtual uint32_t get_audio_mix_rate() const override;
	virtual AuSE::SpeakerMode get_audio_speaker_mode() const override;
	virtual void get_supported_extensions(List<String> *r_extensions) const override;

	virtual Error write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) override;
	virtual Error write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) override;
	virtual void write_end() override;

	virtual bool handles_file(const String &p_path) const override;

public:
	// The ffmpeg that would be used: the project setting editor/movie_writer/ffmpeg/path, else PATH. Empty if there is none.
	static String find_ffmpeg();
	// Names of the encoders of that ffmpeg (for example "libsvtav1"), empty if there is none.
	static Vector<String> list_encoders();

	MovieWriterFFmpeg();
};
