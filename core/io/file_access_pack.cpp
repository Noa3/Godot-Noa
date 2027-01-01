/**************************************************************************/
/*  file_access_pack.cpp                                                  */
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

#include "file_access_pack.h"

#include "core/io/compression.h"
#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_patched.h"
#include "core/io/marshalls.h"
#include "core/object/script_language.h"
#include "core/object/worker_thread_pool.h"
#include "core/os/mutex.h"
#include "core/os/os.h"
#include "core/version.h"

Error PackedData::add_pack(const String &p_path, bool p_replace_files, uint64_t p_offset, const Vector<uint8_t> &p_decryption_key) {
	for (int i = 0; i < sources.size(); i++) {
		if (sources[i]->try_open_pack(p_path, p_replace_files, p_offset, p_decryption_key)) {
			return OK;
		}
	}

	return ERR_FILE_UNRECOGNIZED;
}

void PackedData::add_path(const String &p_pkg_path, const String &p_path, uint64_t p_ofs, uint64_t p_size, const uint8_t *p_md5, PackSource *p_src, bool p_replace_files, bool p_encrypted, bool p_bundle, bool p_delta, const String &p_salt, bool p_compressed) {
	String simplified_path = p_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());

	bool exists = files.has(pmd5);

	PackedFile pf;
	pf.encrypted = p_encrypted;
	pf.bundle = p_bundle;
	pf.delta = p_delta;
	pf.compressed = p_compressed;
	pf.pack = p_pkg_path;
	pf.salt = p_salt;
	pf.offset = p_ofs;
	pf.size = p_size;
	for (int i = 0; i < 16; i++) {
		pf.md5[i] = p_md5[i];
	}
	pf.src = p_src;

	if (p_delta) {
		delta_patches[pmd5].push_back(pf);
	} else if (!exists || p_replace_files) {
		files[pmd5] = pf;
		delta_patches[pmd5].clear();
	}

	if (!exists) {
		// Search for directory.
		PackedDir *cd = root;

		if (simplified_path.contains_char('/')) { // In a subdirectory.
			Vector<String> ds = simplified_path.get_base_dir().split("/");

			for (int j = 0; j < ds.size(); j++) {
				if (!cd->subdirs.has(ds[j])) {
					PackedDir *pd = memnew(PackedDir);
					pd->name = ds[j];
					pd->parent = cd;
					cd->subdirs[pd->name] = pd;
					cd = pd;
				} else {
					cd = cd->subdirs[ds[j]];
				}
			}
		}
		String filename = simplified_path.get_file();
		// Don't add as a file if the path points to a directory.
		if (!filename.is_empty()) {
			cd->files.insert(filename);
		}
	}
}

void PackedData::remove_path(const String &p_path) {
	String simplified_path = p_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	if (!files.has(pmd5)) {
		return;
	}

	// Search for directory.
	PackedDir *cd = root;

	if (simplified_path.contains_char('/')) { // In a subdirectory.
		Vector<String> ds = simplified_path.get_base_dir().split("/");

		for (int j = 0; j < ds.size(); j++) {
			if (!cd->subdirs.has(ds[j])) {
				return; // Subdirectory does not exist, do not bother creating.
			} else {
				cd = cd->subdirs[ds[j]];
			}
		}
	}

	cd->files.erase(simplified_path.get_file());

	files.erase(pmd5);
}

void PackedData::add_pack_source(PackSource *p_source) {
	if (p_source != nullptr) {
		sources.push_back(p_source);
	}
}

uint8_t *PackedData::get_file_hash(const String &p_path) {
	String simplified_path = p_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, PackedFile, PathMD5>::Iterator E = files.find(pmd5);
	if (!E) {
		return nullptr;
	}

	return E->value.md5;
}

Vector<PackedData::PackedFile> PackedData::get_delta_patches(const String &p_path) const {
	String simplified_path = p_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, Vector<PackedFile>, PathMD5>::ConstIterator E = delta_patches.find(pmd5);
	if (!E) {
		return Vector<PackedFile>();
	}

	return E->value;
}

bool PackedData::has_delta_patches(const String &p_path) const {
	String simplified_path = p_path.simplify_path().trim_prefix("res://");
	PathMD5 pmd5(simplified_path.md5_buffer());
	HashMap<PathMD5, Vector<PackedFile>, PathMD5>::ConstIterator E = delta_patches.find(pmd5);
	if (!E) {
		return false;
	}

	return !E->value.is_empty();
}

HashSet<String> PackedData::get_file_paths() const {
	HashSet<String> file_paths;
	_get_file_paths(root, root->name, file_paths);
	return file_paths;
}

void PackedData::_get_file_paths(PackedDir *p_dir, const String &p_parent_dir, HashSet<String> &r_paths) const {
	for (const String &E : p_dir->files) {
		r_paths.insert(p_parent_dir.path_join(E));
	}

	for (const KeyValue<String, PackedDir *> &E : p_dir->subdirs) {
		_get_file_paths(E.value, p_parent_dir.path_join(E.key), r_paths);
	}
}

void PackedData::clear() {
	files.clear();
	delta_patches.clear();
	_free_packed_dirs(root);
	root = memnew(PackedDir);
}

PackedData::PackedData() {
	singleton = this;
	root = memnew(PackedDir);

	add_pack_source(memnew(PackedSourcePCK));
}

void PackedData::_free_packed_dirs(PackedDir *p_dir) {
	for (const KeyValue<String, PackedDir *> &E : p_dir->subdirs) {
		_free_packed_dirs(E.value);
	}
	memdelete(p_dir);
}

PackedData::~PackedData() {
	if (singleton == this) {
		singleton = nullptr;
	}

	for (int i = 0; i < sources.size(); i++) {
		memdelete(sources[i]);
	}
	_free_packed_dirs(root);
}

//////////////////////////////////////////////////////////////////

bool PackedSourcePCK::try_open_pack(const String &p_path, bool p_replace_files, uint64_t p_offset, const Vector<uint8_t> &p_decryption_key) {
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		return false;
	}

	bool pck_header_found = false;

	// Search for the header at the start offset - standalone PCK file.
	f->seek(p_offset);
	uint32_t magic = f->get_32();
	if (magic == PACK_HEADER_MAGIC) {
		pck_header_found = true;
	}

	// Search for the header in the executable "pck" section - self contained executable.
	if (!pck_header_found) {
		// Loading with offset feature not supported for self contained exe files.
		if (p_offset != 0) {
			ERR_FAIL_V_MSG(false, "Loading self-contained executable with offset not supported.");
		}

		int64_t pck_off = OS::get_singleton()->get_embedded_pck_offset();
		if (pck_off != 0) {
			// Search for the header, in case PCK start and section have different alignment.
			for (int i = 0; i < 8; i++) {
				f->seek(pck_off);
				magic = f->get_32();
				if (magic == PACK_HEADER_MAGIC) {
#ifdef DEBUG_ENABLED
					print_verbose("PCK header found in executable pck section, loading from offset 0x" + String::num_int64(pck_off - 4, 16));
#endif
					pck_header_found = true;
					break;
				}
				pck_off++;
			}
		}
	}

	// Search for the header at the end of file - self contained executable.
	if (!pck_header_found) {
		// Loading with offset feature not supported for self contained exe files.
		if (p_offset != 0) {
			ERR_FAIL_V_MSG(false, "Loading self-contained executable with offset not supported.");
		}

		f->seek_end();
		f->seek(f->get_position() - 4);
		magic = f->get_32();

		if (magic == PACK_HEADER_MAGIC) {
			f->seek(f->get_position() - 12);
			uint64_t ds = f->get_64();
			f->seek(f->get_position() - ds - 8);
			magic = f->get_32();
			if (magic == PACK_HEADER_MAGIC) {
#ifdef DEBUG_ENABLED
				print_verbose("PCK header found at the end of executable, loading from offset 0x" + String::num_int64(f->get_position() - 4, 16));
#endif
				pck_header_found = true;
			}
		}
	}

	if (!pck_header_found) {
		return false;
	}

	int64_t pck_start_pos = f->get_position() - 4;

	// Read header.
	uint32_t version = f->get_32();
	uint32_t ver_major = f->get_32();
	uint32_t ver_minor = f->get_32();
	uint32_t ver_patch = f->get_32(); // Not used for validation.

	ERR_FAIL_COND_V_MSG(version != PACK_FORMAT_VERSION_V5 && version != PACK_FORMAT_VERSION_V4 && version != PACK_FORMAT_VERSION_V3 && version != PACK_FORMAT_VERSION_V2, false, vformat("Pack version unsupported: %d.", version));
	ERR_FAIL_COND_V_MSG(ver_major > GODOT_VERSION_MAJOR || (ver_major == GODOT_VERSION_MAJOR && ver_minor > GODOT_VERSION_MINOR), false, vformat("Pack created with a newer version of the engine: %d.%d.%d.", ver_major, ver_minor, ver_patch));

	uint32_t pack_flags = f->get_32();
	// Version 5 is the layout of version 4 with compressed files; treat it as 4 from here on.
	if (version == PACK_FORMAT_VERSION_V5) {
		ERR_FAIL_COND_V_MSG(!(pack_flags & PACK_COMPRESSED_FILES), false, "Pack version 5 without compressed-files flag is unsupported.");
		version = PACK_FORMAT_VERSION_V4;
	}
	bool enc_directory = (pack_flags & PACK_DIR_ENCRYPTED);
	bool rel_filebase = (pack_flags & PACK_REL_FILEBASE); // Note: Always enabled for V3.
	bool sparse_bundle = (pack_flags & PACK_SPARSE_BUNDLE);
	String salt;

	uint64_t file_base = f->get_64();
	if ((version == PACK_FORMAT_VERSION_V4) || (version == PACK_FORMAT_VERSION_V3) || (version == PACK_FORMAT_VERSION_V2 && rel_filebase)) {
		file_base += pck_start_pos;
	}

	if (version == PACK_FORMAT_VERSION_V3 || version == PACK_FORMAT_VERSION_V4) {
		// V3/V4: Read directory offset and skip reserved part of the header.
		uint64_t dir_offset = f->get_64() + pck_start_pos;
		if (sparse_bundle && enc_directory && version == PACK_FORMAT_VERSION_V4) {
			// V4: Read encrypted directory salt.
			Vector<uint8_t> salt_data = f->get_buffer(32);
			salt.append_latin1(Span((const char *)salt_data.ptr(), salt_data.size()));
		}
		f->seek(dir_offset);
	} else if (version == PACK_FORMAT_VERSION_V2) {
		// V2: Directory directly after the header.
		for (int i = 0; i < 16; i++) {
			f->get_32(); // Reserved.
		}
	}

	// Read directory.
	int file_count = f->get_32();
	if (enc_directory) {
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		ERR_FAIL_COND_V_MSG(fae.is_null(), false, "Can't open encrypted pack directory.");

		Vector<uint8_t> key;
#ifdef TOOLS_ENABLED
		if (!p_decryption_key.is_empty()) {
			ERR_FAIL_COND_V_MSG(p_decryption_key.size() != 32, false, "Decryption key must be 256-bit.");
			constexpr uint8_t empty_key[32] = {};
			if (memcmp(script_encryption_key, empty_key, sizeof(empty_key)) == 0) {
				key = p_decryption_key;
			}
		} else
#endif
		{
			key.resize(32);
			memcpy(key.ptrw(), script_encryption_key, 32);
		}

		Error err = fae->open_and_parse(f, key, FileAccessEncrypted::MODE_READ, false);
		ERR_FAIL_COND_V_MSG(err, false, "Can't open encrypted pack directory.");
		f = fae;
	}

	for (int i = 0; i < file_count; i++) {
		uint32_t sl = f->get_32();
		CharString cs;
		cs.resize_uninitialized(sl + 1);
		f->get_buffer((uint8_t *)cs.ptr(), sl);
		cs[sl] = 0;

		String path = String::utf8(cs.ptr(), sl);
		uint64_t ofs = f->get_64();
		uint64_t size = f->get_64();
		uint8_t md5[16];
		f->get_buffer(md5, 16);
		uint32_t flags = f->get_32();

		if (flags & PACK_FILE_REMOVAL) { // The file was removed.
			PackedData::get_singleton()->remove_path(path);
		} else {
			PackedData::get_singleton()->add_path(p_path, path, file_base + ofs, size, md5, this, p_replace_files, (flags & PACK_FILE_ENCRYPTED), sparse_bundle, (flags & PACK_FILE_DELTA), salt, (flags & PACK_FILE_COMPRESSED));
		}
	}

	return true;
}

Ref<FileAccess> PackedSourcePCK::get_file(const String &p_path, PackedData::PackedFile *p_file, const Vector<uint8_t> &p_decryption_key) {
	Ref<FileAccess> file(memnew(FileAccessPack(p_path, *p_file, p_decryption_key)));

	if (PackedData::get_singleton()->has_delta_patches(p_path)) {
		Ref<FileAccessPatched> file_patched;
		file_patched.instantiate();
		Error err = file_patched->open_custom(file);
		ERR_FAIL_COND_V(err != OK, Ref<FileAccess>());
		file = file_patched;
	}

	return file;
}

//////////////////////////////////////////////////////////////////

bool PackedSourceDirectory::try_open_pack(const String &p_path, bool p_replace_files, uint64_t p_offset, const Vector<uint8_t> &p_decryption_key) {
	// Load with offset feature only supported for PCK files.
	ERR_FAIL_COND_V_MSG(p_offset != 0, false, "Invalid PCK data. Note that loading files with a non-zero offset isn't supported with directories.");

	if (p_path != "res://") {
		return false;
	}
	add_directory(p_path, p_replace_files);
	return true;
}

Ref<FileAccess> PackedSourceDirectory::get_file(const String &p_path, PackedData::PackedFile *p_file, const Vector<uint8_t> &p_decryption_key) {
	Ref<FileAccess> ret = FileAccess::create_for_path(p_path);
	ret->reopen(p_path, FileAccess::READ);
	return ret;
}

void PackedSourceDirectory::add_directory(const String &p_path, bool p_replace_files) {
	Ref<DirAccess> da = DirAccess::open(p_path);
	if (da.is_null()) {
		return;
	}
	da->set_include_hidden(true);

	for (const String &file_name : da->get_files()) {
		String file_path = p_path.path_join(file_name);
		uint8_t md5[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		PackedData::get_singleton()->add_path(p_path, file_path, 0, 0, md5, this, p_replace_files, false, false, false);
	}

	for (const String &sub_dir_name : da->get_directories()) {
		String sub_dir_path = p_path.path_join(sub_dir_name);
		add_directory(sub_dir_path, p_replace_files);
	}
}

//////////////////////////////////////////////////////////////////

Error FileAccessPack::open_internal(const String &p_path, int p_mode_flags) {
	ERR_PRINT("Can't open pack-referenced file.");
	return ERR_UNAVAILABLE;
}

bool FileAccessPack::is_open() const {
	if (in_memory) {
		return true;
	}
	if (f.is_valid()) {
		return f->is_open();
	} else {
		return false;
	}
}

void FileAccessPack::seek(uint64_t p_position) {
	ERR_FAIL_COND_MSG(f.is_null() && !in_memory, "File must be opened before use.");

	if (p_position > pf.size) {
		eof = true;
	} else {
		eof = false;
	}

	if (!in_memory && !chunked) {
		f->seek(off + p_position);
	}
	pos = p_position;
}

void FileAccessPack::seek_end(int64_t p_position) {
	seek(pf.size + p_position);
}

uint64_t FileAccessPack::get_position() const {
	return pos;
}

uint64_t FileAccessPack::get_length() const {
	return pf.size;
}

bool FileAccessPack::eof_reached() const {
	return eof;
}

uint64_t FileAccessPack::get_buffer(uint8_t *p_dst, uint64_t p_length) const {
	ERR_FAIL_COND_V_MSG(f.is_null() && !in_memory, -1, "File must be opened before use.");
	ERR_FAIL_COND_V(!p_dst && p_length > 0, -1);

	if (eof) {
		return 0;
	}

	int64_t to_read = p_length;
	if (to_read + pos > pf.size) {
		eof = true;
		to_read = (int64_t)pf.size - (int64_t)pos;
	}

	pos += to_read;

	if (to_read <= 0) {
		return 0;
	}
	if (in_memory) {
		memcpy(p_dst, unpacked.ptr() + (pos - to_read), to_read);
		return to_read;
	}
	if (chunked) {
		if (!_read_chunked(p_dst, pos - to_read, to_read)) {
			eof = true;
			return 0;
		}
		return to_read;
	}
	f->get_buffer(p_dst, to_read);

	return to_read;
}

void FileAccessPack::set_big_endian(bool p_big_endian) {
	ERR_FAIL_COND_MSG(f.is_null() && !in_memory, "File must be opened before use.");

	FileAccess::set_big_endian(p_big_endian);
	if (f.is_valid()) {
		f->set_big_endian(p_big_endian);
	}
}

Error FileAccessPack::get_error() const {
	if (eof) {
		return ERR_FILE_EOF;
	}
	return OK;
}

void FileAccessPack::flush() {
	ERR_FAIL();
}

bool FileAccessPack::store_buffer(const uint8_t *p_src, uint64_t p_length) {
	ERR_FAIL_V(false);
}

bool FileAccessPack::file_exists(const String &p_name) {
	return false;
}

void FileAccessPack::close() {
	f = Ref<FileAccess>();
	unpacked.clear();
	chunk_cache.clear();
	chunk_kind.clear();
	cached_chunk = -1;
	chunked = false;
	in_memory = false;
}

struct PackChunkJob {
	const uint8_t *src = nullptr;
	uint32_t src_size = 0;
	uint8_t *dst = nullptr;
	uint32_t dst_size = 0;
	uint8_t kind = 0; // Transform of the chunk (method 4), 0 = plain Zstandard.
	uint32_t blocks = 0;
	bool ok = false;
};

FileAccessPack::TextureTransform FileAccessPack::texture_transform;

// Unpacks one chunk (Zstandard, or a transformed chunk of whole blocks) into exactly p_dst_size bytes.
static bool _unpack_chunk(uint8_t p_kind, const uint8_t *p_src, uint32_t p_src_size, uint8_t *p_dst, uint32_t p_dst_size) {
	if (p_kind == 0) {
		return Compression::decompress(p_dst, p_dst_size, p_src, p_src_size, Compression::MODE_ZSTD) == (int64_t)p_dst_size;
	}
	const FileAccessPack::TextureTransform &t = FileAccessPack::texture_transform;
	if (!t.block_bytes || !t.decode) {
		return false;
	}
	const uint32_t bb = t.block_bytes(p_kind);
	if (bb == 0 || p_dst_size % bb != 0) {
		return false;
	}
	return t.decode(p_kind, p_src, p_src_size, p_dst_size / bb, p_dst);
}

static void _unpack_chunk_job(void *p_userdata, uint32_t p_index) {
	PackChunkJob &job = ((PackChunkJob *)p_userdata)[p_index];
	job.ok = _unpack_chunk(job.kind, job.src, job.src_size, job.dst, job.dst_size);
}

static void _run_chunk_jobs(Vector<PackChunkJob> &p_jobs) {
	WorkerThreadPool *pool = WorkerThreadPool::get_singleton();
	if (p_jobs.size() > 1 && pool && pool->get_thread_count() > 1) {
		WorkerThreadPool::GroupID group = pool->add_native_group_task(&_unpack_chunk_job, p_jobs.ptrw(), p_jobs.size(), -1, true, "GodotN: unpack pack file");
		pool->wait_for_group_task_completion(group);
	} else {
		for (int i = 0; i < p_jobs.size(); i++) {
			_unpack_chunk_job(p_jobs.ptrw(), i);
		}
	}
}

// The last few unpacked blocks of method 5. A block is found again by the pack, its position and a hash of its
// packed bytes (so a pack that was replaced on disk never serves old data).
namespace {
struct SharedBlockCacheEntry {
	String pack;
	uint64_t position = 0;
	uint32_t hash = 0;
	uint64_t stamp = 0;
	Vector<uint8_t> data;
};
constexpr int SHARED_BLOCK_CACHE_SIZE = 8;
constexpr uint32_t SHARED_BLOCK_CACHE_MAX_BYTES = 1024 * 1024;
Mutex shared_block_cache_mutex;
SharedBlockCacheEntry shared_block_cache[SHARED_BLOCK_CACHE_SIZE];
uint64_t shared_block_cache_clock = 0;
} // namespace

// Method 5: this file is a piece of a block that several small files share. The body after the 16 byte header is the
// reference (distance to the block record, unpacked and packed size of the block, start of the file in the block).
String FileAccessPack::_open_shared_block(uint64_t p_packed_size) {
	if (p_packed_size != PACK_BLOCK_REF_SIZE) {
		return "the shared block reference is damaged.";
	}
	if (pf.bundle) {
		return "shared blocks are not supported in sparse packs.";
	}
	uint8_t ref[PACK_BLOCK_REF_SIZE];
	if (f->get_buffer(ref, PACK_BLOCK_REF_SIZE) != PACK_BLOCK_REF_SIZE) {
		return "can't read the shared block reference.";
	}
	const int64_t distance = (int64_t)decode_uint64(ref);
	const uint32_t block_unpacked = decode_uint32(ref + 8);
	const uint32_t block_packed = decode_uint32(ref + 12);
	const uint32_t start = decode_uint32(ref + 16);
	if (block_unpacked == 0 || block_unpacked > PACK_BLOCK_MAX_UNPACKED || block_packed == 0 || block_packed > PACK_BLOCK_MAX_UNPACKED + 1024 * 1024 || (uint64_t)start + pf.size > block_unpacked) {
		return "the shared block reference is damaged.";
	}
	if ((distance < 0 && (uint64_t)(-distance) > pf.offset) || (uint64_t)(distance < 0 ? 0 : distance) > (1ULL << 50)) {
		return "the shared block reference points outside the pack.";
	}
	const uint64_t block_position = distance < 0 ? pf.offset - (uint64_t)(-distance) : pf.offset + (uint64_t)distance;

	// Open the block record the way this file was opened (same pack, same key).
	Error err = OK;
	Ref<FileAccess> bf = FileAccess::open(pf.pack, FileAccess::READ, &err);
	if (err != OK) {
		return "can't open the pack to read the shared block.";
	}
	bf->seek(block_position);
	if (pf.encrypted) {
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		if (fae->open_and_parse(bf, block_key, FileAccessEncrypted::MODE_READ, false) != OK) {
			return "can't open the encrypted shared block.";
		}
		bf = fae;
	}
	uint8_t head[12];
	if (bf->get_buffer(head, 12) != 12 || decode_uint32(head) != PACK_BLOCK_MAGIC || decode_uint32(head + 4) != block_unpacked || decode_uint32(head + 8) != block_packed) {
		return "the shared block is damaged.";
	}
	if (bf->get_position() + block_packed > bf->get_length()) {
		return "the shared block is cut off.";
	}
	Vector<uint8_t> packed;
	packed.resize_uninitialized(block_packed);
	if (bf->get_buffer(packed.ptrw(), block_packed) != block_packed) {
		return "can't read the shared block.";
	}
	const uint32_t hash = hash_murmur3_buffer(packed.ptr(), block_packed);

	unpacked.resize_uninitialized(pf.size);
	{
		MutexLock lock(shared_block_cache_mutex);
		for (int i = 0; i < SHARED_BLOCK_CACHE_SIZE; i++) {
			SharedBlockCacheEntry &e = shared_block_cache[i];
			if (e.data.size() == (int64_t)block_unpacked && e.position == block_position && e.hash == hash && e.pack == pf.pack) {
				e.stamp = ++shared_block_cache_clock;
				if (pf.size) {
					memcpy(unpacked.ptrw(), e.data.ptr() + start, pf.size);
				}
				in_memory = true;
				return String();
			}
		}
	}
	Vector<uint8_t> block;
	block.resize_uninitialized(block_unpacked);
	if (Compression::decompress(block.ptrw(), block_unpacked, packed.ptr(), block_packed, Compression::MODE_ZSTD) != (int64_t)block_unpacked) {
		return "can't unpack the shared block.";
	}
	if (pf.size) {
		memcpy(unpacked.ptrw(), block.ptr() + start, pf.size);
	}
	if (block_unpacked <= SHARED_BLOCK_CACHE_MAX_BYTES) {
		MutexLock lock(shared_block_cache_mutex);
		int slot = 0;
		for (int i = 0; i < SHARED_BLOCK_CACHE_SIZE; i++) {
			if (shared_block_cache[i].stamp < shared_block_cache[slot].stamp) {
				slot = i;
			}
		}
		SharedBlockCacheEntry &e = shared_block_cache[slot];
		e.pack = pf.pack;
		e.position = block_position;
		e.hash = hash;
		e.stamp = ++shared_block_cache_clock;
		e.data = block;
	}
	in_memory = true;
	return String();
}

// Reads the header of a compressed file (magic, method, size of what follows). Method 1 is unpacked right away into
// unpacked; method 2 reads the chunk table and leaves the chunks for _read_chunked().
String FileAccessPack::_open_compressed() {
	uint8_t header[PACK_COMPRESSED_HEADER_SIZE];
	if (f->get_buffer(header, PACK_COMPRESSED_HEADER_SIZE) != PACK_COMPRESSED_HEADER_SIZE) {
		return "can't read the compressed data.";
	}
	const uint32_t magic = decode_uint32(header);
	const uint32_t method = decode_uint32(header + 4);
	const uint64_t packed_size = decode_uint64(header + 8);
	if (magic != PACK_COMPRESSED_MAGIC) {
		return "the compressed data is damaged.";
	}
	if (method != PACK_COMPRESSED_METHOD_ZSTD && method != PACK_COMPRESSED_METHOD_ZSTD_CHUNKED && method != PACK_COMPRESSED_METHOD_ZSTD_CHUNKS && method != PACK_COMPRESSED_METHOD_ZSTD_CHUNKS_TRANSFORMED && method != PACK_COMPRESSED_METHOD_SHARED_BLOCK) {
		return vformat("it was compressed with method %d, which this build does not know (made by a newer GodotN?).", (int)method);
	}
	if (pf.size > UINT32_MAX || packed_size > UINT32_MAX) {
		return "the file is too large.";
	}

	if (method == PACK_COMPRESSED_METHOD_SHARED_BLOCK) {
		return _open_shared_block(packed_size);
	}

	if (method == PACK_COMPRESSED_METHOD_ZSTD) {
		if (pf.size > INT32_MAX || packed_size > INT32_MAX) {
			return "the file is too large.";
		}
		Vector<uint8_t> packed;
		packed.resize(packed_size);
		if (f->get_buffer(packed.ptrw(), packed_size) != packed_size) {
			return "can't read the compressed data.";
		}
		unpacked.resize_uninitialized(pf.size);
		const int64_t got = Compression::decompress(unpacked.ptrw(), pf.size, packed.ptr(), packed_size, Compression::MODE_ZSTD);
		if (got != (int64_t)pf.size) {
			return "can't unpack the data.";
		}
		in_memory = true;
		return String();
	}

	if (method == PACK_COMPRESSED_METHOD_ZSTD_CHUNKS || method == PACK_COMPRESSED_METHOD_ZSTD_CHUNKS_TRANSFORMED) {
		// Chunks of different sizes: count, then (unpacked size, packed size) of each chunk. Method 4 keeps the transform of
		// the chunk in the top bits of the unpacked size.
		const bool transformed = method == PACK_COMPRESSED_METHOD_ZSTD_CHUNKS_TRANSFORMED;
		uint8_t count_buf[4];
		if (packed_size < 4 || f->get_buffer(count_buf, 4) != 4) {
			return "can't read the chunk table.";
		}
		const uint32_t count = decode_uint32(count_buf);
		if (count == 0 || count > pf.size || packed_size < 4 + (uint64_t)count * 8) {
			return "the chunk table is damaged.";
		}
		Vector<uint8_t> table;
		table.resize((int64_t)count * 8);
		if (f->get_buffer(table.ptrw(), table.size()) != (uint64_t)table.size()) {
			return "can't read the chunk table.";
		}
		chunk_packed.resize(count);
		chunk_offset.resize(count);
		chunk_start.resize(count);
		chunk_length.resize(count);
		chunk_kind.clear();
		if (transformed) {
			chunk_kind.resize(count);
		}
		uint64_t packed_total = 0, unpacked_total = 0;
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t entry = decode_uint32(table.ptr() + i * 8);
			const uint32_t len = transformed ? (entry & PACK_CHUNK_LENGTH_MASK) : entry;
			const uint32_t packed = decode_uint32(table.ptr() + i * 8 + 4);
			if (len == 0 || len > 64 * 1024 * 1024) {
				return "the chunk table is damaged.";
			}
			if (transformed) {
				const uint8_t kind = uint8_t(entry >> PACK_CHUNK_KIND_SHIFT);
				if (kind != 0) {
					const TextureTransform &t = texture_transform;
					const uint32_t bb = (t.block_bytes && t.decode) ? t.block_bytes(kind) : 0;
					if (bb == 0) {
						return "this file was packed with a texture transform that this build does not contain (it needs a GodotN build with the texture_transform module, and for BC7 textures one built with noa_texture_transform_bc7=yes).";
					}
					if (len % bb != 0) {
						return "the chunk table is damaged.";
					}
				}
				chunk_kind.write[i] = kind;
			}
			chunk_length.write[i] = len;
			chunk_start.write[i] = unpacked_total;
			chunk_packed.write[i] = packed;
			chunk_offset.write[i] = packed_total;
			unpacked_total += len;
			packed_total += packed;
		}
		if (unpacked_total != pf.size || packed_total + 4 + (uint64_t)count * 8 != packed_size) {
			return "the chunk table does not match the data.";
		}
		if (f->get_position() + packed_total > f->get_length()) {
			return "the compressed data is cut off.";
		}
		chunk_data_base = f->get_position();
		chunked = true;
		return String();
	}

	// Chunked: chunk size, chunk count, packed size of each chunk.
	uint8_t table_head[8];
	if (packed_size < 8 || f->get_buffer(table_head, 8) != 8) {
		return "can't read the chunk table.";
	}
	chunk_size = decode_uint32(table_head);
	const uint32_t count = decode_uint32(table_head + 4);
	if (chunk_size == 0 || chunk_size > 64 * 1024 * 1024 || count == 0 || (uint64_t)count != (pf.size + chunk_size - 1) / chunk_size || packed_size < 8 + (uint64_t)count * 4) {
		return "the chunk table is damaged.";
	}
	chunk_packed.resize(count);
	chunk_offset.resize(count);
	chunk_start.resize(count);
	chunk_length.resize(count);
	Vector<uint8_t> sizes;
	sizes.resize((int64_t)count * 4);
	if (f->get_buffer(sizes.ptrw(), sizes.size()) != (uint64_t)sizes.size()) {
		return "can't read the chunk table.";
	}
	uint64_t total = 0;
	for (uint32_t i = 0; i < count; i++) {
		chunk_packed.write[i] = decode_uint32(sizes.ptr() + i * 4);
		chunk_offset.write[i] = total;
		chunk_start.write[i] = (uint64_t)i * chunk_size;
		chunk_length.write[i] = (i == count - 1) ? uint32_t(pf.size - (uint64_t)i * chunk_size) : chunk_size;
		total += chunk_packed[i];
	}
	if (total + 8 + (uint64_t)count * 4 != packed_size) {
		return "the chunk table does not match the data.";
	}
	chunk_data_base = f->get_position();
	chunked = true;
	return String();
}

// Unpacks the bytes [p_start, p_start + p_length) of a chunked file into p_dst. Chunks that are read completely are
// unpacked straight into p_dst, several at a time; chunks at the edges go through a one-chunk cache.
bool FileAccessPack::_read_chunked(uint8_t *p_dst, uint64_t p_start, uint64_t p_length) const {
	const uint64_t end = p_start + p_length;
	// Chunks are sorted by their start: find the chunk that holds a given byte.
	auto chunk_of = [&](uint64_t p_pos) {
		uint64_t lo = 0, hi = chunk_start.size() - 1;
		while (lo < hi) {
			const uint64_t mid = (lo + hi + 1) / 2;
			if (chunk_start[mid] <= p_pos) {
				lo = mid;
			} else {
				hi = mid - 1;
			}
		}
		return lo;
	};
	const uint64_t first = chunk_of(p_start);
	const uint64_t last = chunk_of(end - 1);

	Vector<PackChunkJob> jobs;
	Vector<uint8_t> packed; // The packed bytes of every chunk that is unpacked into p_dst, one after the other.
	{
		uint64_t packed_total = 0;
		for (uint64_t c = first; c <= last; c++) {
			const uint64_t cstart = chunk_start[c];
			const uint64_t chunk_len = chunk_length[c];
			if (p_start <= cstart && end >= cstart + chunk_len) {
				packed_total += chunk_packed[c];
			}
		}
		packed.resize_uninitialized(packed_total);
	}
	uint64_t packed_pos = 0;
	for (uint64_t c = first; c <= last; c++) {
		const uint64_t cstart = chunk_start[c];
		const uint64_t chunk_len = chunk_length[c];
		if (p_start <= cstart && end >= cstart + chunk_len) {
			f->seek(chunk_data_base + chunk_offset[c]);
			if (f->get_buffer(packed.ptrw() + packed_pos, chunk_packed[c]) != chunk_packed[c]) {
				ERR_PRINT(vformat("Can't read compressed pack-referenced file \"%s\" from pack \"%s\".", path, pf.pack));
				return false;
			}
			PackChunkJob job;
			job.src = packed.ptr() + packed_pos;
			job.src_size = chunk_packed[c];
			job.dst = p_dst + (cstart - p_start);
			job.dst_size = chunk_len;
			if (!chunk_kind.is_empty()) {
				job.kind = chunk_kind[c];
			}
			jobs.push_back(job);
			packed_pos += chunk_packed[c];
		}
	}
	_run_chunk_jobs(jobs);
	for (const PackChunkJob &job : jobs) {
		if (!job.ok) {
			ERR_PRINT(vformat("Can't unpack pack-referenced file \"%s\" from pack \"%s\".", path, pf.pack));
			return false;
		}
	}

	// The chunks at the start and end that are only partly read.
	for (uint64_t c = first; c <= last; c++) {
		const uint64_t cstart = chunk_start[c];
		const uint64_t chunk_len = chunk_length[c];
		if (p_start <= cstart && end >= cstart + chunk_len) {
			continue;
		}
		if ((int64_t)c != cached_chunk) {
			Vector<uint8_t> one;
			one.resize_uninitialized(chunk_packed[c]);
			f->seek(chunk_data_base + chunk_offset[c]);
			if (f->get_buffer(one.ptrw(), chunk_packed[c]) != chunk_packed[c]) {
				ERR_PRINT(vformat("Can't read compressed pack-referenced file \"%s\" from pack \"%s\".", path, pf.pack));
				return false;
			}
			chunk_cache.resize_uninitialized(chunk_len);
			cached_chunk = -1;
			if (!_unpack_chunk(chunk_kind.is_empty() ? 0 : chunk_kind[c], one.ptr(), one.size(), chunk_cache.ptrw(), chunk_len)) {
				ERR_PRINT(vformat("Can't unpack pack-referenced file \"%s\" from pack \"%s\".", path, pf.pack));
				return false;
			}
			cached_chunk = c;
		}
		const uint64_t from = MAX(p_start, cstart);
		const uint64_t to = MIN(end, cstart + chunk_len);
		memcpy(p_dst + (from - p_start), chunk_cache.ptr() + (from - cstart), to - from);
	}
	return true;
}

FileAccessPack::FileAccessPack(const String &p_path, const PackedData::PackedFile &p_file, const Vector<uint8_t> &p_decryption_key) {
	path = p_path;
	pf = p_file;
	if (pf.bundle) {
		String simplified_path = p_path.simplify_path();
		String path_to_load = simplified_path;
#ifdef TOOLS_ENABLED
		if (!pf.salt.is_empty()) {
			path_to_load = pf.pack.get_base_dir().path_join((simplified_path + pf.salt).sha256_text());
		} else {
			path_to_load = pf.pack.get_base_dir().path_join(simplified_path.replace("res://", ""));
		}
#else
		if (!pf.salt.is_empty()) {
			path_to_load = "res://" + (simplified_path + pf.salt).sha256_text();
		}
#endif
		Error err = OK;
		f = FileAccess::open(path_to_load, FileAccess::READ | FileAccess::SKIP_PACK, &err);
		ERR_FAIL_COND_MSG(err != OK, vformat(R"(Can't open pack-referenced file "%s" from sparse pack "%s" due to error "%s".)", simplified_path, pf.pack, error_names[err]));
		off = 0; // For the sparse pack offset is always zero.
	} else {
		Error err = OK;
		f = FileAccess::open(pf.pack, FileAccess::READ, &err);
		ERR_FAIL_COND_MSG(err != OK, vformat(R"(Can't open pack-referenced file "%s" from pack "%s" due to error "%s".)", p_path, pf.pack, error_names[err]));
		f->seek(pf.offset);
		off = pf.offset;
	}

	if (pf.encrypted) {
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		ERR_FAIL_COND_MSG(fae.is_null(), vformat(R"(Can't open encrypted pack-referenced file "%s" from pack "%s".)", p_path, pf.pack));

		Vector<uint8_t> key;
#ifdef TOOLS_ENABLED
		if (!p_decryption_key.is_empty()) {
			ERR_FAIL_COND_MSG(p_decryption_key.size() != 32, "Decryption key must be 256-bit.");
			constexpr uint8_t empty_key[32] = {};
			if (memcmp(script_encryption_key, empty_key, sizeof(empty_key)) == 0) {
				key = p_decryption_key;
			}
		} else
#endif
		{
			key.resize(32);
			memcpy(key.ptrw(), script_encryption_key, 32);
		}

		block_key = key;
		Error err = fae->open_and_parse(f, key, FileAccessEncrypted::MODE_READ, false);
		ERR_FAIL_COND_MSG(err != OK, vformat(R"(Can't open encrypted pack-referenced file "%s" from pack "%s" due to error "%s".)", p_path, pf.pack, error_names[err]));
		f = fae;
		off = 0;
	}

	if (pf.compressed) {
		const String problem = _open_compressed();
		if (!problem.is_empty()) {
			f = Ref<FileAccess>(); // Never serve the compressed bytes as the file.
			unpacked.clear();
			in_memory = false;
			chunked = false;
			ERR_PRINT(vformat(R"(Can't open pack-referenced file "%s" from pack "%s": %s)", p_path, pf.pack, problem));
		} else if (in_memory) {
			f = Ref<FileAccess>(); // Everything is in memory now.
		}
	}
	pos = 0;
	eof = false;
}

//////////////////////////////////////////////////////////////////////////////////
// DIR ACCESS
//////////////////////////////////////////////////////////////////////////////////

Error DirAccessPack::list_dir_begin() {
	list_dirs.clear();
	list_files.clear();

	for (const KeyValue<String, PackedData::PackedDir *> &E : current->subdirs) {
		list_dirs.push_back(E.key);
	}

	for (const String &E : current->files) {
		list_files.push_back(E);
	}

	return OK;
}

String DirAccessPack::get_next() {
	if (list_dirs.size()) {
		cdir = true;
		String d = list_dirs.front()->get();
		list_dirs.pop_front();
		return d;
	} else if (list_files.size()) {
		cdir = false;
		String f = list_files.front()->get();
		list_files.pop_front();
		return f;
	} else {
		return String();
	}
}

bool DirAccessPack::current_is_dir() const {
	return cdir;
}

bool DirAccessPack::current_is_hidden() const {
	return false;
}

void DirAccessPack::list_dir_end() {
	list_dirs.clear();
	list_files.clear();
}

int DirAccessPack::get_drive_count() {
	return 0;
}

String DirAccessPack::get_drive(int p_drive) {
	return "";
}

PackedData::PackedDir *DirAccessPack::_find_dir(const String &p_dir) {
	String nd = p_dir.replace_char('\\', '/');

	// Special handling since simplify_path() will forbid it
	if (p_dir == "..") {
		return current->parent;
	}

	bool absolute = false;
	if (nd.begins_with("res://")) {
		nd = nd.replace_first("res://", "");
		absolute = true;
	}

	nd = nd.simplify_path();

	if (nd.is_empty()) {
		nd = ".";
	}

	if (nd.begins_with("/")) {
		nd = nd.replace_first("/", "");
		absolute = true;
	}

	Vector<String> paths = nd.split("/");

	PackedData::PackedDir *pd;

	if (absolute) {
		pd = PackedData::get_singleton()->root;
	} else {
		pd = current;
	}

	for (int i = 0; i < paths.size(); i++) {
		const String &p = paths[i];
		if (p == ".") {
			continue;
		} else if (p == "..") {
			if (pd->parent) {
				pd = pd->parent;
			}
		} else if (pd->subdirs.has(p)) {
			pd = pd->subdirs[p];

		} else {
			return nullptr;
		}
	}

	return pd;
}

Error DirAccessPack::change_dir(String p_dir) {
	PackedData::PackedDir *pd = _find_dir(p_dir);
	if (pd) {
		current = pd;
		return OK;
	} else {
		return ERR_INVALID_PARAMETER;
	}
}

String DirAccessPack::get_current_dir(bool p_include_drive) const {
	PackedData::PackedDir *pd = current;
	String p = current->name;

	while (pd->parent) {
		pd = pd->parent;
		p = pd->name.path_join(p);
	}

	return "res://" + p;
}

bool DirAccessPack::file_exists(String p_file) {
	PackedData::PackedDir *pd = _find_dir(p_file.get_base_dir());
	if (!pd) {
		return false;
	}
	return pd->files.has(p_file.get_file());
}

bool DirAccessPack::dir_exists(String p_dir) {
	return _find_dir(p_dir) != nullptr;
}

Error DirAccessPack::make_dir(String p_dir) {
	return ERR_UNAVAILABLE;
}

Error DirAccessPack::rename(String p_from, String p_to) {
	return ERR_UNAVAILABLE;
}

Error DirAccessPack::remove(String p_name) {
	return ERR_UNAVAILABLE;
}

uint64_t DirAccessPack::get_space_left() {
	return 0;
}

String DirAccessPack::get_filesystem_type() const {
	return "PCK";
}

DirAccessPack::DirAccessPack() {
	current = PackedData::get_singleton()->root;
}
