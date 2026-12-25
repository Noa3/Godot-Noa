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

#include "core/crypto/crypto_core.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_loader.h"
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

static Ref<GDScript> make_precompiled_test_script(const String &p_name) {
	GDScriptLanguage::get_singleton()->init();
	const String path = TestUtils::get_temp_path(p_name);
	{
		Ref<FileAccess> fa = FileAccess::open(path, FileAccess::ModeFlags::WRITE);
		fa->store_string(precompiled_test_source);
	}
	return ResourceLoader::load(path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
}

// Scripts with static variables stay in the static script cache, which these tests never clear at the end like the engine does.
static void release_precompiled_test_script(const Ref<GDScript> &p_script) {
	GDScriptCache::remove_static_script(p_script->get_fully_qualified_name());
}

// Writes the SHA-256 of the payload into the header again, so that damage inside the payload is not caught by the check value.
static void fix_precompiled_check_value(Vector<uint8_t> &r_data) {
	GDScriptFunctionSerializer::Reader r;
	r.data = r_data.ptr();
	r.size = r_data.size();
	r.u32();
	r.u32();
	r.u8();
	r.u8();
	r.str();
	r.u32();
	r.u32();
	r.u32();
	r.u32();
	r.u32();
	const int payload_start = r.pos + 32;
	REQUIRE(!r.failed);
	REQUIRE(payload_start <= r_data.size());
	unsigned char hash[32];
	CryptoCore::sha256(r_data.ptr() + payload_start, r_data.size() - payload_start, hash);
	for (int i = 0; i < 32; i++) {
		r_data.write[payload_start - 32 + i] = hash[i];
	}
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

		GDScriptFunctionSerializer::Reader r;
		r.data = data.ptr();
		r.size = data.size();
		r.u32();
		r.u32();
		r.u8();
		r.u8();
		r.str();
		for (int i = 0; i < 6; i++) {
			r.u32();
		}
		const int payload_start = r.pos + 32;
		REQUIRE(payload_start < data.size());

		int rejected = 0;
		int accepted = 0;
		const uint8_t patterns[] = { 0xFF, 0x80, 0x01, 0x7F };
		for (int index = payload_start; index < data.size(); index++) {
			for (const uint8_t pattern : patterns) {
				Vector<uint8_t> manipulated = data;
				manipulated.write[index] = (index % 3 == 0) ? pattern : (uint8_t)(manipulated[index] ^ pattern);
				fix_precompiled_check_value(manipulated);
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
}

} // namespace GDScriptTests

#endif // TOOLS_ENABLED
