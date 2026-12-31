/**************************************************************************/
/*  render_raytracing_shader_cache.cpp                                 */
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

#include "render_raytracing_shader_cache.h"

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "core/templates/hashfuncs.h"
#include "core/version.h"
#include "servers/rendering/renderer_rd/shader_rd.h"
#include "servers/rendering/shader_include_db.h"

namespace {

constexpr uint32_t CACHE_MAGIC = 0x43535452; // "RTSC"
constexpr uint32_t CACHE_FORMAT = 1;
constexpr uint32_t HEADER_SIZE = 16; // magic, format, payload size, payload hash.
constexpr int MAX_ENTRIES = 3000;
constexpr int PRUNE_TO = 2000;

Mutex cache_mutex;
String cache_dir; // Per engine build and device; empty = disabled.
bool cache_initialized = false;
uint32_t stat_spirv_hits = 0, stat_spirv_misses = 0, stat_binary_hits = 0, stat_binary_misses = 0;

String _sha256_hex(const uint8_t *p_data, size_t p_size) {
	unsigned char h[32];
	CryptoCore::sha256(p_data, p_size, h);
	return String::hex_encode_buffer(h, 32);
}

void _put_u32(uint8_t *r_dst, uint32_t p_value) {
	for (int i = 0; i < 4; i++) {
		r_dst[i] = (p_value >> (i * 8)) & 0xff;
	}
}

uint32_t _get_u32(const uint8_t *p_src) {
	return uint32_t(p_src[0]) | (uint32_t(p_src[1]) << 8) | (uint32_t(p_src[2]) << 16) | (uint32_t(p_src[3]) << 24);
}

// Called with cache_mutex held. Picks the per build folder, removes folders of other builds and prunes old entries.
void _init_cache_dir() {
	if (cache_initialized) {
		return;
	}
	cache_initialized = true;
	const String base = ShaderRD::get_shader_cache_user_dir();
	if (base.is_empty()) {
		return;
	}
	const String root = base.path_join("RaytracingShaders");
	// Engine build + device: SPIR-V depends on the engine (glslang, shader includes), binaries on the driver.
	const String ident = _sha256_hex((const uint8_t *)GODOT_VERSION_FULL_BUILD, strlen(GODOT_VERSION_FULL_BUILD)).substr(0, 8) + "_" +
			String(GODOT_VERSION_HASH).substr(0, 10) + "_" + _sha256_hex((const uint8_t *)RD::get_singleton()->get_device_pipeline_cache_uuid().utf8().get_data(), RD::get_singleton()->get_device_pipeline_cache_uuid().utf8().length()).substr(0, 8);
	if (DirAccess::make_dir_recursive_absolute(root.path_join(ident)) != OK) {
		return;
	}
	Ref<DirAccess> da = DirAccess::open(root);
	if (da.is_null()) {
		return;
	}
	// Folders of other builds or drivers are never read again.
	for (const String &d : da->get_directories()) {
		if (d != ident) {
			Ref<DirAccess> old = DirAccess::open(root.path_join(d));
			if (old.is_valid()) {
				old->erase_contents_recursive();
			}
			da->remove(d);
		}
	}
	cache_dir = root.path_join(ident);
	// Entries of changed shaders pile up inside one build: keep the newest ones.
	Ref<DirAccess> cur = DirAccess::open(cache_dir);
	if (cur.is_valid()) {
		Vector<String> files = cur->get_files();
		if (files.size() > MAX_ENTRIES) {
			Vector<Pair<uint64_t, String>> by_time;
			for (const String &f : files) {
				by_time.push_back(Pair<uint64_t, String>(FileAccess::get_modified_time(cache_dir.path_join(f)), f));
			}
			struct Cmp {
				bool operator()(const Pair<uint64_t, String> &p_a, const Pair<uint64_t, String> &p_b) const { return p_a.first > p_b.first; }
			};
			by_time.sort_custom<Cmp>();
			for (int i = PRUNE_TO; i < by_time.size(); i++) {
				cur->remove(by_time[i].second);
			}
		}
		for (const String &f : cur->get_files()) {
			if (f.ends_with(".tmp")) { // Left over from an interrupted write.
				cur->remove(f);
			}
		}
	}
}

String _entry_path(const String &p_prefix, const String &p_key) {
	MutexLock lock(cache_mutex);
	_init_cache_dir();
	if (cache_dir.is_empty()) {
		return String();
	}
	return cache_dir.path_join(p_prefix + "_" + p_key + ".bin");
}

bool _load(const String &p_path, Vector<uint8_t> &r_data) {
	if (p_path.is_empty() || !FileAccess::exists(p_path)) {
		return false;
	}
	Vector<uint8_t> file = FileAccess::get_file_as_bytes(p_path);
	if (file.size() < (int)HEADER_SIZE) {
		return false;
	}
	const uint8_t *p = file.ptr();
	if (_get_u32(p) != CACHE_MAGIC || _get_u32(p + 4) != CACHE_FORMAT) {
		return false;
	}
	const uint32_t size = _get_u32(p + 8);
	if (size == 0 || (uint64_t)size + HEADER_SIZE != (uint64_t)file.size()) {
		return false; // Truncated or padded.
	}
	if (hash_murmur3_buffer(p + HEADER_SIZE, size) != _get_u32(p + 12)) {
		return false; // Damaged.
	}
	r_data.resize(size);
	memcpy(r_data.ptrw(), p + HEADER_SIZE, size);
	return true;
}

void _store(const String &p_path, const Vector<uint8_t> &p_data) {
	if (p_path.is_empty() || p_data.is_empty()) {
		return;
	}
	const String tmp = p_path + "." + itos(OS::get_singleton()->get_process_id()) + "." + itos(Thread::get_caller_id()) + ".tmp";
	{
		Ref<FileAccess> f = FileAccess::open(tmp, FileAccess::WRITE);
		if (f.is_null()) {
			return;
		}
		uint8_t header[HEADER_SIZE];
		_put_u32(header, CACHE_MAGIC);
		_put_u32(header + 4, CACHE_FORMAT);
		_put_u32(header + 8, p_data.size());
		_put_u32(header + 12, hash_murmur3_buffer(p_data.ptr(), p_data.size()));
		f->store_buffer(header, HEADER_SIZE);
		f->store_buffer(p_data.ptr(), p_data.size());
		if (f->get_error() != OK) {
			f.unref();
			DirAccess::remove_absolute(tmp);
			return;
		}
	}
	if (DirAccess::rename_absolute(tmp, p_path) != OK) {
		DirAccess::remove_absolute(tmp);
	}
}

String _binary_key(const Vector<RD::ShaderStageSPIRVData> &p_stages, const String &p_name) {
	Vector<uint8_t> all;
	const CharString name = p_name.utf8();
	all.resize(name.length());
	memcpy(all.ptrw(), name.get_data(), name.length());
	for (const RD::ShaderStageSPIRVData &s : p_stages) {
		const String h = _sha256_hex(s.spirv.ptr(), s.spirv.size());
		const CharString c = (itos(s.shader_stage) + ":" + h + ";").utf8();
		const int at = all.size();
		all.resize(at + c.length());
		memcpy(all.ptrw() + at, c.get_data(), c.length());
		for (uint64_t d : s.dynamic_buffers) {
			const CharString dc = ("d" + itos(d)).utf8();
			const int at2 = all.size();
			all.resize(at2 + dc.length());
			memcpy(all.ptrw() + at2, dc.get_data(), dc.length());
		}
	}
	return _sha256_hex(all.ptr(), all.size());
}

} // namespace

Vector<uint8_t> RTShaderDiskCache::compile_spirv(RD::ShaderStage p_stage, const String &p_source, String *r_error) {
	// Includes are resolved here only for the key (the compiler resolves them again): a changed include file
	// changes the key, so a stale entry cannot be used.
	const CharString expanded = (itos(p_stage) + "\n" + ShaderIncludeDB::parse_include_files(p_source)).utf8();
	const String path = _entry_path("spv", _sha256_hex((const uint8_t *)expanded.get_data(), expanded.length()));
	Vector<uint8_t> out;
	if (_load(path, out)) {
		MutexLock lock(cache_mutex);
		stat_spirv_hits++;
		return out;
	}
	{
		MutexLock lock(cache_mutex);
		stat_spirv_misses++;
	}
	out = RD::get_singleton()->shader_compile_spirv_from_source(p_stage, p_source, RD::SHADER_LANGUAGE_GLSL, r_error);
	_store(path, out);
	return out;
}

Vector<uint8_t> RTShaderDiskCache::compile_binary(const Vector<RD::ShaderStageSPIRVData> &p_stages, const String &p_name, bool p_use_cache, bool &r_from_cache) {
	r_from_cache = false;
	String path;
	if (p_use_cache) {
		path = _entry_path("bin", _binary_key(p_stages, p_name));
		Vector<uint8_t> out;
		if (_load(path, out)) {
			MutexLock lock(cache_mutex);
			stat_binary_hits++;
			r_from_cache = true;
			return out;
		}
		MutexLock lock(cache_mutex);
		stat_binary_misses++;
	}
	Vector<uint8_t> out = RD::get_singleton()->shader_compile_binary_from_spirv(p_stages, p_name);
	if (p_use_cache) {
		_store(path, out);
	}
	return out;
}

void RTShaderDiskCache::forget_binary(const Vector<RD::ShaderStageSPIRVData> &p_stages, const String &p_name) {
	const String path = _entry_path("bin", _binary_key(p_stages, p_name));
	if (!path.is_empty()) {
		DirAccess::remove_absolute(path);
	}
}

void RTShaderDiskCache::get_stats(uint32_t &r_spirv_hits, uint32_t &r_spirv_misses, uint32_t &r_binary_hits, uint32_t &r_binary_misses) {
	MutexLock lock(cache_mutex);
	r_spirv_hits = stat_spirv_hits;
	r_spirv_misses = stat_spirv_misses;
	r_binary_hits = stat_binary_hits;
	r_binary_misses = stat_binary_misses;
}
