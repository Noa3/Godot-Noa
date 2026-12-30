/**************************************************************************/
/*  movie_writer_ffmpeg.cpp                                               */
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

#include "movie_writer_ffmpeg.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/os/os.h"

String MovieWriterFFmpeg::cached_path;
bool MovieWriterFFmpeg::cached_path_valid = false;
Vector<String> MovieWriterFFmpeg::cached_encoders;
String MovieWriterFFmpeg::cached_encoders_for;

String MovieWriterFFmpeg::find_ffmpeg() {
	const String chosen = GLOBAL_DEF(PropertyInfo(Variant::STRING, "editor/movie_writer/ffmpeg/path", PROPERTY_HINT_GLOBAL_FILE), "");
	if (!chosen.is_empty()) {
		return FileAccess::exists(chosen) ? chosen : String();
	}
	const bool windows = OS::get_singleton()->get_name() == "Windows";
	const String delimiter = windows ? ";" : ":";
	const String exe = windows ? "ffmpeg.exe" : "ffmpeg";
	for (const String &dir : OS::get_singleton()->get_environment("PATH").split(delimiter, false)) {
		const String candidate = dir.path_join(exe);
		if (FileAccess::exists(candidate)) {
			return candidate;
		}
	}
	return String();
}

Vector<String> MovieWriterFFmpeg::list_encoders() {
	const String path = find_ffmpeg();
	if (path.is_empty()) {
		return Vector<String>();
	}
	if (path == cached_encoders_for) {
		return cached_encoders;
	}
	List<String> args;
	args.push_back("-hide_banner");
	args.push_back("-encoders");
	String output;
	int code = 0;
	Vector<String> found;
	if (OS::get_singleton()->execute(path, args, &output, &code) == OK && code == 0) {
		for (const String &line : output.split("\n")) {
			// " V....D libx264  description": flags, then the name.
			const Vector<String> parts = line.strip_edges().split(" ", false);
			if (parts.size() >= 2 && parts[0].length() == 6 && (parts[0][0] == 'V' || parts[0][0] == 'A')) {
				found.push_back(parts[1]);
			}
		}
	}
	cached_encoders = found;
	cached_encoders_for = path;
	return found;
}

Vector<String> MovieWriterFFmpeg::available_encoders() const {
	return list_encoders();
}

uint32_t MovieWriterFFmpeg::get_audio_mix_rate() const {
	return mix_rate;
}

AuSE::SpeakerMode MovieWriterFFmpeg::get_audio_speaker_mode() const {
	return speaker_mode;
}

void MovieWriterFFmpeg::get_supported_extensions(List<String> *r_extensions) const {
	if (find_ffmpeg().is_empty()) {
		return;
	}
	r_extensions->push_back("mp4");
	r_extensions->push_back("mkv");
	r_extensions->push_back("webm");
	r_extensions->push_back("mov");
}

bool MovieWriterFFmpeg::handles_file(const String &p_path) const {
	const String ext = p_path.get_extension().to_lower();
	return (ext == "mp4" || ext == "mkv" || ext == "webm" || ext == "mov") && !find_ffmpeg().is_empty();
}

static int crf_for(float p_quality, int p_best, int p_worst) {
	return int(Math::round(Math::lerp(double(p_worst), double(p_best), double(CLAMP(p_quality, 0.0f, 1.0f)))));
}

// Picks the encoder for the codec among those the installed ffmpeg has. Returns false if none fits.
bool MovieWriterFFmpeg::build_video_args(List<String> &r_args) {
	const Vector<String> enc = available_encoders();
	auto has = [&](const char *p_name) { return enc.has(String(p_name)); };
	auto add = [&](const String &p_arg) { r_args.push_back(p_arg); };
	const String ext = extension;

	Codec c = codec;
	if (c == CODEC_AUTO) {
		c = ext == "webm" ? CODEC_VP9 : (ext == "mkv" ? CODEC_AV1 : CODEC_H264);
	}
	String pix = ten_bit ? "yuv420p10le" : "yuv420p";

	String chosen;
	if (c == CODEC_AV1) {
		if (has("libsvtav1")) {
			chosen = "libsvtav1";
			add("-c:v");
			add(chosen);
			add("-preset");
			add("6");
			add("-crf");
			add(itos(crf_for(quality, 14, 48)));
		} else if (has("libaom-av1")) {
			chosen = "libaom-av1";
			add("-c:v");
			add(chosen);
			add("-cpu-used");
			add("6");
			add("-row-mt");
			add("1");
			add("-crf");
			add(itos(crf_for(quality, 14, 48)));
			add("-b:v");
			add("0");
		} else if (has("librav1e")) {
			chosen = "librav1e";
			add("-c:v");
			add(chosen);
			add("-qp");
			add(itos(crf_for(quality, 40, 200)));
		} else if (has("av1_nvenc")) {
			chosen = "av1_nvenc";
			add("-c:v");
			add(chosen);
			add("-cq");
			add(itos(crf_for(quality, 14, 40)));
			add("-b:v");
			add("0");
		} else if (ext == "webm" || ext == "mkv") {
			c = CODEC_VP9; // Fall back to the other open codec.
		}
	}
	if (chosen.is_empty() && c == CODEC_VP9) {
		if (has("libvpx-vp9")) {
			chosen = "libvpx-vp9";
			add("-c:v");
			add(chosen);
			add("-crf");
			add(itos(crf_for(quality, 12, 48)));
			add("-b:v");
			add("0");
			add("-row-mt");
			add("1");
			add("-deadline");
			add("good");
			add("-cpu-used");
			add("2");
		} else if (ext == "mkv" || ext == "mp4" || ext == "mov") {
			c = CODEC_H264;
		}
	}
	if (chosen.is_empty() && (c == CODEC_H264 || c == CODEC_H265)) {
		const bool h264 = c == CODEC_H264;
		if (has(h264 ? "libx264" : "libx265")) {
			chosen = h264 ? "libx264" : "libx265";
			add("-c:v");
			add(chosen);
			add("-preset");
			add("medium");
			add("-crf");
			add(itos(crf_for(quality, 12, 40)));
			if (!h264) {
				add("-tag:v");
				add("hvc1");
			}
		} else if (has(h264 ? "h264_nvenc" : "hevc_nvenc")) {
			chosen = h264 ? "h264_nvenc" : "hevc_nvenc";
			add("-c:v");
			add(chosen);
			add("-preset");
			add("p5");
			add("-rc");
			add("vbr");
			add("-cq");
			add(itos(crf_for(quality, 14, 40)));
			add("-b:v");
			add("0");
		} else if (has(h264 ? "h264_amf" : "hevc_amf")) {
			chosen = h264 ? "h264_amf" : "hevc_amf";
			add("-c:v");
			add(chosen);
			add("-quality");
			add("quality");
			add("-rc");
			add("cqp");
			add("-qp_i");
			add(itos(crf_for(quality, 14, 40)));
			add("-qp_p");
			add(itos(crf_for(quality, 14, 40)));
		} else if (has(h264 ? "h264_qsv" : "hevc_qsv")) {
			chosen = h264 ? "h264_qsv" : "hevc_qsv";
			add("-c:v");
			add(chosen);
			add("-global_quality");
			add(itos(crf_for(quality, 14, 40)));
		} else if (has(h264 ? "h264_videotoolbox" : "hevc_videotoolbox")) {
			chosen = h264 ? "h264_videotoolbox" : "hevc_videotoolbox";
			add("-c:v");
			add(chosen);
			add("-q:v");
			add(itos(crf_for(quality, 90, 40)));
		}
		if (!h264 && ten_bit && !chosen.is_empty()) {
			pix = "yuv420p10le";
		} else if (h264) {
			pix = "yuv420p"; // H.264 hardware encoders do not take 10 bit.
		}
	}
	if (chosen.is_empty() && c == CODEC_PRORES) {
		if (has("prores_ks")) {
			chosen = "prores_ks";
			add("-c:v");
			add(chosen);
			add("-profile:v");
			add("3");
			add("-vendor");
			add("apl0");
			pix = "yuv422p10le";
		}
	}
	if (chosen.is_empty()) {
		return false;
	}
	for (const String &a : extra_args) {
		add(a);
	}
	add("-pix_fmt");
	add(pix);
	add("-colorspace");
	add("bt709");
	add("-color_primaries");
	add("bt709");
	add("-color_trc");
	add("bt709");
	add("-color_range");
	add("tv");
	encoder_used = chosen;
	pix_used = pix;

	if (ext == "webm" || ext == "mkv") {
		audio_encoder = has("libopus") ? "libopus" : (has("libvorbis") ? "libvorbis" : "flac");
	} else {
		audio_encoder = "aac"; // The native encoder of ffmpeg.
	}
	return true;
}

Error MovieWriterFFmpeg::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	ffmpeg = find_ffmpeg();
	ERR_FAIL_COND_V_MSG(ffmpeg.is_empty(), ERR_UNAVAILABLE, "ffmpeg was not found. Install ffmpeg (https://ffmpeg.org/download.html) or set the project setting editor/movie_writer/ffmpeg/path.");

	extension = p_base_path.get_extension().to_lower();
	String base = p_base_path.get_basename();
	if (base.is_relative_path()) {
		base = "res://" + base;
	}
	base = ProjectSettings::get_singleton()->globalize_path(base);
	final_path = base + "." + extension;
	video_path = with_audio ? base + ".video-tmp." + extension : final_path;
	wav_path = base + ".audio-tmp.wav";
	size = p_movie_size;
	fps = p_fps;

	List<String> codec_args;
	ERR_FAIL_COND_V_MSG(!build_video_args(codec_args), ERR_UNAVAILABLE, "The installed ffmpeg has no encoder for the chosen codec. Choose another codec in the project setting editor/movie_writer/ffmpeg/codec.");

	// Even sizes are required by 4:2:0 formats: crop at most one pixel.
	const String filter = vformat("crop=trunc(iw/2)*2:trunc(ih/2)*2,scale=out_range=tv:out_color_matrix=bt709,format=%s", pix_used);
	List<String> args;
	for (const String &a : { String("-y"), String("-hide_banner"), String("-loglevel"), String("error"), String("-nostats"), String("-f"), String("rawvideo"), String("-pix_fmt"), String("rgb24"), String("-s"), vformat("%dx%d", size.width, size.height), String("-framerate"), itos(fps), String("-i"), String("-"), String("-vf"), filter }) {
		args.push_back(a);
	}
	for (const String &a : codec_args) {
		args.push_back(a);
	}
	args.push_back("-an");
	args.push_back(video_path);

	// Open the temporary wav before ffmpeg starts, so a failure here cannot leave an ffmpeg process waiting on stdin.
	if (with_audio) {
		f_wav = FileAccess::open(wav_path, FileAccess::WRITE_READ);
		ERR_FAIL_COND_V(f_wav.is_null(), ERR_CANT_OPEN);
	}

	Dictionary d = OS::get_singleton()->execute_with_pipe(ffmpeg, args, false);
	if (d.is_empty()) {
		f_wav.unref();
		ERR_FAIL_V_MSG(ERR_CANT_FORK, "Could not start ffmpeg.");
	}
	stdin_pipe = d["stdio"];
	stderr_pipe = d["stderr"];
	pid = d["pid"];
	print_line(vformat("ffmpeg (%s) encodes with %s.", ffmpeg, encoder_used));

	if (with_audio) {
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
		const uint32_t blockalign = 4 * channels;
		audio_block_size = (mix_rate / fps) * blockalign;
		f_wav->store_buffer((const uint8_t *)"RIFF", 4);
		f_wav->store_32(4 + 8 + 16 + 8);
		f_wav->store_buffer((const uint8_t *)"WAVE", 4);
		f_wav->store_buffer((const uint8_t *)"fmt ", 4);
		f_wav->store_32(16);
		f_wav->store_16(1);
		f_wav->store_16(channels);
		f_wav->store_32(mix_rate);
		f_wav->store_32(mix_rate * blockalign);
		f_wav->store_16(blockalign);
		f_wav->store_16(32);
		f_wav->store_buffer((const uint8_t *)"data", 4);
		f_wav->store_32(0);
		wav_data_size_pos = f_wav->get_position();
	}
	return OK;
}

Error MovieWriterFFmpeg::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	ERR_FAIL_COND_V(stdin_pipe.is_null(), ERR_UNCONFIGURED);
	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGB8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGB8);
	}
	if (!stdin_pipe->store_buffer(img->ptr(), img->get_data().size())) {
		const String err = stderr_pipe.is_valid() ? stderr_pipe->get_as_text() : String();
		ERR_FAIL_V_MSG(ERR_FILE_CANT_WRITE, vformat("ffmpeg stopped accepting frames. %s", err));
	}
	if (f_wav.is_valid()) {
		f_wav->store_buffer((const uint8_t *)p_audio_data, audio_block_size);
	}
	return OK;
}

void MovieWriterFFmpeg::finish_process() {
	// Closing the pipe tells ffmpeg that the video is complete.
	stdin_pipe.unref();
	if (pid == 0) {
		return;
	}
	const int64_t process = pid;
	// ffmpeg may still be encoding the last frames.
	for (int i = 0; i < 20 * 60 * 10 && OS::get_singleton()->is_process_running(process); i++) {
		OS::get_singleton()->delay_usec(100 * 1000);
	}
	if (OS::get_singleton()->is_process_running(process)) {
		WARN_PRINT("ffmpeg did not finish in time and is stopped.");
		OS::get_singleton()->kill(process);
	}
	if (stderr_pipe.is_valid()) {
		const String err = stderr_pipe->get_as_text().strip_edges();
		if (!err.is_empty()) {
			ERR_PRINT(vformat("ffmpeg: %s", err));
		}
		stderr_pipe.unref();
	}
	pid = 0;
}

void MovieWriterFFmpeg::write_end() {
	finish_process();
	if (f_wav.is_valid()) {
		const uint32_t datasize = f_wav->get_position() - wav_data_size_pos;
		f_wav->seek(4);
		f_wav->store_32(4 + 8 + 16 + 8 + datasize);
		f_wav->seek(0x28);
		f_wav->store_32(datasize);
		f_wav.unref();

		List<String> args;
		for (const String &a : { String("-y"), String("-hide_banner"), String("-loglevel"), String("error"), String("-i"), video_path, String("-i"), wav_path, String("-map"), String("0:v"), String("-map"), String("1:a"), String("-c:v"), String("copy"), String("-c:a"), audio_encoder, String("-b:a"), String("192k"), final_path }) {
			args.push_back(a);
		}
		String output;
		int code = 0;
		const Error err = OS::get_singleton()->execute(ffmpeg, args, &output, &code, true);
		if (err != OK || code != 0) {
			ERR_PRINT(vformat("ffmpeg could not add the audio (exit code %d): %s. The video without audio is kept at %s and the sound at %s.", code, output.strip_edges(), video_path, wav_path));
			return;
		}
		Ref<DirAccess> d = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
		d->remove(video_path);
		d->remove(wav_path);
	}
}

MovieWriterFFmpeg::MovieWriterFFmpeg() {
	mix_rate = GLOBAL_GET("editor/movie_writer/mix_rate");
	speaker_mode = AuSE::SpeakerMode(int(GLOBAL_GET("editor/movie_writer/speaker_mode")));
	quality = CLAMP(float(GLOBAL_GET("editor/movie_writer/video_quality")), 0.0f, 1.0f);
	codec = Codec(int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/ffmpeg/codec", PROPERTY_HINT_ENUM, "Auto,AV1,VP9,H.264 (your ffmpeg),H.265 (your ffmpeg),ProRes (your ffmpeg)"), 0)));
	with_audio = GLOBAL_DEF("editor/movie_writer/ffmpeg/audio", true);
	ten_bit = GLOBAL_DEF("editor/movie_writer/ffmpeg/ten_bit", false);
	extra_args = GLOBAL_DEF(PropertyInfo(Variant::PACKED_STRING_ARRAY, "editor/movie_writer/ffmpeg/extra_arguments"), PackedStringArray());
}
