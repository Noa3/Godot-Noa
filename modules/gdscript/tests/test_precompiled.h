/**************************************************************************/
/*  test_precompiled.h                                                    */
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

#ifdef TOOLS_ENABLED

#include "../editor/gdscript_precompiled_export.h"
#include "../gdscript.h"
#include "../gdscript_cache.h"
#include "../gdscript_precompiled.h"

#include "core/config/project_settings.h"
#include "core/crypto/crypto_core.h"
#include "core/io/compression.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
#include "scene/main/node.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace GDScriptTests {

static const char *precompiled_test_source = R"(
extends RefCounted

class Inner:
	var value := 3
	func get_value() -> int:
		return value

static var counter := 10

var items: Array[int] = [1, 2, 3]

func sum(limit: int = 4) -> int:
	var total := 0
	for i in range(limit):
		if i % 2 == 0:
			total += i
		else:
			total -= 1
	var f := func(x): return x + total
	return f.call(Inner.new().get_value())

func _init():
	set_meta("result", sum())
)";

static Ref<GDScript> make_precompiled_test_script(const String &p_name, const char *p_source = precompiled_test_source) {
	GDScriptLanguage::get_singleton()->init();
	const String path = TestUtils::get_temp_path(p_name);
	{
		Ref<FileAccess> fa = FileAccess::open(path, FileAccess::ModeFlags::WRITE);
		fa->store_string(p_source);
	}
	return ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
}

// Scripts with static variables stay in the static script cache, which these tests never clear at the end like the engine does.
static void release_precompiled_test_script(const Ref<GDScript> &p_script) {
	GDScriptCache::remove_static_script(p_script->get_fully_qualified_name());
}

// Positions in a saved file: where the sizes of the payload start and where the stored payload starts.
static void find_precompiled_payload(const Vector<uint8_t> &p_data, int &r_sizes_pos, int &r_payload_pos) {
	GDScriptFunctionSerializer::Reader r;
	r.data = p_data.ptr();
	r.size = p_data.size();
	r.u32(); // Magic.
	r.u32(); // Format version.
	r.u8(); // Pointer size.
	r.u8(); // Size of real_t.
	r.str(); // Engine version.
	for (int i = 0; i < 4; i++) {
		r.u32(); // Opcode, variant type and operator counts, hash of the script text.
	}
	r_sizes_pos = r.pos;
	r.u32(); // Stored size.
	r.u32(); // Size after decompressing.
	r_payload_pos = r.pos + 32;
	REQUIRE(!r.failed);
	REQUIRE(r_payload_pos <= p_data.size());
}

// The data the file holds after decompressing.
static Vector<uint8_t> unpack_precompiled_payload(const Vector<uint8_t> &p_data) {
	int sizes_pos = 0;
	int payload_pos = 0;
	find_precompiled_payload(p_data, sizes_pos, payload_pos);
	const uint32_t raw_size = decode_uint32(p_data.ptr() + sizes_pos + 4);
	Vector<uint8_t> raw;
	raw.resize(raw_size);
	REQUIRE(Compression::decompress(raw.ptrw(), raw_size, p_data.ptr() + payload_pos, p_data.size() - payload_pos, Compression::MODE_ZSTD) == (int64_t)raw_size);
	return raw;
}

// Makes a file with the header of `p_data` and another payload, with correct sizes and check value. This is what someone
// does who changes the content and fixes the check value.
static Vector<uint8_t> repack_precompiled_payload(const Vector<uint8_t> &p_data, const Vector<uint8_t> &p_raw) {
	int sizes_pos = 0;
	int payload_pos = 0;
	find_precompiled_payload(p_data, sizes_pos, payload_pos);
	Vector<uint8_t> stored;
	stored.resize(Compression::get_max_compressed_buffer_size(p_raw.size(), Compression::MODE_ZSTD));
	const int64_t stored_size = Compression::compress(stored.ptrw(), p_raw.ptr(), p_raw.size(), Compression::MODE_ZSTD);
	REQUIRE(stored_size > 0);
	stored.resize(stored_size);
	unsigned char hash[32];
	CryptoCore::sha256(stored.ptr(), stored.size(), hash);

	Vector<uint8_t> result;
	for (int i = 0; i < sizes_pos; i++) {
		result.push_back(p_data[i]);
	}
	uint8_t number[4];
	encode_uint32(stored.size(), number);
	for (int i = 0; i < 4; i++) {
		result.push_back(number[i]);
	}
	encode_uint32(p_raw.size(), number);
	for (int i = 0; i < 4; i++) {
		result.push_back(number[i]);
	}
	for (int i = 0; i < 32; i++) {
		result.push_back(hash[i]);
	}
	for (int i = 0; i < stored.size(); i++) {
		result.push_back(stored[i]);
	}
	return result;
}

TEST_SUITE("[Modules][GDScript][Precompiled]") {
	TEST_CASE("Precompiled script can be saved and loaded again") {
		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_basic.gd");
		REQUIRE(script.is_valid());
		REQUIRE(script->is_script_valid());
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());

		Vector<uint8_t> data;
		REQUIRE(GDScriptPrecompiled::save(script.ptr(), hash, data) == OK);
		CHECK(GDScriptPrecompiled::load(script.ptr(), data, hash) == OK);
		CHECK(script->is_script_valid());

		Ref<RefCounted> instance = memnew(RefCounted);
		instance->set_script(script);
		CHECK(int(instance->get_meta("result")) == 3);
		instance->set_script(Variant());
		release_precompiled_test_script(script);
	}

	TEST_CASE("Wrong source hash or engine data is rejected") {
		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_header.gd");
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());
		Vector<uint8_t> data;
		REQUIRE(GDScriptPrecompiled::save(script.ptr(), hash, data) == OK);

		CHECK(GDScriptPrecompiled::load(script.ptr(), data, hash + 1) != OK);

		Vector<uint8_t> bad_magic = data;
		bad_magic.write[0] ^= 0xFF;
		CHECK(GDScriptPrecompiled::load(script.ptr(), bad_magic, hash) != OK);

		Vector<uint8_t> bad_version = data;
		bad_version.write[4] ^= 0xFF;
		CHECK(GDScriptPrecompiled::load(script.ptr(), bad_version, hash) != OK);

		CHECK(GDScriptPrecompiled::load(script.ptr(), Vector<uint8_t>(), hash) != OK);
		release_precompiled_test_script(script);
	}

	TEST_CASE("Truncated and damaged files are rejected without crashing") {
		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_damage.gd");
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());
		Vector<uint8_t> data;
		REQUIRE(GDScriptPrecompiled::save(script.ptr(), hash, data) == OK);

		// Every shorter file.
		for (int length = 0; length < data.size(); length++) {
			Vector<uint8_t> shorter;
			shorter.resize(length);
			for (int i = 0; i < length; i++) {
				shorter.write[i] = data[i];
			}
			ERR_PRINT_OFF;
			const Error err = GDScriptPrecompiled::load(script.ptr(), shorter, hash);
			ERR_PRINT_ON;
			CHECK_MESSAGE(err != OK, vformat("Truncated to %d bytes was accepted.", length));
		}

		// Every single changed byte. The check value must catch all of them.
		for (int index = 0; index < data.size(); index++) {
			Vector<uint8_t> damaged = data;
			damaged.write[index] ^= 0x5A;
			ERR_PRINT_OFF;
			const Error err = GDScriptPrecompiled::load(script.ptr(), damaged, hash);
			ERR_PRINT_ON;
			CHECK_MESSAGE(err != OK, vformat("Changed byte %d was accepted.", index));
		}
		release_precompiled_test_script(script);
	}

	TEST_CASE("Manipulated payload with a recomputed check value never crashes the loader") {
		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_fuzz.gd");
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());
		Vector<uint8_t> data;
		REQUIRE(GDScriptPrecompiled::save(script.ptr(), hash, data) == OK);

		const Vector<uint8_t> raw = unpack_precompiled_payload(data);
		// The unchanged content packed again must load, otherwise the test below proves nothing.
		CHECK(GDScriptPrecompiled::load(script.ptr(), repack_precompiled_payload(data, raw), hash) == OK);

		int rejected = 0;
		int accepted = 0;
		const uint8_t patterns[] = { 0xFF, 0x80, 0x01, 0x7F };
		for (int index = 0; index < raw.size(); index++) {
			for (const uint8_t pattern : patterns) {
				Vector<uint8_t> changed = raw;
				changed.write[index] = (index % 3 == 0) ? pattern : (uint8_t)(changed[index] ^ pattern);
				const Vector<uint8_t> manipulated = repack_precompiled_payload(data, changed);
				ERR_PRINT_OFF;
				const Error err = GDScriptPrecompiled::load(script.ptr(), manipulated, hash);
				ERR_PRINT_ON;
				if (err == OK) {
					accepted++;
				} else {
					rejected++;
				}
			}
		}
		// Most changes must be noticed by the structure checks. Some stay valid (for example another number in a constant).
		CHECK(rejected > accepted);
		MESSAGE("rejected: ", rejected, ", accepted: ", accepted);

		// After all of this the normal path still works: the script compiles from source again.
		CHECK(script->reload() == OK);
		CHECK(script->is_script_valid());
		release_precompiled_test_script(script);
	}

	TEST_CASE("Export cache: made once, then taken from the cache, changes make new entries") {
		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_cache.gd");
		REQUIRE(script.is_valid());
		const String path = script->get_path();
		const String cache_dir = TestUtils::get_temp_path("gdscript_precompiled_cache_dir");
		// Start without old entries.
		{
			Ref<DirAccess> da = DirAccess::open(cache_dir);
			if (da.is_valid()) {
				da->list_dir_begin();
				for (String f = da->get_next(); !f.is_empty(); f = da->get_next()) {
					if (!da->current_is_dir()) {
						da->remove(f);
					}
				}
				da->list_dir_end();
			}
		}
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());

		Vector<uint8_t> first;
		bool from_cache = true;
		String reason;
		REQUIRE(GDScriptPrecompiledExport::get_data(path, "digest-a", hash, first, from_cache, reason, cache_dir) == OK);
		CHECK(!from_cache);
		CHECK(GDScriptPrecompiled::check(first, hash) == OK);

		Vector<uint8_t> second;
		REQUIRE(GDScriptPrecompiledExport::get_data(path, "digest-a", hash, second, from_cache, reason, cache_dir) == OK);
		CHECK(from_cache);
		CHECK(first == second);

		// Another state of the project (any script changed) does not use the old entry.
		Vector<uint8_t> third;
		REQUIRE(GDScriptPrecompiledExport::get_data(path, "digest-b", hash, third, from_cache, reason, cache_dir) == OK);
		CHECK(!from_cache);

		// A damaged cache entry is made again instead of being used.
		const String entry = cache_dir.path_join(GDScriptPrecompiledExport::cache_file_name(path, "digest-b", hash));
		{
			Vector<uint8_t> damaged = third;
			damaged.write[damaged.size() / 2] ^= 0x33;
			Ref<FileAccess> f = FileAccess::open(entry, FileAccess::WRITE);
			REQUIRE(f.is_valid());
			f->store_buffer(damaged.ptr(), damaged.size());
		}
		Vector<uint8_t> fourth;
		REQUIRE(GDScriptPrecompiledExport::get_data(path, "digest-b", hash, fourth, from_cache, reason, cache_dir) == OK);
		CHECK(!from_cache);
		CHECK(GDScriptPrecompiled::check(fourth, hash) == OK);

		// Outdated entries of the same script are removed, the one in use stays.
		HashSet<String> used;
		used.insert(GDScriptPrecompiledExport::cache_file_name(path, "digest-b", hash));
		GDScriptPrecompiledExport::remove_outdated(used, cache_dir);
		CHECK(FileAccess::exists(entry));
		CHECK(!FileAccess::exists(cache_dir.path_join(GDScriptPrecompiledExport::cache_file_name(path, "digest-a", hash))));

		release_precompiled_test_script(script);
	}

	TEST_CASE("Engine singletons and autoloads are stored by name") {
		GDScriptLanguage::get_singleton()->init();
		// The editor knows an autoload as a "named global" (registered without a value while it parses the project); the game
		// as an entry of the global array.
		const String autoload_path = TestUtils::get_temp_path("gdscript_precompiled_autoload.gd");
		{
			Ref<FileAccess> fa = FileAccess::open(autoload_path, FileAccess::ModeFlags::WRITE);
			fa->store_string("extends Node\n\nfunc marker() -> int:\n\treturn 77\n");
		}
		ProjectSettings::AutoloadInfo autoload_info;
		autoload_info.name = "PrecompiledTestAutoload";
		autoload_info.path = autoload_path;
		autoload_info.is_singleton = true;
		ProjectSettings::get_singleton()->add_autoload(autoload_info);
		GDScriptLanguage::get_singleton()->add_named_global_constant("PrecompiledTestAutoload", Variant());

		Ref<GDScript> script = make_precompiled_test_script("gdscript_precompiled_singletons.gd", R"(
extends RefCounted

func ticks() -> bool:
	return Time.get_ticks_usec() >= 0

func system_name() -> String:
	return OS.get_name()

func physics_rate() -> int:
	return Engine.get_physics_ticks_per_second()

func has_name_setting() -> bool:
	return ProjectSettings.has_setting("application/config/name") or true

func marker() -> int:
	return PrecompiledTestAutoload.marker()
)");
		REQUIRE(script.is_valid());
		REQUIRE(script->is_script_valid());
		const uint32_t hash = GDScriptPrecompiled::hash_source(script->get_source_code(), Vector<uint8_t>());

		Vector<uint8_t> data;
		const Error save_err = GDScriptPrecompiled::save(script.ptr(), hash, data);
		REQUIRE_MESSAGE(save_err == OK, vformat("Singletons and autoloads must be saveable (serializer line %d).", GDScriptFunctionSerializer::get_failure_line()));

		// The game has the autoload as a global when it loads the script.
		GDScriptLanguage::get_singleton()->remove_named_global_constant("PrecompiledTestAutoload");
		ProjectSettings::get_singleton()->remove_autoload("PrecompiledTestAutoload");
		Node *autoload = memnew(Node);
		autoload->set_script(ResourceLoader::load(autoload_path));
		GDScriptLanguage::get_singleton()->add_global_constant("PrecompiledTestAutoload", autoload);
		REQUIRE(GDScriptPrecompiled::load(script.ptr(), data, hash) == OK);

		Ref<RefCounted> instance = memnew(RefCounted);
		instance->set_script(script);
		CHECK(bool(instance->call("ticks")));
		CHECK(String(instance->call("system_name")) == OS::get_singleton()->get_name());
		CHECK(int(instance->call("physics_rate")) == Engine::get_singleton()->get_physics_ticks_per_second());
		CHECK(bool(instance->call("has_name_setting")));
		CHECK(int(instance->call("marker")) == 77);

		instance->set_script(Variant());
		release_precompiled_test_script(script);
		memdelete(autoload);
	}
}

} // namespace GDScriptTests

#endif // TOOLS_ENABLED
