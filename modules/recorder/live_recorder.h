/**************************************************************************/
/*  live_recorder.h                                                       */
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

#include "core/object/ref_counted.h"
#include "core/os/mutex.h"
#include "core/os/semaphore.h"
#include "core/os/thread.h"
#include "core/templates/local_vector.h"
#include "core/templates/rid.h"
#include "core/variant/dictionary.h"

class AudioEffectCapture;
class Image;
class MovieWriter;

// Records while the game or the editor runs normally (real time, real audio). The picture of a viewport is taken after every
// drawn frame that the movie needs and handed to a thread that encodes it, so the cost on the main thread is the read-back of
// the picture. The movie has a constant frame rate: when the game is slower, the last picture is repeated, when the encoder
// is slower, pictures are skipped (see get_stats()). Uses the same writers as the Movie Maker, chosen by the file extension.
class LiveRecorder : public RefCounted {
	GDCLASS(LiveRecorder, RefCounted);

	struct QueuedFrame {
		Ref<Image> image;
		LocalVector<int32_t> audio;
	};

	MovieWriter *writer = nullptr;
	String path;
	RID source;
	Size2i output_size;
	Size2i movie_size;
	uint32_t fps = 30;
	bool with_audio = true;
	int max_queue = 8;

	bool recording = false;
	bool begun = false;
	uint64_t start_usec = 0;
	uint64_t emitted = 0;
	uint64_t skip_counted_to = 0; // Timeline slots already counted as skipped.
	Ref<Image> last_image;

	// Audio: the Master bus is tapped, resampled to the rate of the writer and cut into one block per movie frame.
	Ref<AudioEffectCapture> capture;
	int bus_effect_index = -1;
	uint32_t writer_rate = 48000;
	uint32_t channels = 2;
	uint32_t block_frames = 0;
	double resample_pos = 0.0;
	float prev_l = 0.0f, prev_r = 0.0f;
	LocalVector<int32_t> fifo; // Interleaved at the rate of the writer.
	uint64_t fifo_read = 0;

	Thread thread;
	Mutex mutex;
	Semaphore semaphore;
	LocalVector<QueuedFrame> queue;
	bool worker_exit = false;
	bool worker_failed = false;
	uint64_t frames_captured = 0;
	uint64_t frames_written = 0;
	uint64_t frames_skipped = 0;
	uint64_t frames_repeated = 0;
	uint64_t audio_underruns = 0;

	static void _thread_func(void *p_self);
	void _worker();
	void _on_frame_post_draw();
	void _pull_audio();
	void _release_audio();

protected:
	static void _bind_methods();

public:
	// Options: size (Vector2i, default: size of the source), fps (int, default 30), source (RID, default: main window),
	// audio (bool, default true), max_queue (int, default 8 frames waiting for the encoder).
	Error start(const String &p_path, const Dictionary &p_options = Dictionary());
	void stop();
	bool is_recording() const { return recording; }
	Dictionary get_stats() const;

	LiveRecorder();
	~LiveRecorder();
};
