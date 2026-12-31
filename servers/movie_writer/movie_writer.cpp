/**************************************************************************/
/*  movie_writer.cpp                                                      */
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

#include "movie_writer.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/object/class_db.h"
#include "core/os/time.h"
#include "core/templates/rb_set.h"
#include "scene/main/window.h"
#include "servers/audio/audio_driver_dummy.h"
#include "servers/display/display_server_enums.h"
#include "servers/rendering/rendering_server.h"

MovieWriter *MovieWriter::writers[MovieWriter::MAX_WRITERS];
MovieWriter *MovieWriter::active_writer = nullptr;
uint32_t MovieWriter::writer_count = 0;

void MovieWriter::add_writer(MovieWriter *p_writer) {
	ERR_FAIL_COND(writer_count == MAX_WRITERS);
	writers[writer_count++] = p_writer;
}

MovieWriter *MovieWriter::find_writer_for_file(const String &p_file) {
	for (int32_t i = writer_count - 1; i >= 0; i--) { // More recent last, to have override ability.
		if (writers[i]->handles_file(p_file)) {
			return writers[i];
		}
	}
	return nullptr;
}

uint32_t MovieWriter::get_audio_mix_rate() const {
	uint32_t ret = 48000;
	GDVIRTUAL_CALL(_get_audio_mix_rate, ret);
	return ret;
}

AuSE::SpeakerMode MovieWriter::get_audio_speaker_mode() const {
	AuSE::SpeakerMode ret = AuSE::SPEAKER_MODE_STEREO;
	GDVIRTUAL_CALL(_get_audio_speaker_mode, ret);
	return ret;
}

Error MovieWriter::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	Error ret = ERR_UNCONFIGURED;
	GDVIRTUAL_CALL(_write_begin, p_movie_size, p_fps, p_base_path, ret);
	return ret;
}

Error MovieWriter::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	Error ret = ERR_UNCONFIGURED;
	GDVIRTUAL_CALL(_write_frame, p_image, p_audio_data, ret);
	return ret;
}

void MovieWriter::write_end() {
	GDVIRTUAL_CALL(_write_end);
}

bool MovieWriter::handles_file(const String &p_path) const {
	bool ret = false;
	GDVIRTUAL_CALL(_handles_file, p_path, ret);
	return ret;
}

void MovieWriter::get_supported_extensions(List<String> *r_extensions) const {
	Vector<String> exts;
	GDVIRTUAL_CALL(_get_supported_extensions, exts);
	for (int i = 0; i < exts.size(); i++) {
		r_extensions->push_back(exts[i]);
	}
}

void MovieWriter::begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	project_name = GLOBAL_GET("application/config/name");
	movie_size = p_movie_size;
	default_size = p_movie_size;
	base_path = p_base_path;
	active_writer = this;

	capturing = !bool(GLOBAL_GET("editor/movie_writer/start_paused"));
	samples_per_frame = CLAMP(int(GLOBAL_GET("editor/movie_writer/samples_per_frame")), 1, 256);
	shutter = CLAMP(float(GLOBAL_GET("editor/movie_writer/shutter")), 0.01f, 1.0f);
	settle_frames = CLAMP(int(GLOBAL_GET("editor/movie_writer/settle_frames")), 0, 4096);
	min_free_space = int64_t(GLOBAL_GET("editor/movie_writer/min_free_space_mb")) * 1024 * 1024;
	output_size = Size2i(GLOBAL_GET("editor/movie_writer/output_width"), GLOBAL_GET("editor/movie_writer/output_height"));

	print_line(vformat(U"Movie Maker mode enabled, recording movie in %s×%s @ %d FPS...", movie_size.width, movie_size.height, p_fps));

	// Check for available disk space and warn the user if needed.
	String path = p_base_path.get_base_dir();
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	Ref<DirAccess> dir = DirAccess::open(path);
	if (dir.is_valid() && dir->get_space_left() < 10 * Math::pow(1024.0, 3.0)) {
		// Less than 10 GiB available.
		WARN_PRINT(vformat("Current available space on disk is low (%s). MovieWriter will fail during movie recording if the disk runs out of available space.", String::humanize_size(dir->get_space_left())));
	}

	cpu_time = 0.0f;
	gpu_time = 0.0f;
	encoding_time_usec = 0;

	mix_rate = get_audio_mix_rate();
	AudioDriverDummy::get_dummy_singleton()->set_mix_rate(mix_rate);
	AudioDriverDummy::get_dummy_singleton()->set_speaker_mode(AudioDriver::SpeakerMode(get_audio_speaker_mode()));
	fps = p_fps;
	if ((mix_rate % fps) != 0) {
		WARN_PRINT("MovieWriter's audio mix rate (" + itos(mix_rate) + ") can not be divided by the recording FPS (" + itos(fps) + "). Audio may go out of sync over time.");
	}

	audio_channels = AudioDriverDummy::get_dummy_singleton()->get_channels();
	audio_mix_buffer.resize(mix_rate * audio_channels / fps);

	// `write_begin()` is called with the first captured frame, because its size is not known earlier.
}

void MovieWriter::_bind_methods() {
	ClassDB::bind_static_method("MovieWriter", D_METHOD("add_writer", "writer"), &MovieWriter::add_writer);

	GDVIRTUAL_BIND(_get_audio_mix_rate)
	GDVIRTUAL_BIND(_get_audio_speaker_mode)

	GDVIRTUAL_BIND(_handles_file, "path")
	GDVIRTUAL_BIND(_get_supported_extensions)

	GDVIRTUAL_BIND(_write_begin, "movie_size", "fps", "base_path")
	GDVIRTUAL_BIND(_write_frame, "frame_image", "audio_frame_block")
	GDVIRTUAL_BIND(_write_end)

	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/mix_rate", PROPERTY_HINT_RANGE, "8000,192000,1,suffix:Hz"), 48000);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/speaker_mode", PROPERTY_HINT_ENUM, "Stereo,3.1,5.1,7.1"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "editor/movie_writer/video_quality", PROPERTY_HINT_RANGE, "0.0,1.0,0.01"), 0.75);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/audio_bit_depth", PROPERTY_HINT_ENUM, "16:16,32:32"), 16);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "editor/movie_writer/ogv/audio_quality", PROPERTY_HINT_RANGE, "-0.1,1.0,0.01"), 0.5);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/ogv/encoding_speed", PROPERTY_HINT_ENUM, "Fastest (Lowest Efficiency):4,Fast (Low Efficiency):3,Slow (High Efficiency):2,Slowest (Highest Efficiency):1"), 4);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/ogv/keyframe_interval", PROPERTY_HINT_RANGE, "1,1024,1"), 64);

	// Used by the editor.
	// Recorder control (Godot-Noa).
	GLOBAL_DEF(PropertyInfo(Variant::BOOL, "editor/movie_writer/start_paused"), false);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/output_width", PROPERTY_HINT_RANGE, "0,16384,1,suffix:px"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/output_height", PROPERTY_HINT_RANGE, "0,16384,1,suffix:px"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/samples_per_frame", PROPERTY_HINT_RANGE, "1,256,1"), 1);
	GLOBAL_DEF(PropertyInfo(Variant::FLOAT, "editor/movie_writer/shutter", PROPERTY_HINT_RANGE, "0.01,1.0,0.01"), 1.0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/settle_frames", PROPERTY_HINT_RANGE, "0,4096,1"), 0);
	GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/min_free_space_mb", PROPERTY_HINT_RANGE, "0,1048576,1,suffix:MB"), 512);

	GLOBAL_DEF_BASIC("editor/movie_writer/movie_file", "");
	GLOBAL_DEF_BASIC("editor/movie_writer/disable_vsync", false);
	GLOBAL_DEF_BASIC(PropertyInfo(Variant::INT, "editor/movie_writer/fps", PROPERTY_HINT_RANGE, "1,300,1,suffix:FPS"), 60);
}

void MovieWriter::set_extensions_hint() {
	RBSet<String> found;
	for (uint32_t i = 0; i < writer_count; i++) {
		List<String> extensions;
		writers[i]->get_supported_extensions(&extensions);
		for (const String &ext : extensions) {
			found.insert(ext);
		}
	}

	String ext_hint;

	for (const String &S : found) {
		if (ext_hint != "") {
			ext_hint += ",";
		}
		ext_hint += "*." + S;
	}
	ProjectSettings::get_singleton()->set_custom_property_info(PropertyInfo(Variant::STRING, "editor/movie_writer/movie_file", PROPERTY_HINT_GLOBAL_SAVE_FILE, ext_hint));
}

static String _format_movie_time(uint64_t p_frames, uint64_t p_fps) {
	const uint64_t seconds = p_frames / p_fps;
	const uint64_t remainder = p_frames % p_fps;
	return vformat("%s:%s:%s:%s",
			String::num_int64(seconds / 3600).pad_zeros(2),
			String::num_int64((seconds % 3600) / 60).pad_zeros(2),
			String::num_int64(seconds % 60).pad_zeros(2),
			String::num_int64(remainder).pad_zeros(2));
}

Ref<Image> MovieWriter::grab_viewport(RID p_viewport, const Size2i &p_target_size) {
	RenderingServer *rs = RenderingServer::get_singleton();
	RID vp_rid = p_viewport;
	if (!vp_rid.is_valid()) {
		vp_rid = rs->viewport_find_from_screen_attachment(DisplayServerEnums::MAIN_WINDOW_ID);
	}
	RID vp_texture = rs->viewport_get_texture(vp_rid);
	Ref<Image> vp_tex = rs->texture_2d_get(vp_texture);
	if (vp_tex.is_null() || vp_tex->is_empty()) {
		return Ref<Image>();
	}

	const Size2i target_size = (p_target_size.x > 0 && p_target_size.y > 0) ? p_target_size : vp_tex->get_size();
	if (vp_tex->get_size() != target_size) {
		// Resize the texture to the output resolution if it differs from the current viewport size.
		// This ensures all frames have the same resolution, as not all video formats and players
		// support resolution changes during playback.
		const float src_aspect = vp_tex->get_size().aspect();
		const float dst_aspect = target_size.aspect();

		int crop_width = vp_tex->get_size().width;
		int crop_height = vp_tex->get_size().height;
		int crop_x = 0;
		int crop_y = 0;

		// If the aspect ratio differs, crop the image to cover the base resolution's aspect ratio
		// in a way similar to `TextureRect.STRETCH_KEEP_ASPECT_COVERED`.
		if (src_aspect > dst_aspect + 0.0001f) {
			// Source is wider, crop horizontally.
			crop_width = int(vp_tex->get_size().height * dst_aspect);
			crop_x = (vp_tex->get_size().width - crop_width) / 2;
			vp_tex->crop_from_point(crop_x, crop_y, crop_width, crop_height);
		} else if (src_aspect < dst_aspect - 0.0001f) {
			// Source is taller, crop vertically.
			crop_height = int(vp_tex->get_size().width / dst_aspect);
			crop_y = (vp_tex->get_size().height - crop_height) / 2;
			vp_tex->crop_from_point(crop_x, crop_y, crop_width, crop_height);
		}

		vp_tex->resize(target_size.width, target_size.height, Image::INTERPOLATE_BILINEAR);
	}

	if (rs->viewport_is_using_hdr_2d(vp_rid)) {
		if (rs->get_current_rendering_method() != "gl_compatibility") {
			vp_tex->linear_to_srgb();
		}
		vp_tex->convert(Image::FORMAT_RGBA8);
	}
	return vp_tex;
}

Ref<Image> MovieWriter::_capture_source_image() {
	RenderingServer *rs = RenderingServer::get_singleton();
	RID vp_rid = source_viewport;
	const bool is_main = !vp_rid.is_valid();
	if (is_main) {
		vp_rid = rs->viewport_find_from_screen_attachment(DisplayServerEnums::MAIN_WINDOW_ID);
	}
	// The first captured frame decides the size of the movie.
	Size2i target_size = movie_size;
	if (!begun) {
		target_size = (output_size.x > 0 && output_size.y > 0) ? output_size : (is_main ? default_size : Size2i());
	}
	Ref<Image> vp_tex = grab_viewport(vp_rid, target_size);
	if (vp_tex.is_null()) {
		return vp_tex;
	}

	rs->viewport_set_measure_render_time(vp_rid, true);
	cpu_time += rs->viewport_get_measured_render_time_cpu(vp_rid);
	cpu_time += rs->get_frame_setup_time_cpu();
	gpu_time += rs->viewport_get_measured_render_time_gpu(vp_rid);
	return vp_tex;
}

void MovieWriter::_accumulate(const Ref<Image> &p_image, bool p_weighted) {
	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGBA8);
	}
	const int64_t pixels = int64_t(img->get_width()) * img->get_height();
	if (accum_samples == 0) {
		accum.resize(pixels * 4);
		for (uint32_t &v : accum) {
			v = 0;
		}
		accum_size = img->get_size();
	}
	if (!p_weighted || img->get_size() != accum_size) {
		return;
	}
	const uint8_t *src = img->ptr();
	uint32_t *dst = accum.ptr();
	// Colors are weighted with alpha, so transparent backgrounds do not darken the edges.
	for (int64_t i = 0; i < pixels; i++) {
		const uint32_t a = src[i * 4 + 3];
		dst[i * 4 + 0] += uint32_t(src[i * 4 + 0]) * a;
		dst[i * 4 + 1] += uint32_t(src[i * 4 + 1]) * a;
		dst[i * 4 + 2] += uint32_t(src[i * 4 + 2]) * a;
		dst[i * 4 + 3] += a;
	}
	accum_samples++;
}

Ref<Image> MovieWriter::_resolve_accumulated() {
	const int64_t pixels = int64_t(accum_size.x) * accum_size.y;
	Vector<uint8_t> data;
	data.resize(pixels * 4);
	uint8_t *dst = data.ptrw();
	const uint32_t *src = accum.ptr();
	const uint32_t n = MAX(1, accum_samples);
	for (int64_t i = 0; i < pixels; i++) {
		const uint32_t a = src[i * 4 + 3];
		if (a == 0) {
			dst[i * 4 + 0] = dst[i * 4 + 1] = dst[i * 4 + 2] = dst[i * 4 + 3] = 0;
			continue;
		}
		dst[i * 4 + 0] = uint8_t((src[i * 4 + 0] + a / 2) / a);
		dst[i * 4 + 1] = uint8_t((src[i * 4 + 1] + a / 2) / a);
		dst[i * 4 + 2] = uint8_t((src[i * 4 + 2] + a / 2) / a);
		dst[i * 4 + 3] = uint8_t((a + n / 2) / n);
	}
	accum_samples = 0;
	return Image::create_from_data(accum_size.x, accum_size.y, false, Image::FORMAT_RGBA8, data);
}

void MovieWriter::_mix_audio_part(int p_sample, bool p_keep) {
	// One output frame holds `samples_per_frame` main loop iterations. Their audio parts add up to exactly one frame of audio.
	const int64_t per_frame = mix_rate / fps;
	const int64_t from = per_frame * p_sample / samples_per_frame;
	const int64_t to = per_frame * (p_sample + 1) / samples_per_frame;
	const int64_t count = to - from;
	if (count <= 0) {
		return;
	}
	if (p_keep) {
		AudioDriverDummy::get_dummy_singleton()->mix_audio(count, audio_mix_buffer.ptr() + from * audio_channels);
	} else {
		LocalVector<int32_t> discard;
		discard.resize(count * audio_channels);
		AudioDriverDummy::get_dummy_singleton()->mix_audio(count, discard.ptr());
	}
}

void MovieWriter::_freeze_time(bool p_freeze) {
	Engine *engine = Engine::get_singleton();
	if (p_freeze && !time_frozen) {
		saved_time_scale = engine->get_time_scale();
		engine->set_time_scale(0.0);
		time_frozen = true;
	} else if (!p_freeze && time_frozen) {
		engine->set_time_scale(saved_time_scale);
		time_frozen = false;
	}
}

bool MovieWriter::_check_disk() {
	if (min_free_space <= 0) {
		return true;
	}
	String path = base_path.get_base_dir();
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	Ref<DirAccess> dir = DirAccess::open(path);
	if (dir.is_null()) {
		return true;
	}
	if (int64_t(dir->get_space_left()) < min_free_space) {
		ERR_PRINT(vformat("Recording stopped: only %s of disk space are left (limit: %s, project setting editor/movie_writer/min_free_space_mb). The movie written so far is complete.", String::humanize_size(dir->get_space_left()), String::humanize_size(min_free_space)));
		return false;
	}
	return true;
}

void MovieWriter::_write_captured(const Ref<Image> &p_image) {
	if (!begun) {
		movie_size = p_image->get_size();
		Error err = write_begin(movie_size, fps, base_path);
		begun = true;
		if (err != OK) {
			ERR_PRINT(vformat("MovieWriter could not start (error %d). Recording is disabled.", int(err)));
			failed = true;
			return;
		}
		print_line(vformat(U"Recording started: %s×%s @ %d FPS, %d sample(s) per frame, %d settle frame(s).", movie_size.width, movie_size.height, fps, samples_per_frame, settle_frames));
	}
	const uint64_t encoding_start_usec = Time::get_singleton()->get_ticks_usec();
	const Error write_err = write_frame(p_image, audio_mix_buffer.ptr());
	encoding_time_usec += Time::get_singleton()->get_ticks_usec() - encoding_start_usec;
	if (write_err != OK) {
		ERR_PRINT(vformat("MovieWriter could not write frame %d (error %d). Recording is stopped.", frames_written, int(write_err)));
		capturing = false;
		finish();
		return;
	}
	frames_written++;
}

void MovieWriter::add_frame() {
	if (finished || failed) {
		// Keep the audio moving so that sounds started by the game do not pile up.
		_mix_audio_part(sample_index, false);
		sample_index = (sample_index + 1) % samples_per_frame;
		return;
	}

	Window *main_window = Window::get_from_id(DisplayServerEnums::MAIN_WINDOW_ID);
	if (main_window) {
		main_window->set_title(vformat("MovieWriter: Frame %d (time: %s) - %s%s", frames_written, _format_movie_time(frames_written, fps), project_name, capturing || frame_in_progress ? "" : " (paused)"));
	}

	if (!frame_in_progress) {
		if (capturing && sample_index == 0) {
			frame_in_progress = true;
			settle_tick = 0;
			accum_samples = 0;
		} else {
			// Not recording: the game keeps running, the audio is discarded.
			_mix_audio_part(sample_index, false);
			sample_index = (sample_index + 1) % samples_per_frame;
			return;
		}
	}

	// Iteration 0 of a sample advances the game by one step. The following settle iterations see a frozen game, so
	// that temporal effects (path tracing, TAA, SDFGI, screen space effects) converge on a still scene.
	if (settle_tick == 0) {
		_mix_audio_part(sample_index, true);
		if (settle_frames > 0) {
			_freeze_time(true);
		}
	}
	if (settle_tick < settle_frames) {
		settle_tick++;
		return;
	}

	// Last iteration of this sample: take the picture.
	_freeze_time(false);
	settle_tick = 0;

	Ref<Image> image = _capture_source_image();
	if (image.is_null()) {
		ERR_PRINT_ONCE("MovieWriter: the capture source has no image yet (is the viewport updating?).");
	}

	const int included = MAX(1, int(Math::round(shutter * samples_per_frame)));
	if (samples_per_frame == 1) {
		if (image.is_valid()) {
			if (image->get_format() != Image::FORMAT_RGBA8 && image->get_format() != Image::FORMAT_RGB8) {
				image->convert(Image::FORMAT_RGBA8);
			}
			_write_captured(image);
		}
		frame_in_progress = false;
	} else {
		if (image.is_valid()) {
			_accumulate(image, sample_index < included);
		}
		sample_index++;
		if (sample_index >= samples_per_frame) {
			sample_index = 0;
			if (accum_samples > 0) {
				_write_captured(_resolve_accumulated());
			}
			frame_in_progress = false;
		}
	}

	if (!frame_in_progress && !failed && frames_written > 0 && (frames_written % 30) == 0) {
		if (!_check_disk()) {
			capturing = false;
			finish();
		}
	}
}

void MovieWriter::finish() {
	if (finished) {
		return;
	}
	_freeze_time(false);
	finished = true;
	capturing = false;
	frame_in_progress = false;
	if (begun && !failed) {
		const uint64_t encoding_start_usec = Time::get_singleton()->get_ticks_usec();
		write_end();
		encoding_time_usec += Time::get_singleton()->get_ticks_usec() - encoding_start_usec;
	}
}

void MovieWriter::end() {
	finish();
	active_writer = nullptr;

	// Print a report with various statistics.
	print_line("--------------------------------------------------------------------------------");
	if (!begun) {
		print_line("No frames were recorded.");
		print_line("--------------------------------------------------------------------------------");
		return;
	}
	String movie_path = Engine::get_singleton()->get_write_movie_path();
	if (movie_path.is_relative_path()) {
		// Print absolute path to make finding the file easier,
		// and to make it clickable in terminal emulators that support this.
		movie_path = ProjectSettings::get_singleton()->globalize_path("res://").path_join(movie_path);
	}
	print_line(vformat("Done recording movie at path: %s", movie_path));

	const uint64_t frames = MAX(uint64_t(1), frames_written);
	const int real_time_seconds = Time::get_singleton()->get_ticks_msec() / 1000;
	const String real_time = vformat("%s:%s:%s",
			String::num(real_time_seconds / 3600, 0).pad_zeros(2),
			String::num((real_time_seconds % 3600) / 60, 0).pad_zeros(2),
			String::num(real_time_seconds % 60, 0).pad_zeros(2));
	const uint64_t movie_time_seconds = frames_written / fps;

	print_line(vformat("%d frames at %d FPS (movie length: %s), recorded in %s (%d%% of real-time speed).", frames_written, fps, _format_movie_time(frames_written, fps), real_time, (float(MAX(uint64_t(1), movie_time_seconds)) / MAX(1, real_time_seconds)) * 100));
	print_line(vformat("CPU render time: %.2f seconds (average: %.2f ms/frame)", cpu_time / 1000, cpu_time / frames));
	print_line(vformat("GPU render time: %.2f seconds (average: %.2f ms/frame)", gpu_time / 1000, gpu_time / frames));
	print_line(vformat("Encoding time: %.2f seconds (average: %.2f ms/frame)", encoding_time_usec / 1000000.f, encoding_time_usec / 1000.f / frames));
	print_line("--------------------------------------------------------------------------------");
}
