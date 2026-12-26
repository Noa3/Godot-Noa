/**************************************************************************/
/*  gdscript_precompiled_export.cpp                                       */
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

#include "gdscript_precompiled_export.h"

#include "../gdscript.h"
#include "../gdscript_cache.h"
#include "../gdscript_function_serializer.h"
#include "../gdscript_precompiled.h"

#include "core/config/engine.h"
#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"

static String _hex(const unsigned char *p_hash, int p_length) {
	static const char *digits = "0123456789abcdef";
	String result;
	for (int i = 0; i < p_length; i++) {
		result += String::chr(digits[p_hash[i] >> 4]);
		result += String::chr(digits[p_hash[i] & 15]);
	}
	return result;
}

void GDScriptPrecompiledExport::collect_scripts(const String &p_dir, Vector<String> &r_paths) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return;
	}
	if (da->file_exists(".gdignore")) {
		return;
	}
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (!name.begins_with(".")) {
			const String path = p_dir.path_join(name);
			if (da->current_is_dir()) {
				collect_scripts(path, r_paths);
			} else if (name.get_extension() == "gd") {
				r_paths.push_back(path);
			}
		}
		name = da->get_next();
	}
	da->list_dir_end();
}

String GDScriptPrecompiledExport::project_digest() {
	Vector<String> paths;
	collect_scripts("res://", paths);
	paths.sort();
	CryptoCore::SHA256Context context;
	context.start();
	for (const String &path : paths) {
		const CharString utf8 = path.utf8();
		context.update((const uint8_t *)utf8.get_data(), utf8.length() + 1);
		const Vector<uint8_t> content = FileAccess::get_file_as_bytes(path);
		unsigned char file_hash[32];
		CryptoCore::sha256(content.ptr(), content.size(), file_hash);
		context.update(file_hash, 32);
	}
	unsigned char hash[32];
	context.finish(hash);
	return _hex(hash, 32);
}

String GDScriptPrecompiledExport::cache_file_name(const String &p_script_path, const String &p_project_digest, uint32_t p_source_hash) {
	unsigned char path_hash[32];
	const CharString path = p_script_path.utf8();
	CryptoCore::sha256((const uint8_t *)path.get_data(), path.length(), path_hash);

	const Dictionary version = Engine::get_singleton()->get_version_info();
	const String key_text = vformat("%s|%s|%s|%d|%d|%d|%d|%s", p_script_path, p_project_digest, String(version.get("string", String())) + "/" + String(version.get("hash", String())),
			(int)GDScriptPrecompiled::FORMAT_VERSION, (int)sizeof(void *), (int)sizeof(real_t), (int)p_source_hash, GDScriptPrecompiled::FILE_EXTENSION);
	unsigned char key_hash[32];
	const CharString key = key_text.utf8();
	CryptoCore::sha256((const uint8_t *)key.get_data(), key.length(), key_hash);
	return _hex(path_hash, 8) + "_" + _hex(key_hash, 12) + "." + GDScriptPrecompiled::FILE_EXTENSION;
}

Error GDScriptPrecompiledExport::get_data(const String &p_script_path, const String &p_project_digest, uint32_t p_source_hash, Vector<uint8_t> &r_data, bool &r_from_cache, String &r_reason, const String &p_cache_dir) {
	r_from_cache = false;
	const String cache_file = p_cache_dir.path_join(cache_file_name(p_script_path, p_project_digest, p_source_hash));

	if (FileAccess::exists(cache_file)) {
		const Vector<uint8_t> cached = FileAccess::get_file_as_bytes(cache_file);
		// The check value inside the file shows damage; a damaged entry is made again.
		if (!cached.is_empty() && GDScriptPrecompiled::check(cached, p_source_hash) == OK) {
			r_data = cached;
			r_from_cache = true;
			return OK;
		}
	}

	// Use the script as the editor has it, without reloading it: that would drop changes that are not saved yet. If the
	// editor's copy differs from the file, the export would contain something else than the editor shows, so skip it.
	Error err = OK;
	Ref<GDScript> script = GDScriptCache::get_full_script(p_script_path, err);
	if (script.is_null() || err != OK || !script->is_script_valid()) {
		r_reason = "the script does not compile";
		return ERR_COMPILATION_FAILED;
	}
	const Vector<uint8_t> file = FileAccess::get_file_as_bytes(p_script_path);
	if (script->get_source_code().utf8().length() != file.size() || String::utf8((const char *)file.ptr(), file.size()) != script->get_source_code()) {
		r_reason = "the script in the editor differs from the saved file";
		return ERR_INVALID_DATA;
	}
	err = GDScriptPrecompiled::save(script.ptr(), p_source_hash, r_data);
	if (err != OK) {
		r_reason = vformat("the script uses something that cannot be saved yet (serializer line %d)", GDScriptFunctionSerializer::get_failure_line());
		return err;
	}

	// The cache is only an accelerator, a failure to write it does not stop the export.
	if (DirAccess::make_dir_recursive_absolute(p_cache_dir) == OK) {
		Ref<FileAccess> f = FileAccess::open(cache_file, FileAccess::WRITE);
		if (f.is_valid()) {
			f->store_buffer(r_data.ptr(), r_data.size());
		}
	}
	return OK;
}

void GDScriptPrecompiledExport::remove_outdated(const HashSet<String> &p_used, const String &p_cache_dir) {
	Ref<DirAccess> da = DirAccess::open(p_cache_dir);
	if (da.is_null()) {
		return;
	}
	HashSet<String> used_prefixes;
	for (const String &name : p_used) {
		used_prefixes.insert(name.get_slice("_", 0));
	}
	Vector<String> to_remove;
	da->list_dir_begin();
	String name = da->get_next();
	while (!name.is_empty()) {
		if (!da->current_is_dir() && name.get_extension() == GDScriptPrecompiled::FILE_EXTENSION && used_prefixes.has(name.get_slice("_", 0)) && !p_used.has(name)) {
			to_remove.push_back(name);
		}
		name = da->get_next();
	}
	da->list_dir_end();
	for (const String &file : to_remove) {
		da->remove(file);
	}
}
