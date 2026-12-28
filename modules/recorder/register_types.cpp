/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "live_recorder.h"
#include "movie_capture.h"
#include "movie_writer_apng.h"
#include "movie_writer_ffmpeg.h"
#include "movie_writer_gif.h"
#include "movie_writer_jpg_sequence.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "servers/movie_writer/movie_writer.h"

static MovieCapture *movie_capture_singleton = nullptr;
static MovieWriterJPGSequence *writer_jpg = nullptr;
static MovieWriterAPNG *writer_apng = nullptr;
static MovieWriterGIF *writer_gif = nullptr;
static MovieWriterFFmpeg *writer_ffmpeg = nullptr;

void initialize_recorder_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		// The writers are chosen by the file extension of --write-movie. The last one added wins.
		writer_jpg = memnew(MovieWriterJPGSequence);
		MovieWriter::add_writer(writer_jpg);
		writer_apng = memnew(MovieWriterAPNG);
		MovieWriter::add_writer(writer_apng);
		writer_gif = memnew(MovieWriterGIF);
		MovieWriter::add_writer(writer_gif);
		writer_ffmpeg = memnew(MovieWriterFFmpeg);
		MovieWriter::add_writer(writer_ffmpeg);
		return;
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(MovieCapture);
	GDREGISTER_CLASS(LiveRecorder);
	movie_capture_singleton = memnew(MovieCapture);
	Engine::get_singleton()->add_singleton(Engine::Singleton("MovieCapture", MovieCapture::get_singleton()));
}

void uninitialize_recorder_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_SERVERS) {
		memdelete(writer_jpg);
		memdelete(writer_apng);
		memdelete(writer_gif);
		memdelete(writer_ffmpeg);
		writer_jpg = nullptr;
		writer_apng = nullptr;
		writer_gif = nullptr;
		writer_ffmpeg = nullptr;
		return;
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	Engine::get_singleton()->remove_singleton("MovieCapture");
	memdelete(movie_capture_singleton);
	movie_capture_singleton = nullptr;
}
