/**************************************************************************/
/*  texture_upscaler.cpp                                                  */
/**************************************************************************/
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

#include "texture_upscaler.h"

#include "texture_upscale_gpu.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image_loader.h"
#include "core/io/resource_loader.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "scene/resources/image_texture.h"
#include "servers/rendering/rendering_server.h"

// Bump this when the filter changes, so that old cache files are not used again.
static const int ALGORITHM_VERSION = 1;
static const int WRAP_PADDING = 8; // Pixels. Larger than the reach of the Lanczos kernel (3 pixels).
static const uint32_t CACHE_MAGIC = 0x31435554; // "TUC1".

// ---------------------------------------------------------------- Image helpers

// Number of byte components and whether the last one is alpha. Returns 0 for formats this class cannot filter.
static int _components(Image::Format p_format, bool &r_alpha) {
	r_alpha = false;
	switch (p_format) {
		case Image::FORMAT_L8:
		case Image::FORMAT_R8:
			return 1;
		case Image::FORMAT_LA8:
			r_alpha = true;
			return 2;
		case Image::FORMAT_RG8:
			return 2;
		case Image::FORMAT_RGB8:
			return 3;
		case Image::FORMAT_RGBA8:
			r_alpha = true;
			return 4;
		default:
			return 0;
	}
}

// Brings an image to an 8-bit format the filter understands. Returns an error text, or an empty string.
static String _make_8bit(Ref<Image> &r_image) {
	if (r_image->is_compressed()) {
		if (r_image->decompress() != OK) {
			return "The compressed texture could not be decompressed.";
		}
	}
	bool alpha = false;
	if (_components(r_image->get_format(), alpha) == 0) {
		switch (r_image->get_format()) {
			case Image::FORMAT_RF:
			case Image::FORMAT_RGF:
			case Image::FORMAT_RGBF:
			case Image::FORMAT_RGBAF:
			case Image::FORMAT_RH:
			case Image::FORMAT_RGH:
			case Image::FORMAT_RGBH:
			case Image::FORMAT_RGBAH:
			case Image::FORMAT_RGBE9995:
				return "HDR textures are not supported.";
			default:
				break;
		}
		r_image->convert(Image::FORMAT_RGBA8);
	}
	if (r_image->has_mipmaps()) {
		r_image->clear_mipmaps();
	}
	return String();
}

static Ref<Image> _copy_image(const Ref<Image> &p_image) {
	return Image::create_from_data(p_image->get_width(), p_image->get_height(), p_image->has_mipmaps(), p_image->get_format(), p_image->get_data());
}

// Blurs one plane with a Gaussian. With p_wrap the edges wrap around, so tiling textures stay seamless.
static void _gaussian_blur(const float *p_src, float *p_tmp, float *p_dst, int p_w, int p_h, float p_sigma, bool p_wrap) {
	const int radius = MAX(1, (int)Math::ceil(p_sigma * 3.0f));
	LocalVector<float> kernel;
	kernel.resize(radius * 2 + 1);
	float sum = 0;
	for (int i = -radius; i <= radius; i++) {
		float v = Math::exp(-(i * i) / (2.0f * p_sigma * p_sigma));
		kernel[i + radius] = v;
		sum += v;
	}
	for (uint32_t i = 0; i < kernel.size(); i++) {
		kernel[i] /= sum;
	}
	auto index = [&](int p_i, int p_n) -> int {
		if (p_wrap) {
			return Math::posmod(p_i, p_n);
		}
		return CLAMP(p_i, 0, p_n - 1);
	};
	for (int y = 0; y < p_h; y++) {
		for (int x = 0; x < p_w; x++) {
			float acc = 0;
			for (int k = -radius; k <= radius; k++) {
				acc += p_src[y * p_w + index(x + k, p_w)] * kernel[k + radius];
			}
			p_tmp[y * p_w + x] = acc;
		}
	}
	for (int y = 0; y < p_h; y++) {
		for (int x = 0; x < p_w; x++) {
			float acc = 0;
			for (int k = -radius; k <= radius; k++) {
				acc += p_tmp[index(y + k, p_h) * p_w + x] * kernel[k + radius];
			}
			p_dst[y * p_w + x] = acc;
		}
	}
}

static void _extract_plane(const uint8_t *p_data, int p_count, int p_components, int p_channel, float *r_plane) {
	for (int i = 0; i < p_count; i++) {
		r_plane[i] = p_data[i * p_components + p_channel];
	}
}

// Size of the finest detail (standard deviation of what a small blur removes) in the luminance of the image.
// It tells how much grain the texture can carry.
static float _fine_detail(const Ref<Image> &p_image, bool p_wrap) {
	bool alpha = false;
	const int nc = _components(p_image->get_format(), alpha);
	const int w = p_image->get_width();
	const int h = p_image->get_height();
	const int count = w * h;
	const int colour = alpha ? nc - 1 : nc;
	const uint8_t *data = p_image->get_data().ptr();
	LocalVector<float> luma, tmp, blurred;
	luma.resize(count);
	tmp.resize(count);
	blurred.resize(count);
	for (int i = 0; i < count; i++) {
		const uint8_t *p = data + i * nc;
		luma[i] = colour >= 3 ? 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2] : (float)p[0];
	}
	_gaussian_blur(luma.ptr(), tmp.ptr(), blurred.ptr(), w, h, 0.8f, p_wrap);
	double sum = 0, sum2 = 0;
	for (int i = 0; i < count; i++) {
		double d = luma[i] - blurred[i];
		sum += d;
		sum2 += d * d;
	}
	double mean = sum / count;
	return (float)Math::sqrt(MAX(sum2 / count - mean * mean, 0.0));
}

static uint32_t _hash_pixel(int p_x, int p_y) {
	uint32_t v = (uint32_t)p_x * 0x9E3779B1u ^ (uint32_t)p_y * 0x85EBCA77u ^ 0xC2B2AE3Du;
	v ^= v >> 15;
	v *= 0x2C1B3C6Du;
	v ^= v >> 12;
	v *= 0x297A2D39u;
	v ^= v >> 15;
	return v;
}

// Unsharp mask and fine grain on the colour channels of an 8-bit image, in place.
static void _sharpen_and_grain(Ref<Image> &r_image, int p_scale, bool p_wrap, float p_sharpen, float p_grain, float p_fine) {
	bool alpha = false;
	const int nc = _components(r_image->get_format(), alpha);
	const int colour = alpha ? nc - 1 : nc;
	const int w = r_image->get_width();
	const int h = r_image->get_height();
	const int count = w * h;
	LocalVector<float> plane, blurred, tmp, noise;
	plane.resize(count);
	blurred.resize(count);
	tmp.resize(count);

	float grain_amplitude = p_grain * CLAMP(p_fine, 0.0f, 12.0f);
	if (grain_amplitude > 0.0f) {
		// Grain: independent noise per pixel with the coarse part taken out, so it has the size of real surface grain.
		noise.resize(count);
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				uint32_t v = _hash_pixel(x, y);
				// Sum of four uniform numbers: close enough to a Gaussian.
				float n = ((v & 255) + ((v >> 8) & 255) + ((v >> 16) & 255) + ((v >> 24) & 255)) / 255.0f - 2.0f;
				noise[y * w + x] = n;
			}
		}
		_gaussian_blur(noise.ptr(), tmp.ptr(), blurred.ptr(), w, h, 1.0f, p_wrap);
		double sum2 = 0;
		for (int i = 0; i < count; i++) {
			noise[i] -= blurred[i];
			sum2 += (double)noise[i] * noise[i];
		}
		float inv = (float)(1.0 / Math::sqrt(MAX(sum2 / count, 1e-12)));
		for (int i = 0; i < count; i++) {
			noise[i] *= inv * grain_amplitude;
		}
	}

	uint8_t *data = r_image->ptrw();
	const float sigma = 0.75f * p_scale;
	for (int c = 0; c < colour; c++) {
		_extract_plane(data, count, nc, c, plane.ptr());
		if (p_sharpen > 0.0f) {
			_gaussian_blur(plane.ptr(), tmp.ptr(), blurred.ptr(), w, h, sigma, p_wrap);
		}
		for (int i = 0; i < count; i++) {
			float v = plane[i];
			if (p_sharpen > 0.0f) {
				v += p_sharpen * (v - blurred[i]);
			}
			if (grain_amplitude > 0.0f) {
				v += noise[i];
			}
			data[i * nc + c] = (uint8_t)CLAMP((int)Math::round(v), 0, 255);
		}
	}
}

static void _renormalize_normals(Ref<Image> &r_image) {
	bool alpha = false;
	const int nc = _components(r_image->get_format(), alpha);
	if (nc < 3) {
		return;
	}
	const int count = r_image->get_width() * r_image->get_height();
	uint8_t *data = r_image->ptrw();
	for (int i = 0; i < count; i++) {
		uint8_t *p = data + i * nc;
		float x = p[0] / 255.0f * 2.0f - 1.0f;
		float y = p[1] / 255.0f * 2.0f - 1.0f;
		float z = p[2] / 255.0f * 2.0f - 1.0f;
		float len = Math::sqrt(x * x + y * y + z * z);
		if (len < 1e-6f) {
			continue;
		}
		p[0] = (uint8_t)CLAMP((int)Math::round((x / len * 0.5f + 0.5f) * 255.0f), 0, 255);
		p[1] = (uint8_t)CLAMP((int)Math::round((y / len * 0.5f + 0.5f) * 255.0f), 0, 255);
		p[2] = (uint8_t)CLAMP((int)Math::round((z / len * 0.5f + 0.5f) * 255.0f), 0, 255);
	}
}

// ---------------------------------------------------------------- The filter

Ref<Image> TextureUpscaler::upscale_image(const Ref<Image> &p_image, int p_scale, Method p_method, Kind p_kind, float p_sharpen, float p_grain, bool p_tileable) {
	ERR_FAIL_COND_V_MSG(p_image.is_null() || p_image->is_empty(), Ref<Image>(), "TextureUpscaler: the image is empty.");
	ERR_FAIL_COND_V_MSG(p_scale < 2 || p_scale > 8, Ref<Image>(), "TextureUpscaler: the scale must be from 2 to 8.");

	Ref<Image> src = _copy_image(p_image);
	String error = _make_8bit(src);
	ERR_FAIL_COND_V_MSG(!error.is_empty(), Ref<Image>(), "TextureUpscaler: " + error);

	const int w = src->get_width();
	const int h = src->get_height();
	ERR_FAIL_COND_V_MSG((int64_t)w * p_scale > Image::MAX_WIDTH || (int64_t)h * p_scale > Image::MAX_HEIGHT, Ref<Image>(), "TextureUpscaler: the result would be too large.");

	const bool colour_filter = p_kind == KIND_COLOR && p_method != METHOD_FILTER;
	float fine = 0.0f;
	if (colour_filter && p_method == METHOD_FILTER_SHARPEN_GRAIN && p_grain > 0.0f) {
		fine = _fine_detail(src, p_tileable);
	}

	bool alpha = false;
	const int nc = _components(src->get_format(), alpha);

	Ref<Image> work = src;
	const int pad = p_tileable ? WRAP_PADDING : 0;
	if (pad > 0) {
		const int pw = w + 2 * pad;
		const int ph = h + 2 * pad;
		Vector<uint8_t> padded;
		padded.resize((int64_t)pw * ph * nc);
		uint8_t *dst = padded.ptrw();
		const uint8_t *s = src->get_data().ptr();
		for (int y = 0; y < ph; y++) {
			const int sy = Math::posmod(y - pad, h);
			for (int x = 0; x < pw; x++) {
				const int sx = Math::posmod(x - pad, w);
				memcpy(dst + ((int64_t)y * pw + x) * nc, s + ((int64_t)sy * w + sx) * nc, nc);
			}
		}
		work = Image::create_from_data(pw, ph, false, src->get_format(), padded);
	}

	work->resize(work->get_width() * p_scale, work->get_height() * p_scale, Image::INTERPOLATE_LANCZOS);
	if (pad > 0) {
		work = work->get_region(Rect2i(pad * p_scale, pad * p_scale, w * p_scale, h * p_scale));
	}

	if (colour_filter) {
		_sharpen_and_grain(work, p_scale, p_tileable, p_sharpen, p_method == METHOD_FILTER_SHARPEN_GRAIN ? p_grain : 0.0f, fine);
	} else if (p_kind == KIND_NORMAL) {
		_renormalize_normals(work);
	}
	return work;
}

Ref<Image> TextureUpscaler::upscale_image_gpu(const Ref<Image> &p_image, int p_scale, Method p_method, Kind p_kind, float p_sharpen, float p_grain, bool p_tileable, bool p_compress) {
	// Asked on the calling thread: the workers get the answer from the run's settings instead.
	return _upscale_image_gpu(p_image, p_scale, p_method, p_kind, p_sharpen, p_grain, p_tileable, p_compress && _pick_compress_mode() == Image::COMPRESS_S3TC, false);
}

Ref<Image> TextureUpscaler::_upscale_image_gpu(const Ref<Image> &p_image, int p_scale, Method p_method, Kind p_kind, float p_sharpen, float p_grain, bool p_tileable, bool p_block_compress, bool p_background) {
#ifdef TEXTURE_UPSCALE_GPU
	if (p_image.is_null() || p_image->is_empty() || p_scale < 2 || p_scale > 8 || !TextureUpscaleGPU::is_available()) {
		return Ref<Image>();
	}
	Ref<Image> src = _copy_image(p_image);
	if (!_make_8bit(src).is_empty()) {
		return Ref<Image>();
	}
	bool alpha = false;
	if (_components(src->get_format(), alpha) < 3) {
		return Ref<Image>(); // Greyscale and two-channel maps stay on the CPU.
	}
	TextureUpscaleGPU::Settings settings;
	settings.scale = p_scale;
	settings.tileable = p_tileable;
	settings.normals = p_kind == KIND_NORMAL;
	if (p_kind == KIND_COLOR && p_method != METHOD_FILTER) {
		settings.sharpen = p_sharpen;
		if (p_method == METHOD_FILTER_SHARPEN_GRAIN && p_grain > 0.0f) {
			settings.grain_amplitude = p_grain * CLAMP(_fine_detail(src, p_tileable), 0.0f, 12.0f);
		}
	}
	const bool was_rgb = src->get_format() == Image::FORMAT_RGB8;
	if (was_rgb) {
		src->convert(Image::FORMAT_RGBA8);
	}
	if (p_background) {
		settings.tile_pixels = 1 << 19;
	}
	if (p_block_compress) {
		// Normal maps keep two channels (BC5), images with transparency four (BC3), the rest three (BC1).
		settings.compress = p_kind == KIND_NORMAL ? TextureUpscaleGPU::COMPRESS_BC5 : (src->detect_alpha() != Image::ALPHA_NONE ? TextureUpscaleGPU::COMPRESS_BC3 : TextureUpscaleGPU::COMPRESS_BC1);
	}
	Ref<Image> result = TextureUpscaleGPU::upscale(src, settings);
	if (result.is_valid() && was_rgb && !result->is_compressed()) {
		result->convert(Image::FORMAT_RGB8);
	}
	return result;
#else
	return Ref<Image>();
#endif
}

bool TextureUpscaler::is_gpu_available() {
#ifdef TEXTURE_UPSCALE_GPU
	return TextureUpscaleGPU::initialize();
#else
	return false;
#endif
}

bool TextureUpscaler::looks_like_pixel_art(const Ref<Image> &p_image) {
	if (p_image.is_null() || p_image->is_empty()) {
		return false;
	}
	Ref<Image> img = _copy_image(p_image);
	if (!_make_8bit(img).is_empty()) {
		return false;
	}
	bool alpha = false;
	const int nc = _components(img->get_format(), alpha);
	if (nc < 3 && !(nc == 2 && alpha)) {
		return false; // Greyscale maps always have few levels.
	}
	const int count = img->get_width() * img->get_height();
	const uint8_t *data = img->get_data().ptr();
	HashSet<uint32_t> colours;
	for (int i = 0; i < count; i++) {
		uint32_t v = 0;
		for (int c = 0; c < nc; c++) {
			v = (v << 8) | data[i * nc + c];
		}
		colours.insert(v);
		if (colours.size() > 256) {
			return false;
		}
	}
	return true;
}

// ---------------------------------------------------------------- Cache

String TextureUpscaler::_cache_dir() {
	return "user://texture_upscale_cache";
}

String TextureUpscaler::_make_key(const Ref<Image> &p_source, int p_scale) const {
	uint8_t hash[32];
	const Vector<uint8_t> &data = p_source->get_data();
	CryptoCore::sha256(data.ptr(), data.size(), hash);
	String text = String::hex_encode_buffer(hash, 32);
	text += vformat("|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", p_source->get_width(), p_source->get_height(), (int)p_source->get_format(),
			ALGORITHM_VERSION, (int)run.method, (int)run.kind, p_scale, (int)Math::round(run.sharpen * 1000), (int)Math::round(run.grain * 1000),
			run.tileable ? 1 : 0, (int)run.compress_mode * 2 + (run.srgb ? 1 : 0));
	return text.sha256_text();
}

Ref<Image> TextureUpscaler::_load_cache_file(const String &p_path) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		return Ref<Image>();
	}
	if (f->get_32() != CACHE_MAGIC) {
		return Ref<Image>();
	}
	const int w = f->get_32();
	const int h = f->get_32();
	const int format = f->get_32();
	const bool mipmaps = f->get_32() != 0;
	const uint64_t size = f->get_64();
	if (w <= 0 || h <= 0 || format < 0 || format >= Image::FORMAT_MAX || size == 0 || size > (1ULL << 31) || f->get_position() + size != f->get_length()) {
		return Ref<Image>();
	}
	Vector<uint8_t> data;
	data.resize(size);
	if (f->get_buffer(data.ptrw(), size) != size) {
		return Ref<Image>();
	}
	Ref<Image> img = Image::create_from_data(w, h, mipmaps, (Image::Format)format, data);
	if (img.is_null() || img->is_empty()) {
		return Ref<Image>();
	}
	return img;
}

void TextureUpscaler::_save_cache_file(const String &p_path, const Ref<Image> &p_image) {
	Ref<DirAccess> dir = DirAccess::create(DirAccess::ACCESS_USERDATA);
	dir->make_dir_recursive(_cache_dir());
	// Write to a temporary name first, so a crash never leaves a half file under the real name.
	const String tmp = p_path + ".tmp";
	{
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE);
		if (f.is_null()) {
			return;
		}
		const Vector<uint8_t> &data = p_image->get_data();
		f->store_32(CACHE_MAGIC);
		f->store_32(p_image->get_width());
		f->store_32(p_image->get_height());
		f->store_32((uint32_t)p_image->get_format());
		f->store_32(p_image->has_mipmaps() ? 1 : 0);
		f->store_64(data.size());
		f->store_buffer(data.ptr(), data.size());
	}
	dir->rename(tmp, p_path);
}

int64_t TextureUpscaler::get_cache_size_bytes() {
	Ref<DirAccess> dir = DirAccess::open(_cache_dir());
	if (dir.is_null()) {
		return 0;
	}
	int64_t total = 0;
	for (const String &f : dir->get_files()) {
		if (f.get_extension() == "tuc") {
			Ref<FileAccess> fa = FileAccess::open(_cache_dir().path_join(f), FileAccess::READ);
			if (fa.is_valid()) {
				total += fa->get_length();
			}
		}
	}
	return total;
}

void TextureUpscaler::clear_cache() {
	Ref<DirAccess> dir = DirAccess::open(_cache_dir());
	if (dir.is_null()) {
		return;
	}
	for (const String &f : dir->get_files()) {
		if (f.get_extension() == "tuc" || f.get_extension() == "tmp") {
			dir->remove(f);
		}
	}
}

// Deletes the oldest files until the folder is below the size limit.
void TextureUpscaler::_prune_cache() const {
	if (cache_limit_mb <= 0) {
		return;
	}
	struct Entry {
		String path;
		uint64_t time = 0;
		int64_t size = 0;
		bool operator<(const Entry &p_other) const { return time < p_other.time; }
	};
	Ref<DirAccess> dir = DirAccess::open(_cache_dir());
	if (dir.is_null()) {
		return;
	}
	LocalVector<Entry> entries;
	int64_t total = 0;
	for (const String &f : dir->get_files()) {
		if (f.get_extension() != "tuc") {
			continue;
		}
		Entry e;
		e.path = _cache_dir().path_join(f);
		Ref<FileAccess> fa = FileAccess::open(e.path, FileAccess::READ);
		if (fa.is_null()) {
			continue;
		}
		e.size = fa->get_length();
		e.time = FileAccess::get_modified_time(e.path);
		total += e.size;
		entries.push_back(e);
	}
	const int64_t limit = (int64_t)cache_limit_mb * 1024 * 1024;
	if (total <= limit) {
		return;
	}
	entries.sort();
	for (const Entry &e : entries) {
		if (total <= limit) {
			break;
		}
		if (dir->remove(e.path.get_file()) == OK) {
			total -= e.size;
		}
	}
}

// ---------------------------------------------------------------- Run

Image::CompressMode TextureUpscaler::_pick_compress_mode() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!rs) {
		return Image::COMPRESS_MAX;
	}
	if (rs->has_os_feature("s3tc")) {
		return Image::COMPRESS_S3TC;
	}
	if (rs->has_os_feature("etc2")) {
		return Image::COMPRESS_ETC2;
	}
	if (rs->has_os_feature("astc")) {
		return Image::COMPRESS_ASTC;
	}
	if (rs->has_os_feature("bptc")) {
		return Image::COMPRESS_BPTC;
	}
	return Image::COMPRESS_MAX;
}

// Textures exported at a lower resolution report their original size but hold fewer pixels. If the original is a whole
// multiple (2 to 8) of what is stored, that multiple is the factor that brings the texture back to its size.
int TextureUpscaler::_scale_to_reported_size(const Ref<Image> &p_image, const Size2 &p_reported, int p_default) {
	const int w = p_image->get_width();
	const int h = p_image->get_height();
	const int rw = (int)p_reported.x;
	const int rh = (int)p_reported.y;
	if (w <= 0 || h <= 0 || rw <= w || rh <= h) {
		return p_default;
	}
	const int factor = (int)Math::round((float)rw / (float)w);
	if (factor < 2 || factor > 8 || factor * w != rw || factor * h != rh) {
		return p_default;
	}
	return factor;
}

void TextureUpscaler::_work_item_static(void *p_item) {
	Item *item = static_cast<Item *>(p_item);
	item->owner->_work_item(item);
}

void TextureUpscaler::_work_item(Item *p_item) {
	if (cancel_requested.is_set()) {
		p_item->error = "Cancelled.";
		p_item->source.unref();
		p_item->done.set();
		return;
	}
	Ref<Image> source = p_item->source;
	if ((int64_t)source->get_width() * p_item->scale > run.max_size || (int64_t)source->get_height() * p_item->scale > run.max_size) {
		p_item->error = vformat("The result would be larger than max_size (%d).", run.max_size);
		p_item->source.unref();
		p_item->done.set();
		return;
	}
	p_item->key = _make_key(source, p_item->scale);
	const String cache_path = _cache_dir().path_join(p_item->key + ".tuc");

	if (run.use_cache && FileAccess::exists(cache_path)) {
		Ref<Image> cached = _load_cache_file(cache_path);
		if (cached.is_valid()) {
			p_item->result = cached;
			p_item->from_cache = true;
			p_item->source.unref();
			p_item->done.set();
			return;
		}
	}

	if (run.kind == KIND_COLOR && looks_like_pixel_art(source)) {
		p_item->error = "Looks like pixel art or flat colours (256 colours or fewer): a smoothing filter would ruin it, so it was left alone.";
	} else {
		Ref<Image> result;
		if (run.use_gpu) {
			result = _upscale_image_gpu(source, p_item->scale, run.method, run.kind, run.sharpen, run.grain, run.tileable, run.compress_mode == Image::COMPRESS_S3TC, run.gpu_background);
			p_item->on_gpu = result.is_valid();
		}
		if (result.is_null()) {
			result = upscale_image(source, p_item->scale, run.method, run.kind, run.sharpen, run.grain, run.tileable);
		}
		if (result.is_null()) {
			p_item->error = "The image could not be upscaled (see the log).";
		} else {
			// A result the card has already compressed comes with its mipmaps.
			if (!result->is_compressed()) {
				result->generate_mipmaps(run.kind == KIND_NORMAL);
			}
			if (!result->is_compressed() && run.compress_mode != Image::COMPRESS_MAX) {
				Image::CompressSource cs = run.kind == KIND_NORMAL ? Image::COMPRESS_SOURCE_NORMAL : (run.srgb && run.kind == KIND_COLOR ? Image::COMPRESS_SOURCE_SRGB : Image::COMPRESS_SOURCE_GENERIC);
				Ref<Image> compressed = _copy_image(result);
				if (compressed->compress(run.compress_mode, cs) == OK) {
					result = compressed;
				} else {
					p_item->note = "Stored uncompressed: this build cannot compress for the graphics card's format.";
				}
			}
			p_item->result = result;
			if (run.use_cache) {
				_save_cache_file(cache_path, result);
			}
		}
	}
	p_item->source.unref();
	p_item->done.set();
}

void TextureUpscaler::start(const PackedStringArray &p_paths) {
	ERR_FAIL_COND_MSG(state == STATE_RUNNING, "TextureUpscaler: a run is already in progress.");
	ERR_FAIL_COND_MSG(!is_inside_tree(), "TextureUpscaler: add the node to the scene tree before calling start().");
	_clear_items();

	PackedStringArray list = p_paths.is_empty() ? paths : p_paths;
	for (const String &p : list) {
		if (items_by_path.has(p) || p.is_empty()) {
			continue;
		}
		Item *item = memnew(Item);
		item->owner = this;
		item->path = p;
		items.push_back(item);
		items_by_path[p] = item;
	}

	run.method = method;
	run.kind = kind;
	run.scale = scale;
	run.restore_original_size = restore_original_size;
	run.use_gpu = use_gpu;
	run.load_source_files = load_source_files;
	run.gpu_background = gpu_background;
	if (use_gpu) {
		is_gpu_available(); // Creates the device on the main thread; the workers only use it.
	}
	run.sharpen = sharpen;
	run.grain = grain;
	run.tileable = tileable;
	run.compress = compress;
	run.srgb = srgb;
	run.use_cache = use_cache;
	run.max_size = max_size;
	run.compress_mode = compress ? _pick_compress_mode() : Image::COMPRESS_MAX;

	cancel_requested.clear();
	next_to_prepare = 0;
	delivered_count = 0;
	state = STATE_RUNNING;
	_set_status(items.is_empty() ? "Nothing to upscale." : "Upscaling textures");
	if (items.is_empty()) {
		call_deferred("_finish_run");
		return;
	}
	set_process_internal(true);
}

void TextureUpscaler::cancel() {
	if (state == STATE_RUNNING) {
		cancel_requested.set();
		_set_status("Cancelling");
	}
}

float TextureUpscaler::get_progress() const {
	if (items.is_empty()) {
		return state == STATE_FINISHED ? 1.0f : 0.0f;
	}
	return (float)delivered_count / (float)items.size();
}

void TextureUpscaler::_set_status(const String &p_status) {
	status = p_status;
}

// Loads the next source images on the main thread and hands them to worker threads. Only a few are in flight at
// once, so memory stays bounded when the list is long.
void TextureUpscaler::_prepare_items() {
	if (cancel_requested.is_set()) {
		return;
	}
	const uint64_t start_usec = OS::get_singleton()->get_ticks_usec();
	const uint32_t max_in_flight = MAX(2, WorkerThreadPool::get_singleton()->get_thread_count());
	while (next_to_prepare < items.size() && (next_to_prepare - delivered_count) < max_in_flight) {
		Item *item = items[next_to_prepare++];
		item->scale = run.scale;
		Ref<Image> image;
		if (run.load_source_files && FileAccess::exists(item->path)) {
			// The picture file itself, not the imported copy. ImageLoader directly: Image::load_from_file warns about res:// files, which is what is wanted here.
			image.instantiate();
			if (ImageLoader::load_image(item->path, image) != OK) {
				image.unref();
			}
		}
		if ((image.is_null() || image->is_empty()) && ResourceLoader::exists(item->path)) {
			Ref<Resource> res = ResourceLoader::load(item->path);
			Ref<Texture2D> tex = res;
			if (tex.is_valid()) {
				image = tex->get_image();
				if (run.restore_original_size && image.is_valid() && !image->is_empty()) {
					item->scale = _scale_to_reported_size(image, tex->get_size(), run.scale);
				}
			} else {
				image = res;
			}
		}
		if ((image.is_null() || image->is_empty()) && FileAccess::exists(item->path)) {
			image = Image::load_from_file(item->path);
		}
		if (image.is_null() || image->is_empty()) {
			item->error = "The texture could not be loaded.";
			item->prepared = true;
			item->done.set();
		} else {
			item->source = _copy_image(image);
			item->prepared = true;
			item->task = WorkerThreadPool::get_singleton()->add_native_task(&TextureUpscaler::_work_item_static, item, false, "TextureUpscaler");
		}
		if (OS::get_singleton()->get_ticks_usec() - start_usec > 4000) {
			break; // Keep the frame short; the rest follows in the next frames.
		}
	}
}

void TextureUpscaler::_deliver_items() {
	bool any = false;
	for (uint32_t i = 0; i < next_to_prepare && i < items.size(); i++) {
		Item *item = items[i];
		if (item->delivered || !item->prepared || !item->done.is_set()) {
			continue;
		}
		if (item->task != WorkerThreadPool::INVALID_TASK_ID) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(item->task);
			item->task = WorkerThreadPool::INVALID_TASK_ID;
		}
		item->delivered = true;
		delivered_count++;
		any = true;
		if (item->result.is_valid()) {
			item->texture = ImageTexture::create_from_image(item->result);
			item->result_bytes = item->result->get_data().size();
			item->result.unref();
			emit_signal("texture_ready", item->path, item->texture);
		} else {
			if (item->error != "Cancelled.") {
				WARN_PRINT("TextureUpscaler: " + item->path + ": " + item->error);
			}
			emit_signal("texture_failed", item->path, item->error);
		}
	}
	if (any) {
		_set_status(vformat("Upscaling textures (%d of %d)", delivered_count, (int)items.size()));
		emit_signal("progress_changed", get_progress(), status);
	}
	const bool all_prepared_done = cancel_requested.is_set() ? delivered_count == next_to_prepare : delivered_count == items.size();
	if (state == STATE_RUNNING && all_prepared_done) {
		_finish_run();
	}
}

void TextureUpscaler::_finish_run() {
	if (state != STATE_RUNNING) {
		return;
	}
	for (uint32_t i = next_to_prepare; i < items.size(); i++) {
		Item *item = items[i];
		if (!item->delivered) {
			item->error = "Cancelled.";
			item->delivered = true;
			delivered_count++;
			emit_signal("texture_failed", item->path, item->error);
		}
	}
	set_process_internal(false);
	state = STATE_FINISHED;
	if (use_cache) {
		_prune_cache();
	}
	_set_status(cancel_requested.is_set() ? "Cancelled" : "Done");
	emit_signal("progress_changed", get_progress(), status);
	emit_signal("finished");
}

void TextureUpscaler::_clear_items() {
	cancel_requested.set();
	for (Item *item : items) {
		if (item->task != WorkerThreadPool::INVALID_TASK_ID) {
			WorkerThreadPool::get_singleton()->wait_for_task_completion(item->task);
		}
		memdelete(item);
	}
	items.clear();
	items_by_path.clear();
	cancel_requested.clear();
}

Ref<Texture2D> TextureUpscaler::get_result(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item ? (*item)->texture : Ref<Texture2D>();
}

String TextureUpscaler::get_error(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item ? (*item)->error : String();
}

String TextureUpscaler::get_note(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item ? (*item)->note : String();
}

PackedStringArray TextureUpscaler::get_failed_paths() const {
	PackedStringArray failed;
	for (const Item *item : items) {
		if (item->delivered && item->texture.is_null()) {
			failed.push_back(item->path);
		}
	}
	return failed;
}

int64_t TextureUpscaler::get_result_bytes(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item ? (*item)->result_bytes : 0;
}

bool TextureUpscaler::was_calculated_on_gpu(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item && (*item)->on_gpu;
}

bool TextureUpscaler::was_cached(const String &p_path) const {
	Item *const *item = items_by_path.getptr(p_path);
	return item && (*item)->from_cache;
}

void TextureUpscaler::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			if (autostart && !paths.is_empty() && !Engine::get_singleton()->is_editor_hint()) {
				start();
			}
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			if (state == STATE_RUNNING) {
				_prepare_items();
				_deliver_items();
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (state == STATE_RUNNING) {
				cancel_requested.set();
				state = STATE_IDLE;
				set_process_internal(false);
				_clear_items();
			}
		} break;
	}
}

void TextureUpscaler::_bind_methods() {
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("upscale_image", "image", "scale", "method", "kind", "sharpen", "grain", "tileable"), &TextureUpscaler::upscale_image, DEFVAL(2), DEFVAL(METHOD_FILTER_SHARPEN_GRAIN), DEFVAL(KIND_COLOR), DEFVAL(0.6f), DEFVAL(0.4f), DEFVAL(true));
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("upscale_image_gpu", "image", "scale", "method", "kind", "sharpen", "grain", "tileable", "compress"), &TextureUpscaler::upscale_image_gpu, DEFVAL(2), DEFVAL(METHOD_FILTER_SHARPEN_GRAIN), DEFVAL(KIND_COLOR), DEFVAL(0.6f), DEFVAL(0.4f), DEFVAL(true), DEFVAL(false));
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("is_gpu_available"), &TextureUpscaler::is_gpu_available);
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("looks_like_pixel_art", "image"), &TextureUpscaler::looks_like_pixel_art);
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("get_cache_size_bytes"), &TextureUpscaler::get_cache_size_bytes);
	ClassDB::bind_static_method("TextureUpscaler", D_METHOD("clear_cache"), &TextureUpscaler::clear_cache);

	ClassDB::bind_method(D_METHOD("set_paths", "paths"), &TextureUpscaler::set_paths);
	ClassDB::bind_method(D_METHOD("get_paths"), &TextureUpscaler::get_paths);
	ClassDB::bind_method(D_METHOD("set_autostart", "enable"), &TextureUpscaler::set_autostart);
	ClassDB::bind_method(D_METHOD("get_autostart"), &TextureUpscaler::get_autostart);
	ClassDB::bind_method(D_METHOD("set_method", "method"), &TextureUpscaler::set_method);
	ClassDB::bind_method(D_METHOD("get_method"), &TextureUpscaler::get_method);
	ClassDB::bind_method(D_METHOD("set_kind", "kind"), &TextureUpscaler::set_kind);
	ClassDB::bind_method(D_METHOD("get_kind"), &TextureUpscaler::get_kind);
	ClassDB::bind_method(D_METHOD("set_scale", "scale"), &TextureUpscaler::set_scale);
	ClassDB::bind_method(D_METHOD("get_scale"), &TextureUpscaler::get_scale);
	ClassDB::bind_method(D_METHOD("set_sharpen", "amount"), &TextureUpscaler::set_sharpen);
	ClassDB::bind_method(D_METHOD("get_sharpen"), &TextureUpscaler::get_sharpen);
	ClassDB::bind_method(D_METHOD("set_grain", "amount"), &TextureUpscaler::set_grain);
	ClassDB::bind_method(D_METHOD("get_grain"), &TextureUpscaler::get_grain);
	ClassDB::bind_method(D_METHOD("set_tileable", "enable"), &TextureUpscaler::set_tileable);
	ClassDB::bind_method(D_METHOD("is_tileable"), &TextureUpscaler::is_tileable);
	ClassDB::bind_method(D_METHOD("set_restore_original_size", "enable"), &TextureUpscaler::set_restore_original_size);
	ClassDB::bind_method(D_METHOD("get_restore_original_size"), &TextureUpscaler::get_restore_original_size);
	ClassDB::bind_method(D_METHOD("set_use_gpu", "enable"), &TextureUpscaler::set_use_gpu);
	ClassDB::bind_method(D_METHOD("get_use_gpu"), &TextureUpscaler::get_use_gpu);
	ClassDB::bind_method(D_METHOD("set_load_source_files", "enable"), &TextureUpscaler::set_load_source_files);
	ClassDB::bind_method(D_METHOD("get_load_source_files"), &TextureUpscaler::get_load_source_files);
	ClassDB::bind_method(D_METHOD("set_gpu_background", "enable"), &TextureUpscaler::set_gpu_background);
	ClassDB::bind_method(D_METHOD("get_gpu_background"), &TextureUpscaler::get_gpu_background);
	ClassDB::bind_method(D_METHOD("set_compress", "enable"), &TextureUpscaler::set_compress);
	ClassDB::bind_method(D_METHOD("get_compress"), &TextureUpscaler::get_compress);
	ClassDB::bind_method(D_METHOD("set_srgb", "enable"), &TextureUpscaler::set_srgb);
	ClassDB::bind_method(D_METHOD("is_srgb"), &TextureUpscaler::is_srgb);
	ClassDB::bind_method(D_METHOD("set_use_cache", "enable"), &TextureUpscaler::set_use_cache);
	ClassDB::bind_method(D_METHOD("get_use_cache"), &TextureUpscaler::get_use_cache);
	ClassDB::bind_method(D_METHOD("set_cache_limit_mb", "megabytes"), &TextureUpscaler::set_cache_limit_mb);
	ClassDB::bind_method(D_METHOD("get_cache_limit_mb"), &TextureUpscaler::get_cache_limit_mb);
	ClassDB::bind_method(D_METHOD("set_max_size", "size"), &TextureUpscaler::set_max_size);
	ClassDB::bind_method(D_METHOD("get_max_size"), &TextureUpscaler::get_max_size);

	ClassDB::bind_method(D_METHOD("start", "paths"), &TextureUpscaler::start, DEFVAL(PackedStringArray()));
	ClassDB::bind_method(D_METHOD("cancel"), &TextureUpscaler::cancel);
	ClassDB::bind_method(D_METHOD("is_running"), &TextureUpscaler::is_running);
	ClassDB::bind_method(D_METHOD("is_finished"), &TextureUpscaler::is_finished);
	ClassDB::bind_method(D_METHOD("get_progress"), &TextureUpscaler::get_progress);
	ClassDB::bind_method(D_METHOD("get_status"), &TextureUpscaler::get_status);
	ClassDB::bind_method(D_METHOD("get_result", "path"), &TextureUpscaler::get_result);
	ClassDB::bind_method(D_METHOD("get_error", "path"), &TextureUpscaler::get_error);
	ClassDB::bind_method(D_METHOD("get_note", "path"), &TextureUpscaler::get_note);
	ClassDB::bind_method(D_METHOD("get_failed_paths"), &TextureUpscaler::get_failed_paths);
	ClassDB::bind_method(D_METHOD("was_cached", "path"), &TextureUpscaler::was_cached);
	ClassDB::bind_method(D_METHOD("get_result_bytes", "path"), &TextureUpscaler::get_result_bytes);
	ClassDB::bind_method(D_METHOD("was_calculated_on_gpu", "path"), &TextureUpscaler::was_calculated_on_gpu);
	ClassDB::bind_method(D_METHOD("_finish_run"), &TextureUpscaler::_finish_run);

	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "paths", PROPERTY_HINT_ARRAY_TYPE, "String"), "set_paths", "get_paths");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "autostart"), "set_autostart", "get_autostart");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "method", PROPERTY_HINT_ENUM, "Filter,Filter + Sharpen,Filter + Sharpen + Grain"), "set_method", "get_method");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "kind", PROPERTY_HINT_ENUM, "Color,Data,Normal"), "set_kind", "get_kind");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "scale", PROPERTY_HINT_RANGE, "2,8,1"), "set_scale", "get_scale");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "sharpen", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_sharpen", "get_sharpen");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "grain", PROPERTY_HINT_RANGE, "0,2,0.01"), "set_grain", "get_grain");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "tileable"), "set_tileable", "is_tileable");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "restore_original_size"), "set_restore_original_size", "get_restore_original_size");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_gpu"), "set_use_gpu", "get_use_gpu");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "load_source_files"), "set_load_source_files", "get_load_source_files");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "gpu_background"), "set_gpu_background", "get_gpu_background");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "compress"), "set_compress", "get_compress");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "srgb"), "set_srgb", "is_srgb");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "use_cache"), "set_use_cache", "get_use_cache");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cache_limit_mb", PROPERTY_HINT_RANGE, "0,16384,1,or_greater,suffix:MB"), "set_cache_limit_mb", "get_cache_limit_mb");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "max_size", PROPERTY_HINT_RANGE, "64,16384,1,suffix:px"), "set_max_size", "get_max_size");

	ADD_SIGNAL(MethodInfo("progress_changed", PropertyInfo(Variant::FLOAT, "progress"), PropertyInfo(Variant::STRING, "status")));
	ADD_SIGNAL(MethodInfo("texture_ready", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::OBJECT, "texture", PROPERTY_HINT_RESOURCE_TYPE, "Texture2D")));
	ADD_SIGNAL(MethodInfo("texture_failed", PropertyInfo(Variant::STRING, "path"), PropertyInfo(Variant::STRING, "reason")));
	ADD_SIGNAL(MethodInfo("finished"));

	BIND_ENUM_CONSTANT(METHOD_FILTER);
	BIND_ENUM_CONSTANT(METHOD_FILTER_SHARPEN);
	BIND_ENUM_CONSTANT(METHOD_FILTER_SHARPEN_GRAIN);
	BIND_ENUM_CONSTANT(KIND_COLOR);
	BIND_ENUM_CONSTANT(KIND_DATA);
	BIND_ENUM_CONSTANT(KIND_NORMAL);
}

TextureUpscaler::TextureUpscaler() {
}

TextureUpscaler::~TextureUpscaler() {
	_clear_items();
}
