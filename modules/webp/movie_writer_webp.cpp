/**************************************************************************/
/*  movie_writer_webp.cpp                                                 */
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

#include "movie_writer_webp.h"

#include "core/config/project_settings.h"

#include <webp/encode.h>
#include <webp/mux.h>

void MovieWriterWebP::get_supported_extensions(List<String> *r_extensions) const {
	r_extensions->push_back("webp");
}

bool MovieWriterWebP::handles_file(const String &p_path) const {
	return p_path.has_extension("webp");
}

void MovieWriterWebP::release() {
	if (encoder) {
		WebPAnimEncoderDelete(static_cast<WebPAnimEncoder *>(encoder));
		encoder = nullptr;
	}
}

Error MovieWriterWebP::write_begin(const Size2i &p_movie_size, uint32_t p_fps, const String &p_base_path) {
	path = p_base_path.get_basename() + ".webp";
	if (path.is_relative_path()) {
		path = "res://" + path;
	}
	ERR_FAIL_COND_V_MSG(p_movie_size.width > 16383 || p_movie_size.height > 16383, ERR_INVALID_PARAMETER, "WebP images can be 16383 pixels wide and high at most.");
	size = p_movie_size;
	fps = p_fps;
	frame_count = 0;

	WebPAnimEncoderOptions options;
	ERR_FAIL_COND_V(!WebPAnimEncoderOptionsInit(&options), ERR_CANT_CREATE);
	options.anim_params.loop_count = loops;
	options.anim_params.bgcolor = 0x00000000;
	options.allow_mixed = 0;
	options.minimize_size = 0;
	encoder = WebPAnimEncoderNew(size.width, size.height, &options);
	ERR_FAIL_NULL_V_MSG(encoder, ERR_CANT_CREATE, "Could not create the WebP animation encoder.");
	return OK;
}

Error MovieWriterWebP::write_frame(const Ref<Image> &p_image, const int32_t *p_audio_data) {
	ERR_FAIL_NULL_V(encoder, ERR_UNCONFIGURED);

	Ref<Image> img = p_image;
	if (img->get_format() != Image::FORMAT_RGBA8) {
		img = img->duplicate();
		img->convert(Image::FORMAT_RGBA8);
	}

	WebPConfig config;
	ERR_FAIL_COND_V(!WebPConfigInit(&config), ERR_CANT_CREATE);
	config.lossless = lossless ? 1 : 0;
	config.quality = lossless ? 70.0f : quality * 100.0f; // For lossless this is the effort of the compression.
	config.method = method;
	config.thread_level = 1;
	ERR_FAIL_COND_V(!WebPValidateConfig(&config), ERR_INVALID_PARAMETER);

	WebPPicture pic;
	ERR_FAIL_COND_V(!WebPPictureInit(&pic), ERR_CANT_CREATE);
	pic.width = size.width;
	pic.height = size.height;
	pic.use_argb = lossless ? 1 : 0;
	if (!WebPPictureImportRGBA(&pic, img->ptr(), size.width * 4)) {
		WebPPictureFree(&pic);
		ERR_FAIL_V_MSG(ERR_CANT_CREATE, "Could not import the frame for WebP.");
	}
	const int timestamp = int((uint64_t(frame_count) * 1000 + fps / 2) / fps);
	const int ok = WebPAnimEncoderAdd(static_cast<WebPAnimEncoder *>(encoder), &pic, timestamp, &config);
	WebPPictureFree(&pic);
	ERR_FAIL_COND_V_MSG(!ok, ERR_CANT_CREATE, "Could not encode the WebP frame.");
	frame_count++;
	return OK;
}

void MovieWriterWebP::write_end() {
	if (!encoder) {
		return;
	}
	WebPAnimEncoder *enc = static_cast<WebPAnimEncoder *>(encoder);
	// A NULL frame sets the end time of the last frame.
	const int end_time = int((uint64_t(frame_count) * 1000 + fps / 2) / fps);
	WebPAnimEncoderAdd(enc, nullptr, end_time, nullptr);
	WebPData data;
	WebPDataInit(&data);
	if (WebPAnimEncoderAssemble(enc, &data)) {
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_buffer(data.bytes, data.size);
		} else {
			ERR_PRINT(vformat("Can't write %s.", path));
		}
	} else {
		ERR_PRINT("Could not assemble the animated WebP.");
	}
	WebPDataClear(&data);
	release();
}

MovieWriterWebP::MovieWriterWebP() {
	lossless = GLOBAL_DEF("editor/movie_writer/webp/lossless", false);
	quality = CLAMP(float(GLOBAL_GET("editor/movie_writer/video_quality")), 0.0f, 1.0f);
	method = CLAMP(int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/webp/effort", PROPERTY_HINT_RANGE, "0,6,1"), 4)), 0, 6);
	loops = MAX(0, int(GLOBAL_DEF(PropertyInfo(Variant::INT, "editor/movie_writer/animation_loops", PROPERTY_HINT_RANGE, "0,65535,1"), 0)));
}

MovieWriterWebP::~MovieWriterWebP() {
	release();
}
