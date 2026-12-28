/**************************************************************************/
/*  movie_writer.h                                                        */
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

#include "core/io/image.h"
#include "core/templates/local_vector.h"
#include "core/templates/rid.h"
#include "servers/audio/audio_server.h" // IWYU pragma: keep. Bind GDVIRTUAL0RC_REQUIRED.
#include "servers/audio/audio_server_enums.h"

class MovieWriter : public Object {
	GDCLASS(MovieWriter, Object);
	friend class LiveRecorder; // Drives a writer from its own thread (live recording).

	uint64_t fps = 0;
	uint64_t mix_rate = 0;
	uint32_t audio_channels = 0;

	// The output resolution, which can differ from the window size.
	// Used as a base for resizing all subsequent frames if their resolution differs.
	Vector2i movie_size;

	float cpu_time = 0.0f;
	float gpu_time = 0.0f;
	uint64_t encoding_time_usec = 0;

	String project_name;

	LocalVector<int32_t> audio_mix_buffer;

	// Recorder control (Godot-Noa). Movie Maker records every frame by default; scripts can narrow that down.
	String base_path;
	bool begun = false; // `write_begin()` has been called (it happens with the first captured frame).
	bool failed = false;
	bool finished = false;
	bool capturing = true; // Frames are written while this is true.
	RID source_viewport; // Invalid RID means the main window.
	Size2i output_size; // (0, 0) means the size of the source.
	Size2i default_size; // Size used for the main window when no output size is set.
	int samples_per_frame = 1;
	float shutter = 1.0f;
	int settle_frames = 0;
	int64_t min_free_space = 512 * 1024 * 1024;

	// Frame state machine.
	bool frame_in_progress = false;
	int sample_index = 0; // Sub-iteration inside the current output frame.
	int settle_tick = 0; // 0 is the iteration that advances time, 1..settle_frames are frozen.
	bool time_frozen = false;
	double saved_time_scale = 1.0;
	uint64_t frames_written = 0;
	uint64_t frames_dropped_disk = 0;
	LocalVector<uint32_t> accum;
	int accum_samples = 0;
	Size2i accum_size;

	static MovieWriter *active_writer;

	Ref<Image> _capture_source_image();
	void _accumulate(const Ref<Image> &p_image, bool p_weighted);
	Ref<Image> _resolve_accumulated();
	void _mix_audio_part(int p_sample, bool p_keep);
	void _freeze_time(bool p_freeze);
	bool _check_disk();
	void _write_captured(const Ref<Image> &p_image);

	enum {
		MAX_WRITERS = 16
	};
	static MovieWriter *writers[];
	static uint32_t writer_count;

protected:
	virtual uint32_t get_audio_mix_rate() const;
	virtual AuSE::SpeakerMode get_audio_speaker_mode() const;

	virtual Error write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path);
	virtual Error write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data);
	virtual void write_end();

	GDVIRTUAL0RC_REQUIRED(uint32_t, _get_audio_mix_rate)
	GDVIRTUAL0RC_REQUIRED(AuSE::SpeakerMode, _get_audio_speaker_mode)

	GDVIRTUAL1RC_REQUIRED(bool, _handles_file, const String &)
	GDVIRTUAL0RC_REQUIRED(Vector<String>, _get_supported_extensions)

	GDVIRTUAL3R_REQUIRED(Error, _write_begin, const Size2i &, uint32_t, const String &)
	GDVIRTUAL2R_REQUIRED(Error, _write_frame, const Ref<Image> &, GDExtensionPtr<const int32_t>)
	GDVIRTUAL0_REQUIRED(_write_end)

	static void _bind_methods();

public:
	virtual bool handles_file(const String &p_path) const;
	virtual void get_supported_extensions(List<String> *r_extensions) const;

	static void add_writer(MovieWriter *p_writer);
	static MovieWriter *find_writer_for_file(const String &p_file);

	void begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path);
	void add_frame();

	static void set_extensions_hint();

	// Reads the picture of a viewport (the main window if the RID is invalid), cropped and resized to `p_target_size` when it differs
	// (0, 0 keeps the size), HDR viewports converted to 8 bit sRGB.
	static Ref<Image> grab_viewport(RID p_viewport, const Size2i &p_target_size);

	// Recorder control (used by the MovieCapture singleton of the recorder module).
	static MovieWriter *get_active() { return active_writer; }
	bool is_capturing() const { return capturing; }
	void set_capturing(bool p_capturing) { capturing = p_capturing; }
	bool is_frame_in_progress() const { return frame_in_progress; }
	void set_source_viewport(RID p_viewport) { source_viewport = p_viewport; }
	RID get_source_viewport() const { return source_viewport; }
	void set_output_size(const Size2i &p_size) { output_size = p_size; }
	Size2i get_output_size() const { return output_size; }
	void set_samples_per_frame(int p_samples) { samples_per_frame = CLAMP(p_samples, 1, 256); }
	int get_samples_per_frame() const { return samples_per_frame; }
	void set_shutter(float p_shutter) { shutter = CLAMP(p_shutter, 0.01f, 1.0f); }
	float get_shutter() const { return shutter; }
	void set_settle_frames(int p_frames) { settle_frames = CLAMP(p_frames, 0, 4096); }
	int get_settle_frames() const { return settle_frames; }
	void set_min_free_space(int64_t p_bytes) { min_free_space = MAX(int64_t(0), p_bytes); }
	int64_t get_min_free_space() const { return min_free_space; }
	uint64_t get_frames_written() const { return frames_written; }
	uint64_t get_fps() const { return fps; }
	bool has_begun() const { return begun; }
	bool has_failed() const { return failed; }
	bool is_finished() const { return finished; }
	Size2i get_movie_size() const { return movie_size; }
	// How many main loop iterations make one output frame while the movie is written (motion blur and antialiasing samples).
	int get_iteration_multiplier() const { return samples_per_frame; }
	// Stops writing and closes the file now. A later call to `end()` only prints the report.
	void finish();

	void end();
};
