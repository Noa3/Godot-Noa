/**************************************************************************/
/*  texture_upscaler.h                                                    */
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

#pragma once

#include "core/io/image.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/templates/local_vector.h"
#include "core/templates/safe_refcount.h"
#include "scene/main/node.h"
#include "scene/resources/texture.h"

// Makes textures larger while a game loads (or in the editor) and keeps the result on disk.
//
// The built-in method is a filter (Lanczos, optional sharpening and grain). It runs on the CPU in worker
// threads, needs no graphics card features and no extra files. The result is mip-mapped and, where the
// engine has a compressor for the card's format, compressed so that video memory stays small.
class TextureUpscaler : public Node {
	GDCLASS(TextureUpscaler, Node);

public:
	enum Method {
		METHOD_FILTER, // Lanczos only.
		METHOD_FILTER_SHARPEN, // Lanczos and unsharp mask.
		METHOD_FILTER_SHARPEN_GRAIN, // Lanczos, unsharp mask and fine grain.
	};

	enum Kind {
		KIND_COLOR, // Colour map (albedo, emission): sharpening and grain allowed.
		KIND_DATA, // Roughness, metallic, AO, masks: plain filter only.
		KIND_NORMAL, // Normal map: plain filter, then the vectors are made unit length again.
	};

	enum State {
		STATE_IDLE,
		STATE_RUNNING,
		STATE_FINISHED,
	};

private:
	// Settings of the run in progress. Worker threads only read this copy, so changing the properties while a
	// run is going does not affect it.
	struct Params {
		Method method = METHOD_FILTER_SHARPEN_GRAIN;
		Kind kind = KIND_COLOR;
		int scale = 2;
		float sharpen = 0.6f;
		float grain = 0.4f;
		bool tileable = true;
		bool restore_original_size = true;
		bool use_gpu = true;
		bool gpu_background = false;
		bool load_source_files = false;
		bool compress = true;
		bool srgb = true;
		bool use_cache = true;
		int max_size = 4096;
		Image::CompressMode compress_mode = Image::COMPRESS_MAX; // COMPRESS_MAX: do not compress.
	};

	struct Item {
		TextureUpscaler *owner = nullptr;
		String path;
		Ref<Image> source;
		Ref<Image> result;
		String key;
		String error;
		String note; // Non-fatal remarks (for example "stored uncompressed").
		bool from_cache = false;
		bool on_gpu = false;
		int64_t result_bytes = 0; // Video memory of the delivered texture (all mipmaps).
		int scale = 2; // This texture's factor: the run's scale, or the factor back to the size the texture reports.
		bool prepared = false;
		SafeFlag done;
		bool delivered = false;
		WorkerThreadPool::TaskID task = WorkerThreadPool::INVALID_TASK_ID;
		Ref<Texture2D> texture;
	};

	PackedStringArray paths;
	bool autostart = false;
	Method method = METHOD_FILTER_SHARPEN_GRAIN;
	Kind kind = KIND_COLOR;
	int scale = 2;
	float sharpen = 0.6f;
	float grain = 0.4f;
	bool tileable = true;
	bool restore_original_size = true;
	bool use_gpu = true;
	bool gpu_background = false;
	bool load_source_files = false;
	bool compress = true;
	bool srgb = true;
	bool use_cache = true;
	int cache_limit_mb = 512;
	int max_size = 4096;

	State state = STATE_IDLE;
	String status;
	LocalVector<Item *> items;
	HashMap<String, Item *> items_by_path;
	uint32_t next_to_prepare = 0;
	uint32_t delivered_count = 0;
	SafeFlag cancel_requested;
	Params run;

	static String _cache_dir();
	String _make_key(const Ref<Image> &p_source, int p_scale) const;
	static Ref<Image> _load_cache_file(const String &p_path);
	static void _save_cache_file(const String &p_path, const Ref<Image> &p_image);
	void _prune_cache() const;

	static int _scale_to_reported_size(const Ref<Image> &p_image, const Size2 &p_reported, int p_default);
	static void _work_item_static(void *p_item);
	void _work_item(Item *p_item);
	void _prepare_items();
	void _deliver_items();
	void _clear_items();
	void _finish_run();
	static Image::CompressMode _pick_compress_mode();
	static Ref<Image> _upscale_image_gpu(const Ref<Image> &p_image, int p_scale, Method p_method, Kind p_kind, float p_sharpen, float p_grain, bool p_tileable, bool p_block_compress, bool p_background);
	void _set_status(const String &p_status);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// The filter itself, usable without the node.
	static Ref<Image> upscale_image(const Ref<Image> &p_image, int p_scale = 2, Method p_method = METHOD_FILTER_SHARPEN_GRAIN, Kind p_kind = KIND_COLOR, float p_sharpen = 0.6f, float p_grain = 0.4f, bool p_tileable = true);
	// The same filter on the graphics card. Returns null (without an error) when there is no usable device.
	static Ref<Image> upscale_image_gpu(const Ref<Image> &p_image, int p_scale = 2, Method p_method = METHOD_FILTER_SHARPEN_GRAIN, Kind p_kind = KIND_COLOR, float p_sharpen = 0.6f, float p_grain = 0.4f, bool p_tileable = true, bool p_compress = false);
	static bool is_gpu_available();
	static bool looks_like_pixel_art(const Ref<Image> &p_image);

	void set_paths(const PackedStringArray &p_paths) { paths = p_paths; }
	PackedStringArray get_paths() const { return paths; }
	void set_autostart(bool p_enable) { autostart = p_enable; }
	bool get_autostart() const { return autostart; }
	void set_method(Method p_method) { method = p_method; }
	Method get_method() const { return method; }
	void set_kind(Kind p_kind) { kind = p_kind; }
	Kind get_kind() const { return kind; }
	void set_scale(int p_scale) { scale = CLAMP(p_scale, 2, 8); }
	int get_scale() const { return scale; }
	void set_sharpen(float p_amount) { sharpen = CLAMP(p_amount, 0.0f, 2.0f); }
	float get_sharpen() const { return sharpen; }
	void set_grain(float p_amount) { grain = CLAMP(p_amount, 0.0f, 2.0f); }
	float get_grain() const { return grain; }
	void set_tileable(bool p_enable) { tileable = p_enable; }
	bool is_tileable() const { return tileable; }
	void set_restore_original_size(bool p_enable) { restore_original_size = p_enable; }
	bool get_restore_original_size() const { return restore_original_size; }
	void set_use_gpu(bool p_enable) { use_gpu = p_enable; }
	bool get_use_gpu() const { return use_gpu; }
	void set_load_source_files(bool p_enable) { load_source_files = p_enable; }
	bool get_load_source_files() const { return load_source_files; }
	void set_gpu_background(bool p_enable) { gpu_background = p_enable; }
	bool get_gpu_background() const { return gpu_background; }
	void set_compress(bool p_enable) { compress = p_enable; }
	bool get_compress() const { return compress; }
	void set_srgb(bool p_enable) { srgb = p_enable; }
	bool is_srgb() const { return srgb; }
	void set_use_cache(bool p_enable) { use_cache = p_enable; }
	bool get_use_cache() const { return use_cache; }
	void set_cache_limit_mb(int p_mb) { cache_limit_mb = MAX(p_mb, 0); }
	int get_cache_limit_mb() const { return cache_limit_mb; }
	void set_max_size(int p_size) { max_size = CLAMP(p_size, 64, 16384); }
	int get_max_size() const { return max_size; }

	void start(const PackedStringArray &p_paths = PackedStringArray());
	void cancel();
	bool is_running() const { return state == STATE_RUNNING; }
	bool is_finished() const { return state == STATE_FINISHED; }
	float get_progress() const;
	String get_status() const { return status; }
	Ref<Texture2D> get_result(const String &p_path) const;
	String get_error(const String &p_path) const;
	String get_note(const String &p_path) const;
	PackedStringArray get_failed_paths() const;
	bool was_cached(const String &p_path) const;
	int64_t get_result_bytes(const String &p_path) const;
	bool was_calculated_on_gpu(const String &p_path) const;

	static int64_t get_cache_size_bytes();
	static void clear_cache();

	TextureUpscaler();
	~TextureUpscaler();
};

VARIANT_ENUM_CAST(TextureUpscaler::Method);
VARIANT_ENUM_CAST(TextureUpscaler::Kind);
