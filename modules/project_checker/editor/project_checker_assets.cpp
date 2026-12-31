/**************************************************************************/
/*  project_checker_assets.cpp                                            */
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

#ifdef TOOLS_ENABLED

#include "project_checker.h"
#include "project_checker_context.h"

#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/object/class_db.h"
#include "core/string/translation_server.h"

// -------------------------------------------------------------------------------------------------------------
// Image sizes, read from the file header only (no decoding).

static uint16_t _get_be16(Ref<FileAccess> &f) {
	const uint16_t hi = f->get_8();
	const uint16_t lo = f->get_8();
	return (hi << 8) | lo;
}

static uint32_t _get_be32(Ref<FileAccess> &f) {
	const uint32_t hi = _get_be16(f);
	const uint32_t lo = _get_be16(f);
	return (hi << 16) | lo;
}

bool ProjectChecker::read_image_size(const String &p_disk_path, int &r_width, int &r_height) {
	Ref<FileAccess> f = FileAccess::open(p_disk_path, FileAccess::READ);
	if (f.is_null() || f->get_length() < 26) {
		return false;
	}
	const String ext = p_disk_path.get_extension().to_lower();
	r_width = 0;
	r_height = 0;

	if (ext == "png") {
		const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
		for (int i = 0; i < 8; i++) {
			if (f->get_8() != sig[i]) {
				return false;
			}
		}
		_get_be32(f); // IHDR length.
		if (f->get_32() != 0x52444849) { // "IHDR", read little-endian.
			return false;
		}
		r_width = _get_be32(f);
		r_height = _get_be32(f);
	} else if (ext == "jpg" || ext == "jpeg") {
		if (f->get_8() != 0xFF || f->get_8() != 0xD8) {
			return false;
		}
		while (!f->eof_reached()) {
			if (f->get_8() != 0xFF) {
				continue;
			}
			uint8_t marker = f->get_8();
			while (marker == 0xFF && !f->eof_reached()) {
				marker = f->get_8();
			}
			if (marker == 0x00 || marker == 0x01 || marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7)) {
				continue;
			}
			const uint16_t length = _get_be16(f);
			if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
				f->get_8(); // Precision.
				r_height = _get_be16(f);
				r_width = _get_be16(f);
				break;
			}
			if (length < 2) {
				return false;
			}
			f->seek(f->get_position() + length - 2);
		}
	} else if (ext == "bmp") {
		if (f->get_8() != 'B' || f->get_8() != 'M') {
			return false;
		}
		f->seek(18);
		r_width = int32_t(f->get_32());
		const int32_t height = int32_t(f->get_32());
		r_height = height < 0 ? -height : height;
	} else if (ext == "tga") {
		f->seek(12);
		r_width = f->get_16();
		r_height = f->get_16();
	} else if (ext == "webp") {
		if (f->get_32() != 0x46464952) { // "RIFF"
			return false;
		}
		f->get_32();
		if (f->get_32() != 0x50424557) { // "WEBP"
			return false;
		}
		const uint32_t chunk = f->get_32();
		f->get_32(); // Chunk size.
		if (chunk == 0x20385056) { // "VP8 " lossy
			f->get_buffer(3); // Frame tag.
			if (f->get_8() != 0x9d || f->get_8() != 0x01 || f->get_8() != 0x2a) {
				return false;
			}
			r_width = f->get_16() & 0x3fff;
			r_height = f->get_16() & 0x3fff;
		} else if (chunk == 0x4c385056) { // "VP8L" lossless
			if (f->get_8() != 0x2f) {
				return false;
			}
			const uint32_t bits = f->get_32();
			r_width = int(bits & 0x3fff) + 1;
			r_height = int((bits >> 14) & 0x3fff) + 1;
		} else if (chunk == 0x58385056) { // "VP8X" extended
			f->get_32(); // Flags and reserved bytes.
			const uint32_t w = f->get_8() | (f->get_8() << 8) | (f->get_8() << 16);
			const uint32_t h = f->get_8() | (f->get_8() << 8) | (f->get_8() << 16);
			r_width = int(w) + 1;
			r_height = int(h) + 1;
		} else {
			return false;
		}
	} else {
		return false;
	}
	return r_width > 0 && r_height > 0;
}

// Graphics memory of a texture on the card, roughly: 4 bytes per pixel when stored as it is, 1 byte per pixel when
// compressed for the card (BC7 / ASTC 8x8 class formats), a third more with mipmaps.
int64_t ProjectChecker::estimate_gpu_bytes(int p_width, int p_height, int p_compress_mode, bool p_mipmaps) {
	const bool compressed = p_compress_mode == 2 || p_compress_mode == 4;
	double bytes = double(p_width) * double(p_height) * (compressed ? 1.0 : 4.0);
	if (p_mipmaps) {
		bytes *= 4.0 / 3.0;
	}
	return int64_t(bytes);
}

// -------------------------------------------------------------------------------------------------------------

static Ref<ConfigFile> _load_import(ProjectChecker::Context &p_ctx, const String &p_path, const String &p_importer) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	if (cf->load(p_ctx.disk(p_path + ".import")) != OK) {
		return Ref<ConfigFile>();
	}
	if (String(cf->get_value("remap", "importer", "")) != p_importer) {
		return Ref<ConfigFile>();
	}
	return cf;
}

// Options of the texture importer that the "Texture2D Streamed" importer cannot do (kept in step with
// GodotNoaStreamingConvert::can_carry_over_options in the editor). Transparency is not looked at here: the convert tool
// opens the picture for that, this check only counts.
static bool _streaming_options_supported(const Ref<ConfigFile> &p_import) {
	const struct {
		const char *key;
		Variant default_value;
	} checks[] = {
		{ "mipmaps/limit", -1 },
		{ "mipmaps/preserve_alpha_test_coverage", false },
		{ "process/channel_remap/red", 0 },
		{ "process/channel_remap/green", 1 },
		{ "process/channel_remap/blue", 2 },
		{ "process/channel_remap/alpha", 3 },
		{ "process/premult_alpha", false },
		{ "process/normal_map_invert_y", false },
		{ "process/hdr_as_srgb", false },
		{ "process/hdr_clamp_exposure", false },
		{ "process/size_limit", 0 },
		{ "export/lower_resolution", 0 },
	};
	for (const auto &c : checks) {
		if (p_import->get_value("params", c.key, c.default_value) != c.default_value) {
			return false;
		}
	}
	return !(bool(p_import->get_value("params", "compress/high_quality", false)) && int(p_import->get_value("params", "compress/high_quality_mode", 0)) != 0);
}

void ProjectChecker::_check_textures(Context &p_ctx) {
	// Texture streaming needs the Forward+ or Mobile renderer and the streamed texture class in this editor.
	int streaming_min_size = 512;
	bool streaming_possible = p_ctx.opts.offer_streaming_convert && p_ctx.enabled("texture_streaming_candidates") && ClassDB::class_exists("StreamedTexture2D");
	if (streaming_possible) {
		Ref<ConfigFile> project;
		project.instantiate();
		if (project->load(p_ctx.disk("res://project.godot")) == OK) {
			const String renderer = project->get_value("rendering", "renderer/rendering_method", "forward_plus");
			streaming_possible = renderer == "forward_plus" || renderer == "mobile";
			streaming_min_size = project->get_value("rendering", "textures/streaming/auto_import/min_size", 512);
		}
	}
	int streaming_count = 0;
	int64_t streaming_bytes = 0;
	Vector<String> streaming_examples;

	for (const String &path : p_ctx.files) {
		if (!ProjectCheckerUtil::is_image_extension(path.get_extension().to_lower())) {
			continue;
		}
		const Ref<ConfigFile> cf = _load_import(p_ctx, path, "texture");
		if (cf.is_null()) {
			continue;
		}
		int w = 0;
		int h = 0;
		if (!read_image_size(p_ctx.disk(path), w, h)) {
			continue;
		}
		const int mode = cf->get_value("params", "compress/mode", 0);
		const bool mipmaps = cf->get_value("params", "mipmaps/generate", false);
		const int size_limit = cf->get_value("params", "process/size_limit", 0);
		const bool in_3d = p_ctx.textures_in_3d.has(path);
		const int longest = MAX(w, h);
		const String category = TTR("Textures");

		if (streaming_possible && in_3d && mode == 2 && mipmaps && longest >= streaming_min_size && _streaming_options_supported(cf)) {
			streaming_count++;
			streaming_bytes += estimate_gpu_bytes(w, h, mode, mipmaps);
			if (streaming_examples.size() < 5) {
				streaming_examples.push_back(path);
			}
		}

		if (longest > p_ctx.opts.max_texture_size && (size_limit == 0 || size_limit > p_ctx.opts.max_texture_size)) {
			const double scale = double(p_ctx.opts.max_texture_size) / longest;
			const int64_t now = estimate_gpu_bytes(w, h, mode, mipmaps);
			const int64_t then = estimate_gpu_bytes(int(w * scale), int(h * scale), mode, mipmaps);
			Fix fix;
			String note = TTR("If it is used in 2D, shrinking it also shrinks it on screen, so no automatic fix is offered.");
			if (in_3d) {
				fix.label = vformat(TTR("Limit the imported size to %d pixels"), p_ctx.opts.max_texture_size);
				fix.source_path = path;
				fix.key = "process/size_limit";
				fix.value = p_ctx.opts.max_texture_size;
				note = TTR("The source image is not changed, only what is imported from it.");
			}
			p_ctx.report("texture_too_large", SEVERITY_WARNING, category, path, -1,
					vformat(TTR("Texture is %d x %d pixels"), w, h),
					vformat(TTR("It takes about %s of graphics memory, and about %s at %d pixels, which is usually enough. Very large textures also load slowly and bloat the game download. %s"),
							ProjectCheckerUtil::human_size(now), ProjectCheckerUtil::human_size(then), p_ctx.opts.max_texture_size, note),
					now - then, fix);
		}

		if (in_3d && !mipmaps && p_ctx.textures_in_3d_with_mipmaps.has(path) && longest >= 64) {
			Fix fix;
			fix.label = TTR("Turn on mipmaps");
			fix.source_path = path;
			fix.key = "mipmaps/generate";
			fix.value = true;
			p_ctx.report("texture_no_mipmaps", SEVERITY_WARNING, category, path, -1,
					TTR("3D texture without mipmaps"),
					TTR("A 3D material uses this texture with a filter that expects mipmaps, but none are generated. Surfaces far from the camera shimmer and look noisy. Mipmaps add about a third to the memory, which a 3D texture should have anyway. Godot may fix this itself the first time the texture is shown in the 3D editor, but an exported game uses the file as it is imported now."),
					0, fix);
		}

		if (in_3d && (mode == 0 || mode == 1 || mode == 3) && longest >= 1024) {
			const int64_t now = estimate_gpu_bytes(w, h, mode, mipmaps);
			const int64_t then = estimate_gpu_bytes(w, h, 2, mipmaps);
			Fix fix;
			fix.label = TTR("Import as VRAM Compressed");
			fix.source_path = path;
			fix.key = "compress/mode";
			fix.value = 2;
			p_ctx.report("texture_uncompressed", SEVERITY_WARNING, category, path, -1,
					vformat(TTR("%d x %d texture in 3D is not compressed for the graphics card"), w, h),
					vformat(TTR("It takes about %s of graphics memory; VRAM Compressed takes about %s with little visible loss for most 3D textures. Check normal maps and sharp text after the change."),
							ProjectCheckerUtil::human_size(now), ProjectCheckerUtil::human_size(then)),
					now - then, fix);
		}
	}

	if (streaming_possible && streaming_count > 0 && streaming_bytes >= p_ctx.opts.streaming_hint_min_bytes) {
		String list;
		for (const String &example : streaming_examples) {
			list += "\n" + example;
		}
		if (streaming_count > streaming_examples.size()) {
			list += "\n" + vformat(TTR("... and %d more"), streaming_count - streaming_examples.size());
		}
		p_ctx.report("texture_streaming_candidates", SEVERITY_INFO, TTR("Textures"), "res://project.godot", -1,
				vformat(TTR("%d large 3D textures (about %s of graphics memory) could use texture streaming"), streaming_count, ProjectCheckerUtil::human_size(streaming_bytes)),
				TTR("Texture streaming keeps only the sharp levels of a texture that are seen up close, and loads the small ones first, so a big scene starts faster and needs less graphics memory. It works on textures imported as \"Texture2D Streamed\". Open Project > Tools > Convert 3D Textures to Streamed... : it lists these textures, says why it keeps back the ones it cannot convert (transparency, 2D use, ...), and can undo everything. Streaming is then switched on under Project Settings > Rendering > Textures > Streaming. Nothing is changed by this check.") + "\n" + list);
	}
}

static uint32_t _read_u32_le(const Vector<uint8_t> &p_buf, int p_at) {
	return uint32_t(p_buf[p_at]) | (uint32_t(p_buf[p_at + 1]) << 8) | (uint32_t(p_buf[p_at + 2]) << 16) | (uint32_t(p_buf[p_at + 3]) << 24);
}

static double _estimate_ogg_seconds(Ref<FileAccess> &f) {
	const int64_t length = f->get_length();
	// The sample rate is in the identification header, the first packet of the file.
	f->seek(0);
	const Vector<uint8_t> head = f->get_buffer(MIN(length, int64_t(512)));
	int rate = 0;
	for (int i = 0; i + 16 < head.size(); i++) {
		if (head[i] == 1 && head[i + 1] == 'v' && head[i + 2] == 'o' && head[i + 3] == 'r' && head[i + 4] == 'b' && head[i + 5] == 'i' && head[i + 6] == 's') {
			rate = int(_read_u32_le(head, i + 12));
			break;
		}
	}
	if (rate <= 0) {
		return -1;
	}
	// The length is the granule position (the sample count) of the last page.
	const int64_t tail_size = MIN(length, int64_t(65536));
	f->seek(length - tail_size);
	const Vector<uint8_t> tail = f->get_buffer(tail_size);
	for (int i = int(tail.size()) - 27; i >= 0; i--) {
		if (tail[i] == 'O' && tail[i + 1] == 'g' && tail[i + 2] == 'g' && tail[i + 3] == 'S') {
			int64_t granule = 0;
			for (int b = 7; b >= 0; b--) {
				granule = (granule << 8) | tail[i + 6 + b];
			}
			return granule > 0 ? double(granule) / rate : -1;
		}
	}
	return -1;
}

static double _estimate_mp3_seconds(Ref<FileAccess> &f) {
	static const int bitrates_v1[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
	static const int bitrates_v2[16] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0 };
	static const int rates_v1[4] = { 44100, 48000, 32000, 0 };
	const int64_t length = f->get_length();
	f->seek(0);
	const Vector<uint8_t> head = f->get_buffer(MIN(length, int64_t(16384)));
	int pos = 0;
	if (head.size() > 10 && head[0] == 'I' && head[1] == 'D' && head[2] == '3') {
		pos = 10 + ((head[6] & 0x7f) << 21 | (head[7] & 0x7f) << 14 | (head[8] & 0x7f) << 7 | (head[9] & 0x7f));
	}
	for (; pos + 4 < head.size(); pos++) {
		if (head[pos] != 0xFF || (head[pos + 1] & 0xE0) != 0xE0) {
			continue;
		}
		const int version = (head[pos + 1] >> 3) & 3; // 3 = MPEG 1, 2 = MPEG 2, 0 = MPEG 2.5.
		const int layer = (head[pos + 1] >> 1) & 3; // 1 = layer III.
		const int bitrate_index = head[pos + 2] >> 4;
		const int rate_index = (head[pos + 2] >> 2) & 3;
		if (version == 1 || layer != 1 || bitrate_index == 0 || bitrate_index == 15 || rate_index == 3) {
			continue;
		}
		const bool v1 = version == 3;
		const int rate = rates_v1[rate_index] >> (v1 ? 0 : (version == 2 ? 1 : 2));
		const int samples_per_frame = v1 ? 1152 : 576;
		// A Xing or Info header in the first frame holds the frame count.
		for (int i = pos + 4; i + 12 < head.size() && i < pos + 48; i++) {
			if ((head[i] == 'X' && head[i + 1] == 'i' && head[i + 2] == 'n' && head[i + 3] == 'g') || (head[i] == 'I' && head[i + 1] == 'n' && head[i + 2] == 'f' && head[i + 3] == 'o')) {
				if (head[i + 7] & 1) {
					const uint32_t frames = (uint32_t(head[i + 8]) << 24) | (uint32_t(head[i + 9]) << 16) | (uint32_t(head[i + 10]) << 8) | head[i + 11];
					return double(frames) * samples_per_frame / rate;
				}
			}
		}
		const int bitrate = (v1 ? bitrates_v1 : bitrates_v2)[bitrate_index] * 1000;
		return double(length - pos) * 8.0 / bitrate;
	}
	return -1;
}

double ProjectChecker::estimate_audio_seconds(const String &p_disk_path) {
	Ref<FileAccess> f = FileAccess::open(p_disk_path, FileAccess::READ);
	if (f.is_null() || f->get_length() < 64) {
		return -1;
	}
	const String ext = p_disk_path.get_extension().to_lower();
	if (ext == "ogg") {
		return _estimate_ogg_seconds(f);
	}
	if (ext == "mp3") {
		return _estimate_mp3_seconds(f);
	}
	return -1;
}

void ProjectChecker::_check_audio(Context &p_ctx) {
	if (p_ctx.enabled("audio_long_in_memory")) {
		for (const String &path : p_ctx.files) {
			const String ext = path.get_extension().to_lower();
			if (ext != "mp3" && ext != "ogg") {
				continue;
			}
			const Ref<ConfigFile> cf = _load_import(p_ctx, path, ext == "mp3" ? "mp3" : "oggvorbisstr");
			if (cf.is_null() || int(cf->get_value("params", "load_mode", 0)) != 0) {
				continue;
			}
			const double seconds = estimate_audio_seconds(p_ctx.disk(path));
			if (seconds < p_ctx.opts.long_audio_seconds) {
				continue;
			}
			const int total = int(seconds + 0.5);
			p_ctx.report("audio_long_in_memory", SEVERITY_INFO, TTR("Audio"), path, -1,
					vformat(TTR("Track of about %d min %02d s is imported In Memory"), total / 60, total % 60),
					TTR("The whole file stays in memory while the game runs (about its file size). Music, long speech and ambience can be played from disk instead: set \"Load Mode\" to \"Streamed From Disk\" in the import settings, which keeps only a small buffer in memory. Short sound effects should stay In Memory. This is a note only; nothing is changed automatically. Streaming does not apply to a project that exports an encrypted PCK, where the track is loaded into memory anyway."),
					MAX(int64_t(0), p_ctx.sizes[path] - 300 * 1024));
		}
	}
	for (const String &path : p_ctx.files) {
		if (path.get_extension().to_lower() != "wav" || p_ctx.sizes[path] < p_ctx.opts.large_wav_bytes) {
			continue;
		}
		const Ref<ConfigFile> cf = _load_import(p_ctx, path, "wav");
		if (cf.is_null() || int(cf->get_value("params", "compress/mode", 0)) != 0) {
			continue;
		}
		p_ctx.report("audio_wav_large", SEVERITY_WARNING, TTR("Audio"), path, -1,
				vformat(TTR("WAV file of %s is imported without compression"), ProjectCheckerUtil::human_size(p_ctx.sizes[path])),
				TTR("An uncompressed WAV is loaded into memory completely and ships at full size. Music and other long sounds are better as Ogg Vorbis (streamed, a tenth of the size); short effects can use the QOA or ADPCM option in the import settings. This is a quality decision, so no automatic fix is offered."),
				p_ctx.sizes[path] * 3 / 4);
	}
}

void ProjectChecker::_check_duplicates(Context &p_ctx) {
	if (!p_ctx.enabled("duplicate_file")) {
		return;
	}
	HashMap<int64_t, Vector<String>> by_size;
	for (const String &path : p_ctx.files) {
		const String ext = path.get_extension().to_lower();
		if (ext == "import" || ext == "uid" || path.begins_with("res://addons/")) {
			continue;
		}
		const int64_t size = p_ctx.sizes[path];
		if (size >= p_ctx.opts.min_duplicate_bytes) {
			by_size[size].push_back(path);
		}
	}
	Vector<Vector<String>> groups;
	for (const KeyValue<int64_t, Vector<String>> &kv : by_size) {
		if (kv.value.size() < 2) {
			continue;
		}
		HashMap<String, Vector<String>> by_hash;
		for (const String &path : kv.value) {
			by_hash[FileAccess::get_sha256(p_ctx.disk(path))].push_back(path);
		}
		for (const KeyValue<String, Vector<String>> &h : by_hash) {
			if (h.value.size() >= 2) {
				groups.push_back(h.value);
			}
		}
	}
	for (int i = 0; i < groups.size(); i++) {
		groups.write[i].sort();
	}
	struct GroupOrder {
		bool operator()(const Vector<String> &p_a, const Vector<String> &p_b) const { return p_a[0] < p_b[0]; }
	};
	groups.sort_custom<GroupOrder>();
	for (const Vector<String> &group : groups) {
		const int64_t size = p_ctx.sizes[group[0]];
		String list;
		for (int i = 0; i < group.size() && i < 6; i++) {
			list += "\n" + group[i];
		}
		if (group.size() > 6) {
			list += "\n" + vformat(TTR("... and %d more"), group.size() - 6);
		}
		p_ctx.report("duplicate_file", SEVERITY_INFO, TTR("Files"), group[0], -1,
				vformat(TTR("%d identical copies of a %s file"), group.size(), ProjectCheckerUtil::human_size(size)),
				TTR("These files have exactly the same content, so each copy is exported and loaded separately. Keep one and point everything at it. Nothing is merged automatically, because scenes and resources refer to the files by path.") + "\n" + list,
				size * (group.size() - 1));
	}
}

#endif // TOOLS_ENABLED
