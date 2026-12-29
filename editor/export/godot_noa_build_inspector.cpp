/**************************************************************************/
/*  godot_noa_build_inspector.cpp                                         */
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

#include "godot_noa_build_inspector.h"

#include "core/crypto/crypto_core.h"
#include "core/io/compression.h"
#include "core/io/config_file.h"
#include "core/io/dir_access.h"
#include "core/io/file_access_encrypted.h"
#include "core/io/file_access_memory.h"
#include "core/io/file_access_pack.h"
#include "core/io/image.h"
#include "core/io/json.h"
#include "core/io/marshalls.h"
#include "core/io/resource_uid.h"
#include "core/io/zip_io.h"
#include "core/string/translation_server.h"
#include "editor/export/godot_noa_texture_scale.h"
#include "editor/file_system/editor_file_system.h"
#include "scene/resources/compressed_texture.h"

namespace {

// What the inspector knows about a file in the project's imported folder, from its .import file.
struct ImportInfo {
	String source;
	String type;
	String importer;
	int compress_mode = -1; // The "compress/mode" import setting of the importer, -1 if the importer has none.
	int mipmaps = -1; // "mipmaps/generate": 0 or 1, -1 if unknown.
};

// The files the build was read from: the file itself and packs read from inside a zip (kept in memory).
struct Reader {
	Vector<Ref<FileAccess>> files;
	List<Vector<uint8_t>> buffers; // Pack data inside a zip. A list keeps the addresses fixed.
};

constexpr int64_t PCK_SCAN_BLOCK = 4 * 1024 * 1024;
constexpr int PACK_PAD = 16;

String _hex(const uint8_t *p_bytes, int p_count) {
	String s;
	for (int i = 0; i < p_count; i++) {
		s += String::num_int64(p_bytes[i], 16).lpad(2, "0");
	}
	return s;
}

String _simplify(const String &p_path) {
	String p = p_path;
	if (!p.begins_with("res://") && !p.begins_with("user://")) {
		p = "res://" + p;
	}
	return p;
}

bool _header_plausible(const Ref<FileAccess> &p_file, int64_t p_pos, int64_t p_length) {
	if (p_pos < 0 || p_pos + 32 > p_length) {
		return false;
	}
	p_file->seek(p_pos);
	if (p_file->get_32() != PACK_HEADER_MAGIC) {
		return false;
	}
	const uint32_t version = p_file->get_32();
	const uint32_t major = p_file->get_32();
	const uint32_t minor = p_file->get_32();
	p_file->get_32(); // Patch.
	const uint32_t flags = p_file->get_32();
	if (version < PACK_FORMAT_VERSION_V2 || version > PACK_FORMAT_VERSION_V5 || major < 3 || major > 20 || minor > 99) {
		return false;
	}
	if (flags & ~uint32_t(PACK_DIR_ENCRYPTED | PACK_REL_FILEBASE | PACK_SPARSE_BUNDLE | PACK_COMPRESSED_FILES)) {
		return false;
	}
	if (version >= PACK_FORMAT_VERSION_V3) {
		p_file->get_64(); // File base.
		const uint64_t dir_offset = p_file->get_64();
		if (int64_t(dir_offset) + p_pos >= p_length) {
			return false;
		}
	}
	return true;
}

// Where the pack starts: at the beginning (a .pck), appended behind a program (the length is written at the end), or
// inside a program (a section of it). The last one is found by looking for the magic number and checking the header.
int64_t _find_pack_start(const Ref<FileAccess> &p_file, bool &r_embedded) {
	const int64_t length = p_file->get_length();
	r_embedded = false;
	if (_header_plausible(p_file, 0, length)) {
		return 0;
	}
	r_embedded = true;
	if (length > 16) {
		p_file->seek(length - 4);
		if (p_file->get_32() == PACK_HEADER_MAGIC) {
			p_file->seek(length - 12);
			const uint64_t pack_size = p_file->get_64();
			if (pack_size < uint64_t(length)) {
				const int64_t start = length - 12 - int64_t(pack_size);
				if (_header_plausible(p_file, start, length)) {
					return start;
				}
			}
		}
	}
	Vector<uint8_t> block;
	for (int64_t at = 0; at < length; at += PCK_SCAN_BLOCK) {
		const int64_t want = MIN<int64_t>(PCK_SCAN_BLOCK + 3, length - at);
		block.resize(want);
		p_file->seek(at);
		if (p_file->get_buffer(block.ptrw(), want) != uint64_t(want)) {
			break;
		}
		for (int64_t i = 0; i + 3 < want; i++) {
			if (block[i] == 'G' && block[i + 1] == 'D' && block[i + 2] == 'P' && block[i + 3] == 'C') {
				if (_header_plausible(p_file, at + i, length)) {
					return at + i;
				}
			}
		}
	}
	return -1;
}

} //namespace

int64_t GodotNoaBuildInspector::Build::game_stored() const {
	int64_t total = 0;
	for (const Entry &e : entries) {
		if (!e.engine) {
			total += e.stored;
		}
	}
	return total;
}

int GodotNoaBuildInspector::Build::game_file_count() const {
	int count = 0;
	for (const Entry &e : entries) {
		if (!e.engine) {
			count++;
		}
	}
	return count;
}

String GodotNoaBuildInspector::Build::size_summary() const {
	if (separate_program_files.is_empty()) {
		return vformat(TTR("%s in total"), String::humanize_size(file_size));
	}
	return vformat(TTR("%s %s + %s %s = %s in total"), path.get_file(), String::humanize_size(pack_size), String(", ").join(separate_program_files), String::humanize_size(separate_program_size), String::humanize_size(file_size));
}

int64_t GodotNoaBuildInspector::Build::game_unpacked() const {
	int64_t total = 0;
	for (const Entry &e : entries) {
		if (!e.engine) {
			total += e.unpacked;
		}
	}
	return total;
}

String GodotNoaBuildInspector::category_name(Category p_category) {
	switch (p_category) {
		case CATEGORY_TEXTURE:
			return TTR("Textures");
		case CATEGORY_MESH:
			return TTR("Meshes");
		case CATEGORY_SCENE:
			return TTR("Scenes and resources");
		case CATEGORY_AUDIO:
			return TTR("Audio");
		case CATEGORY_VIDEO:
			return TTR("Video");
		case CATEGORY_FONT:
			return TTR("Fonts");
		case CATEGORY_SCRIPT:
			return TTR("Scripts");
		case CATEGORY_SHADER:
			return TTR("Shaders");
		case CATEGORY_DATA:
			return TTR("Other data");
		case CATEGORY_IMPORT_INFO:
			return TTR("Import information");
		case CATEGORY_NATIVE:
			return TTR("Engine and platform files");
		default:
			return String();
	}
}

String GodotNoaBuildInspector::kind_name(Kind p_kind) {
	switch (p_kind) {
		case KIND_PCK:
			return "pck";
		case KIND_EXECUTABLE:
			return "executable";
		case KIND_ZIP:
			return "zip";
		case KIND_APK:
			return "apk";
		default:
			return "unknown";
	}
}

GodotNoaBuildInspector::Category GodotNoaBuildInspector::category_for_path(const String &p_path) {
	const String ext = p_path.get_extension().to_lower();
	if (ext == "ctex" || ext == "stex" || ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "webp" || ext == "exr" || ext == "hdr" || ext == "svg" || ext == "dds" || ext == "ktx" || ext == "tga" || ext == "bmp" || ext == "basis") {
		return CATEGORY_TEXTURE;
	}
	if (ext == "mesh" || ext == "obj" || ext == "bbmesh" || ext == "meshlib") {
		return CATEGORY_MESH;
	}
	if (ext == "scn" || ext == "tscn" || ext == "res" || ext == "tres" || ext == "glb" || ext == "gltf" || ext == "fbx") {
		return CATEGORY_SCENE;
	}
	if (ext == "sample" || ext == "oggvorbisstr" || ext == "mp3str" || ext == "oggstr" || ext == "wav" || ext == "ogg" || ext == "mp3" || ext == "qoa" || ext == "flac") {
		return CATEGORY_AUDIO;
	}
	if (ext == "ogv" || ext == "webm" || ext == "mp4") {
		return CATEGORY_VIDEO;
	}
	if (ext == "fontdata" || ext == "ttf" || ext == "otf" || ext == "woff" || ext == "woff2" || ext == "fnt") {
		return CATEGORY_FONT;
	}
	if (ext == "gd" || ext == "gdc" || ext == "gde" || ext == "cs" || (ext == "dll" && p_path.contains("/.godot/mono/"))) {
		return CATEGORY_SCRIPT;
	}
	if (ext == "gdshader" || ext == "gdshaderinc" || ext == "shader") {
		return CATEGORY_SHADER;
	}
	if (ext == "import" || ext == "remap") {
		return CATEGORY_IMPORT_INFO;
	}
	if (ext == "so" || ext == "dll" || ext == "dylib" || ext == "exe" || ext == "dex" || ext == "arsc" || (ext == "xml" && !p_path.begins_with("res://"))) {
		return CATEGORY_NATIVE;
	}
	return CATEGORY_DATA;
}

// ---------------------------------------------------------------------------------------------------------------------
// Reading packs

namespace {

// Reads the directory of the pack that starts at p_start in p_file and adds its files to r_build. Returns the end of
// the pack (the last byte used by files or the directory) or -1 if it can't be read.
int64_t _read_pack(Reader &p_reader, int p_container, int64_t p_start, const GodotNoaBuildInspector::Options &p_options, const String &p_container_name, GodotNoaBuildInspector::Build &r_build, bool &r_encrypted_failure) {
	using Inspector = GodotNoaBuildInspector;
	Ref<FileAccess> f = p_reader.files[p_container];
	const int64_t length = f->get_length();
	f->seek(p_start);
	f->get_32(); // Magic.
	uint32_t version = f->get_32();
	f->get_32(); // Major.
	f->get_32(); // Minor.
	f->get_32(); // Patch.
	const uint32_t pack_flags = f->get_32();
	const uint32_t original_version = version;
	if (version == PACK_FORMAT_VERSION_V5) {
		version = PACK_FORMAT_VERSION_V4;
	}
	const bool enc_directory = pack_flags & PACK_DIR_ENCRYPTED;
	const bool rel_filebase = pack_flags & PACK_REL_FILEBASE;
	const bool sparse_bundle = pack_flags & PACK_SPARSE_BUNDLE;

	uint64_t file_base = f->get_64();
	if (version == PACK_FORMAT_VERSION_V4 || version == PACK_FORMAT_VERSION_V3 || (version == PACK_FORMAT_VERSION_V2 && rel_filebase)) {
		file_base += p_start;
	}
	if (version == PACK_FORMAT_VERSION_V3 || version == PACK_FORMAT_VERSION_V4) {
		const uint64_t dir_offset = f->get_64() + p_start;
		if (sparse_bundle && enc_directory && version == PACK_FORMAT_VERSION_V4) {
			f->seek(f->get_position() + 0); // The salt is not needed to read sizes.
		}
		f->seek(dir_offset);
	} else {
		for (int i = 0; i < 16; i++) {
			f->get_32();
		}
	}

	Ref<FileAccess> dir = f;
	const uint32_t file_count = f->get_32();
	if (enc_directory) {
		Vector<uint8_t> key = p_options.key;
		if (key.size() != 32) {
			r_build.warnings.push_back(TTR("The pack's file list is encrypted. Sizes can only be shown with the key: set it in the environment variable GODOT_SCRIPT_ENCRYPTION_KEY (64 hex digits) or pass it to the tool."));
			r_encrypted_failure = true;
			return -1;
		}
		Ref<FileAccessEncrypted> fae;
		fae.instantiate();
		if (fae->open_and_parse(f, key, FileAccessEncrypted::MODE_READ, false) != OK) {
			r_build.warnings.push_back(TTR("The pack's file list could not be decrypted. Is the key the one used for the export?"));
			r_encrypted_failure = true;
			return -1;
		}
		dir = fae;
	}
	if (file_count > 5000000) {
		r_build.warnings.push_back(TTR("The pack's file list looks damaged."));
		return -1;
	}
	if (sparse_bundle) {
		r_build.warnings.push_back(TTR("This is a sparse pack: the file data is stored outside of it, so sizes are the unpacked sizes."));
	}

	r_build.pack_version = original_version;
	r_build.pack_directory_encrypted = enc_directory;

	int64_t pack_end = 0;
	for (uint32_t i = 0; i < file_count; i++) {
		const uint32_t sl = dir->get_32();
		if (sl > 4096 || dir->eof_reached()) {
			r_build.warnings.push_back(TTR("The pack's file list looks damaged."));
			break;
		}
		CharString cs;
		cs.resize_uninitialized(sl + 1);
		dir->get_buffer((uint8_t *)cs.ptr(), sl);
		cs[sl] = 0;
		const String path = String::utf8(cs.ptr(), sl);
		const uint64_t ofs = dir->get_64();
		const uint64_t size = dir->get_64();
		uint8_t md5[16];
		dir->get_buffer(md5, 16);
		const uint32_t flags = dir->get_32();
		if (flags & PACK_FILE_REMOVAL) {
			continue; // A patch removes this file; there is nothing to show.
		}

		Inspector::Entry e;
		e.path = _simplify(path);
		e.container = p_container_name;
		e.category = Inspector::category_for_path(e.path);
		e.unpacked = size;
		e.stored = size;
		e.compressed = flags & PACK_FILE_COMPRESSED;
		e.encrypted = flags & PACK_FILE_ENCRYPTED;
		e.md5 = _hex(md5, 16);
		e.container_index = p_container;
		e.offset = int64_t(file_base + ofs);
		const uint64_t dir_position = f->get_position(); // The file list is read from the same file: come back to it.
		if (!sparse_bundle && e.offset + 16 <= length) {
			if (e.encrypted) {
				// An encrypted file is: MD5 (16), length of the data (8), IV (16), the data in blocks of 16.
				f->seek(e.offset + 16);
				const uint64_t data_length = f->get_64();
				if (data_length < uint64_t(length)) {
					e.stored = 40 + int64_t((data_length + (PACK_PAD - 1)) / PACK_PAD * PACK_PAD);
				}
			} else if (e.compressed) {
				// A compressed file starts with: magic, method, size of what follows.
				uint8_t header[PACK_COMPRESSED_HEADER_SIZE];
				f->seek(e.offset);
				if (f->get_buffer(header, PACK_COMPRESSED_HEADER_SIZE) == PACK_COMPRESSED_HEADER_SIZE && decode_uint32(header) == PACK_COMPRESSED_MAGIC) {
					const uint64_t packed = decode_uint64(header + 8);
					if (packed < uint64_t(length)) {
						e.stored = PACK_COMPRESSED_HEADER_SIZE + int64_t(packed);
					}
				}
			}
		}
		if (!enc_directory) {
			f->seek(dir_position);
		}
		if (flags & PACK_FILE_DELTA) {
			e.info = TTR("A patch of the file (only the changed part is stored).");
		}
		pack_end = MAX<int64_t>(pack_end, e.offset + e.stored);
		r_build.entries.push_back(e);
	}
	if (!enc_directory) {
		pack_end = MAX<int64_t>(pack_end, int64_t(f->get_position()));
	}
	return pack_end;
}

Error _read_zip(const String &p_path, Reader &p_reader, const GodotNoaBuildInspector::Options &p_options, GodotNoaBuildInspector::Build &r_build) {
	using Inspector = GodotNoaBuildInspector;
	Ref<FileAccess> fa = FileAccess::open(p_path, FileAccess::READ);
	ERR_FAIL_COND_V(fa.is_null(), ERR_FILE_CANT_OPEN);
	zlib_filefunc64_def io = zipio_create_io(&fa);
	unzFile zip = unzOpen2_64(p_path.utf8().get_data(), &io);
	if (!zip) {
		return ERR_FILE_UNRECOGNIZED;
	}
	struct Item {
		String name;
		int64_t size = 0;
		int64_t packed = 0;
		bool deflated = false;
	};
	Vector<Item> items;
	bool android = false;
	int ret = unzGoToFirstFile(zip);
	while (ret == UNZ_OK) {
		unz_file_info64 info;
		String name;
		if (godot_unzip_get_current_file_info(zip, info, name) == UNZ_OK && !name.ends_with("/")) {
			Item item;
			item.name = name;
			item.size = info.uncompressed_size;
			item.packed = info.compressed_size;
			item.deflated = info.compression_method != 0;
			items.push_back(item);
			if (name == "AndroidManifest.xml" || name == "classes.dex" || name.begins_with("lib/")) {
				android = true;
			}
		}
		ret = unzGoToNextFile(zip);
	}
	r_build.kind = android ? Inspector::KIND_APK : Inspector::KIND_ZIP;

	for (const Item &item : items) {
		const bool game = !android || item.name.begins_with("assets/");
		if (game && item.name.get_extension().to_lower() == "pck" && item.size > 0 && item.size < int64_t(1) << 30) {
			// A pack inside the archive: unpack it into memory and read its list.
			if (godot_unzip_locate_file(zip, item.name) == UNZ_OK && unzOpenCurrentFile(zip) == UNZ_OK) {
				Vector<uint8_t> data;
				data.resize(item.size);
				const int got = unzReadCurrentFile(zip, data.ptrw(), item.size);
				unzCloseCurrentFile(zip);
				if (got == item.size) {
					p_reader.buffers.push_back(data);
					Ref<FileAccessMemory> mem;
					mem.instantiate();
					mem->open_custom(p_reader.buffers.back()->get().ptr(), item.size);
					p_reader.files.push_back(mem);
					bool embedded = false;
					const int64_t start = _find_pack_start(mem, embedded);
					bool failed = false;
					if (start >= 0 && _read_pack(p_reader, p_reader.files.size() - 1, start, p_options, item.name, r_build, failed) >= 0) {
						// The pack's own files replace the entry for it. Its packed size in the archive is kept as a note.
						r_build.warnings.push_back(vformat(TTR("%s is a pack inside the archive: it takes %s there and holds %s."), item.name, String::humanize_size(item.packed), String::humanize_size(item.size)));
						continue;
					}
				}
			}
		}
		Inspector::Entry e;
		e.stored = item.packed;
		e.unpacked = item.size;
		e.compressed = item.deflated && item.packed < item.size;
		if (game) {
			e.path = android ? "res://" + item.name.trim_prefix("assets/") : _simplify(item.name);
			e.category = Inspector::category_for_path(e.path);
		} else {
			e.path = item.name;
			e.engine = true;
			e.category = Inspector::CATEGORY_NATIVE;
		}
		r_build.entries.push_back(e);
	}
	unzClose(zip);
	if (!android) {
		// A zip that holds a pack (a macOS application, for example): everything outside of the pack is the program.
		bool has_pack = false;
		for (const Inspector::Entry &e : r_build.entries) {
			has_pack = has_pack || !e.container.is_empty();
		}
		if (has_pack) {
			for (int i = 0; i < r_build.entries.size(); i++) {
				Inspector::Entry &e = r_build.entries.write[i];
				if (e.container.is_empty()) {
					e.engine = true;
					e.category = Inspector::CATEGORY_NATIVE;
				}
			}
		}
	}
	return OK;
}

// Reads .import files of the project below p_dir and adds what they say about the files they made.
void _scan_imports(const String &p_root, const String &p_rel, HashMap<String, ImportInfo> &r_map, int &r_budget) {
	Ref<DirAccess> da = DirAccess::open(p_root.path_join(p_rel));
	if (da.is_null()) {
		return;
	}
	Vector<String> dirs;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (da->current_is_dir()) {
			if (!name.begins_with(".")) {
				dirs.push_back(name);
			}
		} else if (name.ends_with(".import") && r_budget > 0) {
			r_budget--;
			Ref<ConfigFile> cf;
			cf.instantiate();
			if (cf->load(p_root.path_join(p_rel).path_join(name)) == OK) {
				ImportInfo info;
				info.source = cf->get_value("deps", "source_file", "");
				if (info.source.is_empty()) {
					info.source = "res://" + p_rel.path_join(name.trim_suffix(".import"));
				}
				info.type = cf->get_value("remap", "type", "");
				info.importer = cf->get_value("remap", "importer", "");
				if (cf->has_section_key("params", "compress/mode")) {
					info.compress_mode = cf->get_value("params", "compress/mode");
				}
				if (cf->has_section_key("params", "mipmaps/generate")) {
					info.mipmaps = bool(cf->get_value("params", "mipmaps/generate")) ? 1 : 0;
				}
				Array dest = cf->get_value("deps", "dest_files", Array());
				for (int i = 0; i < dest.size(); i++) {
					r_map[String(dest[i])] = info;
				}
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &d : dirs) {
		_scan_imports(p_root, p_rel.path_join(d), r_map, r_budget);
	}
}

String _disk(const String &p_root, const String &p_res_path) {
	return p_root.path_join(p_res_path.trim_prefix("res://"));
}

String _folder_of(const String &p_path, int p_depth) {
	const Vector<String> parts = p_path.trim_prefix("res://").split("/");
	String out = "res://";
	for (int i = 0; i < parts.size() - 1 && i < p_depth; i++) {
		out += parts[i] + "/";
	}
	return out;
}

} //namespace

// ---------------------------------------------------------------------------------------------------------------------
// Project information

// Adds every "res://..." name found in the text file p_user.
static void _add_text_references(const String &p_user, HashMap<String, Vector<String>> &r_references) {
	if (FileAccess::get_size(p_user) > 4 * 1024 * 1024) {
		return;
	}
	const String text = FileAccess::get_file_as_string(p_user);
	HashSet<String> seen;
	int from = 0;
	while (true) {
		const int at = text.find("res://", from);
		if (at < 0) {
			break;
		}
		int end = at + 6;
		while (end < text.length()) {
			const char32_t c = text[end];
			if (c == '"' || c == '\'' || c == '\n' || c == '\r' || c == '\\' || c == ')' || c == ',' || c == ']' || c == '}' || c == ' ' || c == '\t') {
				break;
			}
			end++;
		}
		const String name = text.substr(at, end - at);
		if (name != p_user && !seen.has(name)) {
			seen.insert(name);
			r_references[name].push_back(p_user);
		}
		from = end;
	}
}

void GodotNoaBuildInspector::collect_references(HashMap<String, Vector<String>> &r_references) {
	EditorFileSystem *efs = EditorFileSystem::get_singleton();
	if (!efs || !efs->get_filesystem()) {
		return;
	}
	Vector<EditorFileSystemDirectory *> stack;
	stack.push_back(efs->get_filesystem());
	while (!stack.is_empty()) {
		EditorFileSystemDirectory *dir = stack[stack.size() - 1];
		stack.resize(stack.size() - 1);
		for (int i = 0; i < dir->get_subdir_count(); i++) {
			stack.push_back(dir->get_subdir(i));
		}
		for (int i = 0; i < dir->get_file_count(); i++) {
			const String user = dir->get_file_path(i);
			for (const String &dep : dir->get_file_deps(i)) {
				// "uid://abc::Type::res://path" (or only the path, or only the uid).
				String target = dep;
				if (target.contains("::")) {
					target = target.get_slice("::", target.get_slice_count("::") - 1);
				}
				if (target.begins_with("uid://")) {
					const ResourceUID::ID id = ResourceUID::get_singleton()->text_to_id(target);
					if (id != ResourceUID::INVALID_ID && ResourceUID::get_singleton()->has_id(id)) {
						target = ResourceUID::get_singleton()->get_id_path(id);
					}
				}
				if (target.begins_with("res://") && target != user) {
					r_references[target].push_back(user);
				}
			}
			// Scripts and shaders name files in text ("preload(\"res://hero.png\")"), which the dependency list of a
			// script does not always show. Read those names too, so a file that a script loads is not called unused.
			const String ext = user.get_extension().to_lower();
			if (ext == "gd" || ext == "cs" || ext == "gdshader" || ext == "gdshaderinc" || ext == "json" || ext == "cfg" || ext == "csv") {
				_add_text_references(user, r_references);
			}
		}
	}
	_add_text_references("res://project.godot", r_references);
}

namespace {

void _add_project_info(GodotNoaBuildInspector::Build &r_build, const GodotNoaBuildInspector::Options &p_options, HashMap<String, ImportInfo> &r_imports) {
	if (!p_options.use_project) {
		return;
	}
	const String root = p_options.project_root;
	if (!DirAccess::exists(root)) {
		return;
	}
	bool any_imported = false;
	for (const GodotNoaBuildInspector::Entry &e : r_build.entries) {
		if (e.path.begins_with("res://.godot/imported/")) {
			any_imported = true;
			break;
		}
	}
	if (any_imported) {
		int budget = 200000;
		_scan_imports(root, "", r_imports, budget);
	}
	r_build.project_info = true;

	for (int entry_index = 0; entry_index < r_build.entries.size(); entry_index++) {
		GodotNoaBuildInspector::Entry &e = r_build.entries.write[entry_index];
		if (e.engine) {
			continue;
		}
		String source;
		if (const ImportInfo *info = r_imports.getptr(e.path)) {
			source = info->source;
			e.import_type = info->type;
		} else if (e.path.begins_with("res://.godot/") || e.path.ends_with(".remap")) {
			// Other files of the editor's cache (global script classes, uid cache) have no source.
		} else if (e.path.ends_with(".import")) {
			source = e.path.trim_suffix(".import");
		} else if (e.path.ends_with(".gdc") || e.path.ends_with(".gde")) {
			source = e.path.substr(0, e.path.length() - 1);
		} else {
			source = e.path;
		}
		if (!source.is_empty() && FileAccess::exists(_disk(root, source))) {
			e.source = source;
			e.source_size = FileAccess::get_size(_disk(root, source));
			if (const Vector<String> *users = p_options.references.getptr(source)) {
				e.used_by_count = users->size();
				for (int i = 0; i < users->size() && i < 200; i++) {
					e.used_by.push_back((*users)[i]);
				}
			}
		}
	}
}

// One line about a texture from its header (the first 52 bytes of a .ctex).
void _describe_texture(GodotNoaBuildInspector::Entry &r_entry, const Vector<uint8_t> &p_head, GodotNoaTextureScalePlugin::CtexInfo &r_info, bool &r_valid) {
	r_valid = GodotNoaTextureScalePlugin::read_ctex_info(p_head, r_info);
	if (!r_valid) {
		return;
	}
	String how;
	switch (r_info.data_format) {
		case CompressedTexture2D::DATA_FORMAT_PNG:
			how = "PNG";
			break;
		case CompressedTexture2D::DATA_FORMAT_WEBP:
			how = "WebP";
			break;
		case CompressedTexture2D::DATA_FORMAT_BASIS_UNIVERSAL:
			how = "Basis Universal";
			break;
		default:
			how = Image::get_format_name(Image::Format(r_info.format));
			break;
	}
	r_entry.info = vformat(TTR("%d x %d, %s, %d mipmap levels"), r_info.width, r_info.height, how, r_info.mipmaps);
}

} //namespace

// ---------------------------------------------------------------------------------------------------------------------
// Hints

namespace {

bool _option_on(const Dictionary &p_options, const String &p_key) {
	return p_options.has(p_key) && bool(p_options[p_key]);
}

String _percent(int64_t p_part, int64_t p_whole) {
	return p_whole > 0 ? vformat("%d%%", int(Math::round(100.0 * double(p_part) / double(p_whole)))) : String("0%");
}

void _add_hint(GodotNoaBuildInspector::Entry &r_entry, const String &p_id, const String &p_text, const String &p_option, int64_t p_saves) {
	GodotNoaBuildInspector::Hint h;
	h.id = p_id;
	h.text = p_text;
	h.option = p_option;
	h.saves = MAX<int64_t>(0, MIN(p_saves, r_entry.stored));
	r_entry.hints.push_back(h);
}

void _make_hints(GodotNoaBuildInspector::Entry &r_entry, const GodotNoaBuildInspector::Options &p_options, const HashMap<String, ImportInfo> &p_imports, const GodotNoaTextureScalePlugin::CtexInfo *p_texture) {
	using Inspector = GodotNoaBuildInspector;
	const String ext = r_entry.path.get_extension().to_lower();
	const ImportInfo *import = p_imports.getptr(r_entry.path);
	const Dictionary &preset = p_options.preset_options;

	// What Compress Files would do, measured on this very file.
	if (r_entry.estimate_with_compression >= 0 && !_option_on(preset, "godot_noa/compress_files")) {
		const int64_t saved = r_entry.stored - r_entry.estimate_with_compression;
		if (saved >= 32 * 1024 && saved * 10 >= r_entry.stored) {
			_add_hint(r_entry, "compress_files", vformat(TTR("Compress Files would store this file %s smaller (%s instead of %s). This was measured on the file itself with the fastest level."), _percent(saved, r_entry.stored), String::humanize_size(r_entry.estimate_with_compression), String::humanize_size(r_entry.stored)), TTR("Export preset > Godot Noa > Compress Files (godot_noa/compress_files)"), saved);
		}
	}

	if (r_entry.category == Inspector::CATEGORY_TEXTURE && p_texture) {
		const int longest = MAX(p_texture->width, p_texture->height);
		const bool raw = p_texture->data_format == CompressedTexture2D::DATA_FORMAT_IMAGE && !Image::is_format_compressed(Image::Format(p_texture->format));
		const bool lossless = p_texture->data_format == CompressedTexture2D::DATA_FORMAT_PNG || p_texture->data_format == CompressedTexture2D::DATA_FORMAT_WEBP;
		const bool scale_on = preset.has("godot_noa/texture_scale") && int(preset["godot_noa/texture_scale"]) != 0;
		if (longest >= 1024 && !scale_on) {
			const bool mipmaps = p_texture->mipmaps > 0;
			String text = vformat(TTR("This texture is %d x %d. Lower Texture Resolution: Half stores %d x %d, a quarter of the pixels."), p_texture->width, p_texture->height, p_texture->width / 2, p_texture->height / 2);
			if (!mipmaps) {
				text += " " + TTR("It has no mipmaps (2D), so set the scope to All Textures; the default only takes textures with mipmaps.");
			}
			_add_hint(r_entry, "texture_scale", text, TTR("Export preset > Godot Noa > Lower Texture Resolution (godot_noa/texture_scale)"), r_entry.stored * 3 / 4);
		}
		if (raw || (lossless && p_texture->mipmaps > 0)) {
			// VRAM compressed formats take about one byte per pixel (BC7, BC6H, ASTC 4x4 is 1 byte too).
			const int64_t target = int64_t(p_texture->width) * p_texture->height * (p_texture->mipmaps > 0 ? 4 : 3) / 3;
			if (r_entry.stored > target * 3 / 2 && !_option_on(preset, "godot_noa/vram_compress")) {
				String text = raw ? TTR("This texture is stored uncompressed.") : TTR("This texture is stored lossless.");
				text += " " + vformat(TTR("As VRAM Compressed it takes about %s, also in video memory."), String::humanize_size(target));
				_add_hint(r_entry, "texture_vram", text, TTR("Import dock > Compress > Mode > VRAM Compressed, or the export option Compress Lossless Textures (godot_noa/vram_compress)"), r_entry.stored - target);
			}
		}
	}

	if (r_entry.category == Inspector::CATEGORY_AUDIO) {
		if (ext == "sample" && (!import || import->compress_mode == 0)) {
			if (import) {
				_add_hint(r_entry, "audio_wav", TTR("This sound is stored uncompressed (Compress Mode: Disabled). QOA is about 5 times smaller and IMA ADPCM 4 times, with little to hear."), TTR("Import dock > Compress > Mode > QOA"), r_entry.stored * 3 / 4);
			}
		} else if ((ext == "oggvorbisstr" || ext == "mp3str") && r_entry.stored >= 1024 * 1024) {
			_add_hint(r_entry, "audio_big", TTR("A long compressed sound. If the bitrate is more than needed (more than 128 kbit/s for music, more than 96 kbit/s for speech and effects), encode it again with a lower one."), TTR("Re-encode the source file"), 0);
		}
	}
	if (r_entry.category == Inspector::CATEGORY_VIDEO && r_entry.stored >= 1024 * 1024) {
		_add_hint(r_entry, "video_big", TTR("Videos are stored as they are. Encode it again with a lower bitrate or resolution."), TTR("Re-encode the source file"), 0);
	}
	if (r_entry.category == Inspector::CATEGORY_FONT && r_entry.stored >= 1024 * 1024) {
		_add_hint(r_entry, "font_big", TTR("A big font. Fonts with many glyphs (for example Chinese, Japanese or Korean) can be cut down to what the game shows, or replaced by a system font."), TTR("Re-export the font as a subset"), 0);
	}
	if ((r_entry.category == Inspector::CATEGORY_MESH || r_entry.category == Inspector::CATEGORY_SCENE) && r_entry.path.begins_with("res://.godot/imported/") && r_entry.stored >= 1024 * 1024) {
		_add_hint(r_entry, "mesh_big", TTR("An imported model. Check the vertex count, whether tangents and a second UV set are needed, and whether Generate LODs is on for objects that are never seen from far away."), TTR("Import dock > Meshes"), 0);
	}

	// Nothing in the project refers to the file.
	const bool asset = r_entry.category == Inspector::CATEGORY_TEXTURE || r_entry.category == Inspector::CATEGORY_AUDIO || r_entry.category == Inspector::CATEGORY_VIDEO || r_entry.category == Inspector::CATEGORY_MESH || r_entry.category == Inspector::CATEGORY_FONT || (r_entry.category == Inspector::CATEGORY_SCENE && r_entry.path.begins_with("res://.godot/imported/"));
	if (asset && !r_entry.source.is_empty() && r_entry.used_by_count == 0 && !p_options.references.is_empty() && int(preset.get("godot_noa/strip_unused_files", 0)) != 2) {
		_add_hint(r_entry, "unused", TTR("No scene or resource of the project refers to this file. If no script loads it by a computed path either, it can be left out."), TTR("Export preset > Godot Noa > Strip Unused Files > Leave Out (godot_noa/strip_unused_files)"), r_entry.stored);
	}
}

} //namespace

// ---------------------------------------------------------------------------------------------------------------------
// inspect()

Error GodotNoaBuildInspector::inspect(const String &p_path, const Options &p_options, Build &r_build) {
	r_build = Build();
	r_build.path = p_path;
	Reader reader;

	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::READ);
	if (f.is_null()) {
		r_build.warnings.push_back(vformat(TTR("Can't open %s."), p_path));
		return ERR_FILE_CANT_OPEN;
	}
	r_build.file_size = f->get_length();
	r_build.pack_size = r_build.file_size;
	reader.files.push_back(f);

	// A zip starts with "PK".
	uint8_t magic[4] = { 0, 0, 0, 0 };
	f->seek(0);
	f->get_buffer(magic, 4);
	const bool zip = magic[0] == 'P' && magic[1] == 'K';

	if (zip) {
		f.unref();
		Error err = _read_zip(p_path, reader, p_options, r_build);
		if (err != OK) {
			r_build.warnings.push_back(vformat(TTR("%s looks like a zip archive, but it can't be read."), p_path));
			return err;
		}
		for (const Entry &e : r_build.entries) {
			if (e.engine) {
				r_build.engine_size += e.stored;
			}
		}
	} else {
		bool embedded = false;
		const int64_t start = _find_pack_start(f, embedded);
		if (start < 0) {
			r_build.warnings.push_back(vformat(TTR("%s holds no pack, and it is not a zip archive. Exports of Android and Web hold the game in a zip or in a .pck next to the program."), p_path));
			return ERR_FILE_UNRECOGNIZED;
		}
		bool failed = false;
		const int64_t end = _read_pack(reader, 0, start, p_options, String(), r_build, failed);
		if (end < 0) {
			return failed ? ERR_UNAUTHORIZED : ERR_FILE_CORRUPT;
		}
		r_build.kind = embedded ? KIND_EXECUTABLE : KIND_PCK;
		if (embedded) {
			// A pack appended to the program has its length behind it, so it goes to the end; inside a section the
			// rest of the file after it is the program too.
			r_build.engine_size = MAX<int64_t>(0, r_build.file_size - (end - start));
			Entry program;
			program.path = TTR("(program and platform files)");
			program.engine = true;
			program.category = CATEGORY_NATIVE;
			program.stored = r_build.engine_size;
			program.unpacked = r_build.engine_size;
			r_build.entries.push_back(program);
		}
	}

	// The program next to a pack.
	for (const String &program : p_options.program_files) {
		if (!FileAccess::exists(program)) {
			continue;
		}
		Entry e;
		e.path = program.get_file();
		e.engine = true;
		e.category = CATEGORY_NATIVE;
		e.stored = FileAccess::get_size(program);
		e.unpacked = e.stored;
		e.info = TTR("A program or platform file next to the pack. It is not part of the pack file.");
		r_build.engine_size += e.stored;
		r_build.file_size += e.stored;
		r_build.separate_program_size += e.stored;
		r_build.separate_program_files.push_back(program.get_file());
		r_build.entries.push_back(e);
	}

	// Source files, imports, users.
	HashMap<String, ImportInfo> imports;
	_add_project_info(r_build, p_options, imports);

	// Textures: read the header (for the size and format), from the project's imported file where there is one (the
	// export may have made the one in the build smaller or compressed), else from the build.
	Vector<GodotNoaTextureScalePlugin::CtexInfo> infos;
	Vector<bool> info_valid;
	infos.resize(r_build.entries.size());
	info_valid.resize(r_build.entries.size());
	for (int i = 0; i < r_build.entries.size(); i++) {
		Entry &e = r_build.entries.write[i];
		info_valid.write[i] = false;
		if (e.engine || e.path.get_extension().to_lower() != "ctex") {
			continue;
		}
		Vector<uint8_t> head;
		if (p_options.use_project && r_build.project_info && FileAccess::exists(_disk(p_options.project_root, e.path))) {
			Ref<FileAccess> pf = FileAccess::open(_disk(p_options.project_root, e.path), FileAccess::READ);
			if (pf.is_valid()) {
				head.resize(MIN<int64_t>(64, int64_t(pf->get_length())));
				pf->get_buffer(head.ptrw(), head.size());
			}
		}
		if (head.is_empty() && !e.compressed && !e.encrypted && e.container_index >= 0) {
			Ref<FileAccess> bf = reader.files[e.container_index];
			head.resize(MIN<int64_t>(64, e.stored));
			bf->seek(e.offset);
			bf->get_buffer(head.ptrw(), head.size());
		}
		if (!head.is_empty()) {
			bool valid = false;
			_describe_texture(e, head, infos.write[i], valid);
			info_valid.write[i] = valid;
		}
	}

	// Compress the biggest plain files to see what Compress Files would save.
	Vector<int> order = sorted_by_size(r_build);
	if (p_options.estimate_compression && !_option_on(p_options.preset_options, "godot_noa/compress_files")) {
		int done = 0;
		for (int idx : order) {
			if (done >= p_options.estimate_count) {
				break;
			}
			Entry &e = r_build.entries.write[idx];
			if (e.engine || e.compressed || e.encrypted || e.container_index < 0 || e.stored < 64 * 1024 || r_build.kind == KIND_ZIP || r_build.kind == KIND_APK) {
				continue;
			}
			const int64_t sample = MIN<int64_t>(e.stored, 8 * 1024 * 1024);
			Vector<uint8_t> in;
			in.resize(sample);
			Ref<FileAccess> bf = reader.files[e.container_index];
			bf->seek(e.offset);
			if (bf->get_buffer(in.ptrw(), sample) != uint64_t(sample)) {
				continue;
			}
			Vector<uint8_t> out;
			out.resize(Compression::get_max_compressed_buffer_size(sample, Compression::MODE_ZSTD));
			const int64_t packed = Compression::compress_zstd(out.ptrw(), in.ptr(), sample, 3);
			if (packed > 0) {
				e.estimate_with_compression = PACK_COMPRESSED_HEADER_SIZE + int64_t(double(packed) * double(e.stored) / double(sample));
				if (e.estimate_with_compression > e.stored) {
					e.estimate_with_compression = e.stored; // Files that don't shrink are stored as they are.
				}
			}
			done++;
		}
	}

	// Equal files.
	{
		HashMap<String, Vector<int>> by_md5;
		for (int i = 0; i < r_build.entries.size(); i++) {
			const Entry &e = r_build.entries[i];
			if (e.engine || e.md5.is_empty() || e.unpacked < 1024) {
				continue;
			}
			by_md5[e.md5 + ":" + itos(e.unpacked)].push_back(i);
		}
		Vector<DuplicateGroup> groups;
		for (const KeyValue<String, Vector<int>> &kv : by_md5) {
			if (kv.value.size() < 2) {
				continue;
			}
			DuplicateGroup g;
			g.md5 = r_build.entries[kv.value[0]].md5;
			g.size = r_build.entries[kv.value[0]].stored;
			for (int idx : kv.value) {
				g.paths.push_back(r_build.entries[idx].path);
			}
			g.paths.sort();
			groups.push_back(g);
		}
		struct Bigger {
			bool operator()(const DuplicateGroup &p_a, const DuplicateGroup &p_b) const {
				return p_a.wasted() == p_b.wasted() ? p_a.md5 < p_b.md5 : p_a.wasted() > p_b.wasted();
			}
		};
		groups.sort_custom<Bigger>();
		r_build.duplicates = groups;
		for (int i = 0; i < r_build.entries.size(); i++) {
			Entry &e = r_build.entries.write[i];
			for (int g = 0; g < groups.size(); g++) {
				if (groups[g].md5 == e.md5 && groups[g].size == e.stored && !e.md5.is_empty() && groups[g].paths.has(e.path)) {
					e.duplicate_group = g;
					break;
				}
			}
		}
	}

	// Hints for the biggest files.
	const int64_t min_bytes = p_options.hint_min_bytes;
	for (int i = 0; i < r_build.entries.size(); i++) {
		Entry &e = r_build.entries.write[i];
		if (e.engine) {
			continue;
		}
		if (e.stored >= min_bytes || e.estimate_with_compression >= 0) {
			_make_hints(e, p_options, imports, info_valid[i] ? &infos[i] : nullptr);
		}
		if (e.duplicate_group >= 0 && e.stored >= 4096) {
			const DuplicateGroup &g = r_build.duplicates[e.duplicate_group];
			Vector<String> others;
			for (const String &p : g.paths) {
				if (p != e.path && others.size() < 3) {
					others.push_back(p);
				}
			}
			_add_hint(e, "duplicate", vformat(TTR("The same content is stored %d times (also: %s). Keeping one copy saves %s in total."), g.paths.size(), String(", ").join(others), String::humanize_size(g.wasted())), TTR("Delete the copies, or point everything to one file"), e.path == g.paths[0] ? 0 : e.stored);
		}
	}
	return OK;
}

String GodotNoaBuildInspector::resolve_export(const String &p_export_path, Vector<String> &r_program_files) {
	r_program_files.clear();
	const String ext = p_export_path.get_extension().to_lower();
	const String base = p_export_path.get_basename();
	if (ext == "pck" || ext == "zip" || ext == "apk" || ext == "aab") {
		return p_export_path;
	}
	if (ext == "html" || ext == "htm") {
		// Web: the game is in the .pck, the engine in the .wasm and .js next to it.
		for (const String &suffix : Vector<String>({ ".wasm", ".js", ".html", ".audio.worklet.js", ".audio.position.worklet.js" })) {
			if (FileAccess::exists(base + suffix)) {
				r_program_files.push_back(base + suffix);
			}
		}
		return FileAccess::exists(base + ".pck") ? base + ".pck" : p_export_path;
	}
	// A program: if the pack is inside, read the program itself; else the .pck next to it.
	if (FileAccess::exists(p_export_path)) {
		Ref<FileAccess> f = FileAccess::open(p_export_path, FileAccess::READ);
		bool embedded = false;
		if (f.is_valid() && _find_pack_start(f, embedded) >= 0) {
			return p_export_path;
		}
	}
	if (FileAccess::exists(base + ".pck")) {
		if (FileAccess::exists(p_export_path)) {
			r_program_files.push_back(p_export_path);
		}
		return base + ".pck";
	}
	return p_export_path;
}

Dictionary GodotNoaBuildInspector::preset_options(const Ref<EditorExportPreset> &p_preset) {
	Dictionary d;
	if (p_preset.is_null()) {
		return d;
	}
	for (const String &key : Vector<String>({ "godot_noa/compress_files", "godot_noa/texture_scale", "godot_noa/vram_compress", "godot_noa/strip_unused_files" })) {
		bool valid = false;
		const Variant v = p_preset->get(key, &valid);
		if (valid) {
			d[key] = v;
		}
	}
	return d;
}

// ---------------------------------------------------------------------------------------------------------------------
// Reports

Vector<int> GodotNoaBuildInspector::sorted_by_size(const Build &p_build) {
	Vector<int> order;
	for (int i = 0; i < p_build.entries.size(); i++) {
		order.push_back(i);
	}
	struct Bigger {
		const Vector<Entry> *entries;
		bool operator()(int p_a, int p_b) const {
			const Entry &a = (*entries)[p_a];
			const Entry &b = (*entries)[p_b];
			if (a.stored != b.stored) {
				return a.stored > b.stored;
			}
			return a.path < b.path;
		}
	};
	Bigger cmp;
	cmp.entries = &p_build.entries;
	order.sort_custom<Bigger>(cmp);
	return order;
}

static void _sort_groups(Vector<GodotNoaBuildInspector::Group> &r_groups) {
	struct Bigger {
		bool operator()(const GodotNoaBuildInspector::Group &p_a, const GodotNoaBuildInspector::Group &p_b) const {
			return p_a.stored == p_b.stored ? p_a.name < p_b.name : p_a.stored > p_b.stored;
		}
	};
	r_groups.sort_custom<Bigger>();
}

Vector<GodotNoaBuildInspector::Group> GodotNoaBuildInspector::group_by_category(const Build &p_build) {
	Group groups[CATEGORY_MAX];
	for (int i = 0; i < CATEGORY_MAX; i++) {
		groups[i].name = category_name(Category(i));
	}
	for (const Entry &e : p_build.entries) {
		Group &g = groups[e.category];
		g.stored += e.stored;
		g.unpacked += e.unpacked;
		g.files++;
	}
	Vector<Group> out;
	for (int i = 0; i < CATEGORY_MAX; i++) {
		if (groups[i].files > 0) {
			out.push_back(groups[i]);
		}
	}
	_sort_groups(out);
	return out;
}

Vector<GodotNoaBuildInspector::Group> GodotNoaBuildInspector::group_by_folder(const Build &p_build, int p_depth) {
	HashMap<String, Group> map;
	for (const Entry &e : p_build.entries) {
		if (e.engine) {
			continue;
		}
		const String folder = _folder_of(e.path, p_depth);
		Group &g = map[folder];
		g.name = folder;
		g.stored += e.stored;
		g.unpacked += e.unpacked;
		g.files++;
	}
	Vector<Group> out;
	for (const KeyValue<String, Group> &kv : map) {
		out.push_back(kv.value);
	}
	_sort_groups(out);
	return out;
}

Vector<GodotNoaBuildInspector::HintSummary> GodotNoaBuildInspector::summarize_hints(const Build &p_build) {
	struct Title {
		const char *id;
		const char *text;
		const char *option;
	};
	// The general form of each hint: what it is and where the option is.
	static const Title titles[] = {
		{ "compress_files", TTRC("Compress Files stores the files compressed in the pack. It costs a little time when a file is opened."), TTRC("Export preset > Godot Noa > Compress Files (godot_noa/compress_files)") },
		{ "texture_scale", TTRC("Lower Texture Resolution stores big textures with fewer pixels (Half: a quarter of the pixels)."), TTRC("Export preset > Godot Noa > Lower Texture Resolution (godot_noa/texture_scale)") },
		{ "texture_vram", TTRC("Textures stored uncompressed or lossless can be VRAM compressed, which is smaller on disk and in video memory."), TTRC("Import dock > Compress > Mode > VRAM Compressed, or Compress Lossless Textures (godot_noa/vram_compress)") },
		{ "audio_wav", TTRC("Sounds stored uncompressed can use QOA or IMA ADPCM."), TTRC("Import dock > Compress > Mode") },
		{ "audio_big", TTRC("Long compressed sounds can be encoded again with a lower bitrate."), TTRC("Re-encode the source file") },
		{ "video_big", TTRC("Big videos can be encoded again with a lower bitrate or resolution."), TTRC("Re-encode the source file") },
		{ "font_big", TTRC("Big fonts can be cut down to the glyphs the game shows."), TTRC("Re-export the font as a subset") },
		{ "mesh_big", TTRC("Big models: check vertex count, tangents, second UV set and LODs."), TTRC("Import dock > Meshes") },
		{ "unused", TTRC("Files that nothing in the project refers to can be left out of the export."), TTRC("Export preset > Godot Noa > Strip Unused Files > Leave Out (godot_noa/strip_unused_files)") },
		{ "duplicate", TTRC("The same file is stored more than once."), TTRC("Delete the copies, or point everything to one file") },
	};
	Vector<HintSummary> out;
	for (const Title &t : titles) {
		HintSummary s;
		s.id = t.id;
		for (const Entry &e : p_build.entries) {
			for (const Hint &h : e.hints) {
				if (h.id == s.id) {
					s.files++;
					s.saves += h.saves;
				}
			}
		}
		if (s.files > 0) {
			s.text = TTR(t.text);
			s.option = TTR(t.option);
			out.push_back(s);
		}
	}
	struct Bigger {
		bool operator()(const HintSummary &p_a, const HintSummary &p_b) const {
			return p_a.saves == p_b.saves ? p_a.id < p_b.id : p_a.saves > p_b.saves;
		}
	};
	out.sort_custom<Bigger>();
	return out;
}

String GodotNoaBuildInspector::to_text(const Build &p_build, int p_top) {
	const int64_t game = p_build.game_stored();
	String t = vformat(TTR("%s (%s): %s."), p_build.path.get_file(), kind_name(p_build.kind), p_build.size_summary());
	t += "\n" + vformat(TTR("Game data: %d files, %s in the build (%s unpacked)."), p_build.game_file_count(), String::humanize_size(game), String::humanize_size(p_build.game_unpacked()));
	if (p_build.engine_size > 0) {
		t += " " + vformat(TTR("Program and platform files: %s."), String::humanize_size(p_build.engine_size));
	}
	if (p_build.pack_version > 0) {
		t += " " + vformat(TTR("Pack format %d."), p_build.pack_version);
	}
	for (const String &w : p_build.warnings) {
		t += "\n! " + w;
	}

	t += "\n\n" + TTR("Size by type:");
	for (const Group &g : group_by_category(p_build)) {
		t += vformat("\n  %-28s %10s  %5.1f%%  %d files", g.name, String::humanize_size(g.stored), p_build.file_size > 0 ? 100.0 * double(g.stored) / double(p_build.file_size) : 0.0, g.files);
	}

	t += "\n\n" + TTR("Biggest files:");
	const Vector<int> order = sorted_by_size(p_build);
	int shown = 0;
	for (int idx : order) {
		const Entry &e = p_build.entries[idx];
		if (shown >= p_top) {
			break;
		}
		shown++;
		t += vformat("\n  %10s  %5.1f%%  %s", String::humanize_size(e.stored), p_build.file_size > 0 ? 100.0 * double(e.stored) / double(p_build.file_size) : 0.0, e.path);
		if (e.compressed && e.stored < e.unpacked) {
			t += "  " + vformat(TTR("[compressed from %s]"), String::humanize_size(e.unpacked));
		}
		if (!e.info.is_empty()) {
			t += "\n              " + e.info;
		}
		if (!e.source.is_empty() && e.source != e.path) {
			t += "\n              " + vformat(TTR("Source: %s (%s)"), e.source, String::humanize_size(MAX<int64_t>(0, e.source_size)));
		}
		if (p_build.project_info && !e.engine && !e.source.is_empty()) {
			t += "\n              " + (e.used_by_count > 0 ? vformat(TTR("Used by %d files"), e.used_by_count) : TTR("No file of the project refers to it"));
		}
		for (const Hint &h : e.hints) {
			t += "\n              > " + h.text;
		}
	}

	const Vector<HintSummary> hints = summarize_hints(p_build);
	if (!hints.is_empty()) {
		t += "\n\n" + TTR("What could help (advice only, nothing was changed):");
		for (const HintSummary &h : hints) {
			t += "\n  - " + h.text + " " + vformat(TTR("Applies to %d files"), h.files);
			if (h.saves > 0) {
				t += ", " + vformat(TTR("up to %s less"), String::humanize_size(h.saves));
			}
			t += ".\n    " + h.option;
		}
	}
	if (!p_build.duplicates.is_empty()) {
		t += "\n\n" + TTR("Files stored more than once:");
		for (int i = 0; i < p_build.duplicates.size() && i < 5; i++) {
			const DuplicateGroup &g = p_build.duplicates[i];
			t += "\n  " + vformat(TTR("%d x %s (%s wasted): %s"), g.paths.size(), String::humanize_size(g.size), String::humanize_size(g.wasted()), g.paths[0]);
		}
	}
	return t;
}

static Dictionary _entry_to_dictionary(const GodotNoaBuildInspector::Entry &p_entry, int p_used_by_limit) {
	Dictionary d;
	d["path"] = p_entry.path;
	if (!p_entry.container.is_empty()) {
		d["container"] = p_entry.container;
	}
	d["category"] = GodotNoaBuildInspector::category_name(p_entry.category);
	d["stored_bytes"] = p_entry.stored;
	d["unpacked_bytes"] = p_entry.unpacked;
	d["compressed"] = p_entry.compressed;
	d["encrypted"] = p_entry.encrypted;
	d["engine"] = p_entry.engine;
	if (!p_entry.md5.is_empty()) {
		d["md5"] = p_entry.md5;
	}
	if (!p_entry.source.is_empty()) {
		d["source"] = p_entry.source;
		d["source_bytes"] = p_entry.source_size;
		d["used_by_count"] = p_entry.used_by_count;
		Array users;
		for (int i = 0; i < p_entry.used_by.size() && i < p_used_by_limit; i++) {
			users.push_back(p_entry.used_by[i]);
		}
		d["used_by"] = users;
	}
	if (!p_entry.import_type.is_empty()) {
		d["import_type"] = p_entry.import_type;
	}
	if (!p_entry.info.is_empty()) {
		d["info"] = p_entry.info;
	}
	if (p_entry.estimate_with_compression >= 0) {
		d["estimated_bytes_with_compress_files"] = p_entry.estimate_with_compression;
	}
	Array hints;
	for (const GodotNoaBuildInspector::Hint &h : p_entry.hints) {
		Dictionary hd;
		hd["id"] = h.id;
		hd["text"] = h.text;
		hd["option"] = h.option;
		hd["saves_bytes"] = h.saves;
		hints.push_back(hd);
	}
	d["hints"] = hints;
	return d;
}

Dictionary GodotNoaBuildInspector::to_dictionary(const Build &p_build, int p_top, int p_used_by_limit) {
	Dictionary d;
	d["path"] = p_build.path;
	d["kind"] = kind_name(p_build.kind);
	d["file_bytes"] = p_build.file_size;
	d["engine_bytes"] = p_build.engine_size;
	d["pack_bytes"] = p_build.pack_size;
	d["separate_program_bytes"] = p_build.separate_program_size;
	d["game_stored_bytes"] = p_build.game_stored();
	d["game_unpacked_bytes"] = p_build.game_unpacked();
	d["file_count"] = p_build.game_file_count();
	d["pack_version"] = p_build.pack_version;
	d["pack_directory_encrypted"] = p_build.pack_directory_encrypted;
	d["project_info"] = p_build.project_info;
	Array warnings;
	for (const String &w : p_build.warnings) {
		warnings.push_back(w);
	}
	d["warnings"] = warnings;

	Array types;
	for (const Group &g : group_by_category(p_build)) {
		Dictionary gd;
		gd["type"] = g.name;
		gd["stored_bytes"] = g.stored;
		gd["unpacked_bytes"] = g.unpacked;
		gd["files"] = g.files;
		types.push_back(gd);
	}
	d["by_type"] = types;

	Array folders;
	const Vector<Group> by_folder = group_by_folder(p_build, 2);
	for (int i = 0; i < by_folder.size() && i < 30; i++) {
		Dictionary gd;
		gd["folder"] = by_folder[i].name;
		gd["stored_bytes"] = by_folder[i].stored;
		gd["unpacked_bytes"] = by_folder[i].unpacked;
		gd["files"] = by_folder[i].files;
		folders.push_back(gd);
	}
	d["by_folder"] = folders;

	Array biggest;
	const Vector<int> order = sorted_by_size(p_build);
	for (int i = 0; i < order.size() && i < p_top; i++) {
		biggest.push_back(_entry_to_dictionary(p_build.entries[order[i]], p_used_by_limit));
	}
	d["biggest"] = biggest;

	Array hints;
	for (const HintSummary &h : summarize_hints(p_build)) {
		Dictionary hd;
		hd["id"] = h.id;
		hd["text"] = h.text;
		hd["option"] = h.option;
		hd["files"] = h.files;
		hd["saves_bytes_at_most"] = h.saves;
		hints.push_back(hd);
	}
	d["hints"] = hints;

	Array dups;
	for (int i = 0; i < p_build.duplicates.size() && i < 20; i++) {
		const DuplicateGroup &g = p_build.duplicates[i];
		Dictionary gd;
		gd["md5"] = g.md5;
		gd["bytes_each"] = g.size;
		gd["wasted_bytes"] = g.wasted();
		Array paths;
		for (const String &p : g.paths) {
			paths.push_back(p);
		}
		gd["paths"] = paths;
		dups.push_back(gd);
	}
	d["duplicates"] = dups;
	return d;
}

String GodotNoaBuildInspector::to_json(const Build &p_build, int p_top) {
	return JSON::stringify(to_dictionary(p_build, p_top), "\t");
}
