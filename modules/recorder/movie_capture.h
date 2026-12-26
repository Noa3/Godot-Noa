/**************************************************************************/
/*  movie_capture.h                                                       */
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

#include "core/object/object.h"
#include "core/templates/rid.h"
#include "core/variant/dictionary.h"
#include "core/variant/variant.h"

class MovieWriter;

// Script access to the Movie Maker (`--write-movie`): which viewport is recorded, at which size, when recording starts and stops,
// and how many samples and settle frames make one movie frame.
class MovieCapture : public Object {
	GDCLASS(MovieCapture, Object);

	static MovieCapture *singleton;

	MovieWriter *_writer(bool p_warn = true) const;

protected:
	static void _bind_methods();

public:
	static MovieCapture *get_singleton() { return singleton; }

	bool is_available() const;
	bool is_recording() const;
	void start();
	void stop();
	void finish();

	void set_source_viewport(RID p_viewport);
	RID get_source_viewport() const;
	void set_output_size(const Size2i &p_size);
	Size2i get_output_size() const;
	void set_samples_per_frame(int p_samples);
	int get_samples_per_frame() const;
	void set_shutter(float p_shutter);
	float get_shutter() const;
	void set_settle_frames(int p_frames);
	int get_settle_frames() const;
	void set_min_free_space_mb(int p_mb);
	int get_min_free_space_mb() const;

	// The ffmpeg the movie writers would use (project setting or PATH), and its encoder names. Empty if there is none.
	String find_ffmpeg() const;
	PackedStringArray get_ffmpeg_encoders() const;

	int get_fps() const;
	int64_t get_frames_written() const;
	double get_recorded_time() const;
	Dictionary get_info() const;

	MovieCapture();
	~MovieCapture();
};
