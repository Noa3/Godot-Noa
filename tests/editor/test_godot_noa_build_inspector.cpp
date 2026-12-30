/**************************************************************************/
/*  test_godot_noa_build_inspector.cpp                                    */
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

#include "tests/test_macros.h"

TEST_FORCE_LINK(test_godot_noa_build_inspector)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/json.h"
#include "core/io/pck_packer.h"
#include "editor/export/godot_noa_build_inspector.h"
#include "tests/test_utils.h"

#include "modules/zip/zip_packer.h"

namespace TestGodotNoaBuildInspector {

static Vector<uint8_t> _bytes(int p_count, uint8_t p_seed) {
	Vector<uint8_t> v;
	v.resize(p_count);
	uint32_t x = 12345 + p_seed;
	for (int i = 0; i < p_count; i++) {
		x = x * 1664525u + 1013904223u;
		v.write[i] = (x >> 24) & 0xff;
	}
	return v;
}

static String _make_pack(const String &p_name) {
	const String path = TestUtils::get_temp_path(p_name);
	PCKPacker packer;
	REQUIRE(packer.pck_start(path) == OK);
	REQUIRE(packer.add_file_from_buffer("res://main.gd", _bytes(300, 1)) == OK);
	REQUIRE(packer.add_file_from_buffer("res://.godot/imported/hero.png-abc.ctex", _bytes(50000, 2)) == OK);
	REQUIRE(packer.add_file_from_buffer("res://sounds/boom.sample", _bytes(20000, 3)) == OK);
	REQUIRE(packer.add_file_from_buffer("res://data/copy_a.bin", _bytes(8000, 4)) == OK);
	REQUIRE(packer.add_file_from_buffer("res://data/copy_b.bin", _bytes(8000, 4)) == OK);
	REQUIRE(packer.flush() == OK);
	return path;
}

TEST_CASE("[Editor][BuildInspector] A pack is read: sizes, types and files stored twice") {
	const String path = _make_pack("inspector_a.pck");
	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	REQUIRE(GodotNoaBuildInspector::inspect(path, options, build) == OK);

	CHECK(build.kind == GodotNoaBuildInspector::KIND_PCK);
	CHECK(build.entries.size() == 5);
	CHECK(build.game_stored() == 300 + 50000 + 20000 + 8000 + 8000);

	const Vector<int> order = GodotNoaBuildInspector::sorted_by_size(build);
	CHECK(build.entries[order[0]].path == "res://.godot/imported/hero.png-abc.ctex");
	CHECK(build.entries[order[0]].category == GodotNoaBuildInspector::CATEGORY_TEXTURE);
	CHECK(build.entries[order[1]].category == GodotNoaBuildInspector::CATEGORY_AUDIO);
	CHECK(build.entries[order[order.size() - 1]].category == GodotNoaBuildInspector::CATEGORY_SCRIPT);

	REQUIRE(build.duplicates.size() == 1);
	CHECK(build.duplicates[0].paths.size() == 2);
	CHECK(build.duplicates[0].wasted() == 8000);
	// The text report names the biggest file and the duplicated file. (The advice sentence is translated, so the check
	// must not depend on its wording or on the system language.)
	const String text = GodotNoaBuildInspector::to_text(build, 3);
	CHECK(text.contains("hero.png-abc.ctex"));
	CHECK(text.contains(build.duplicates[0].paths[0]));
}

TEST_CASE("[Editor][BuildInspector] The report as data can be parsed again") {
	const String path = _make_pack("inspector_b.pck");
	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	REQUIRE(GodotNoaBuildInspector::inspect(path, options, build) == OK);
	Ref<JSON> json;
	json.instantiate();
	REQUIRE(json->parse(GodotNoaBuildInspector::to_json(build, 2)) == OK);
	const Dictionary d = json->get_data();
	CHECK(int64_t(d["game_stored_bytes"]) == build.game_stored());
	const Array biggest = d["biggest"];
	CHECK(biggest.size() == 2);
	CHECK(String(Dictionary(biggest[0])["path"]) == "res://.godot/imported/hero.png-abc.ctex");
	CHECK(int64_t(Dictionary(biggest[0])["stored_bytes"]) == 50000);
}

TEST_CASE("[Editor][BuildInspector] A pack inside a program is found, the program is counted separately") {
	const String pack = _make_pack("inspector_c.pck");
	Ref<FileAccess> in = FileAccess::open(pack, FileAccess::READ);
	REQUIRE(in.is_valid());
	const Vector<uint8_t> pack_bytes = in->get_buffer(in->get_length());
	in.unref();

	const String exe = TestUtils::get_temp_path("inspector_c.exe");
	Ref<FileAccess> out = FileAccess::open(exe, FileAccess::WRITE);
	REQUIRE(out.is_valid());
	out->store_buffer(_bytes(100000, 9).ptr(), 100000);
	out->store_buffer(pack_bytes.ptr(), pack_bytes.size());
	out.unref();

	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	REQUIRE(GodotNoaBuildInspector::inspect(exe, options, build) == OK);
	CHECK(build.kind == GodotNoaBuildInspector::KIND_EXECUTABLE);
	CHECK(build.engine_size >= 100000);
	CHECK(build.engine_size < 100000 + 64);
	CHECK(build.game_stored() == 300 + 50000 + 20000 + 8000 + 8000);
}

TEST_CASE("[Editor][BuildInspector] An Android package is split into engine and game files") {
	const String path = TestUtils::get_temp_path("inspector_d.apk");
	{
		Ref<ZIPPacker> zip;
		zip.instantiate();
		REQUIRE(zip->open(path, ZIPPacker::APPEND_CREATE) == OK);
		const struct {
			const char *name;
			int size;
		} files[] = {
			{ "lib/arm64-v8a/libgodot_android.so", 200000 },
			{ "classes.dex", 30000 },
			{ "assets/main.gd", 400 },
			{ "assets/.godot/imported/tree.png-1.ctex", 60000 },
		};
		for (const auto &f : files) {
			REQUIRE(zip->start_file(f.name) == OK);
			zip->write_file(_bytes(f.size, f.size & 255));
			zip->close_file();
		}
		zip->close();
	}
	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	REQUIRE(GodotNoaBuildInspector::inspect(path, options, build) == OK);
	CHECK(build.kind == GodotNoaBuildInspector::KIND_APK);
	CHECK(build.engine_size > 200000);
	bool found_tree = false;
	for (const GodotNoaBuildInspector::Entry &e : build.entries) {
		if (e.path == "res://.godot/imported/tree.png-1.ctex") {
			found_tree = true;
			CHECK(!e.engine);
			CHECK(e.category == GodotNoaBuildInspector::CATEGORY_TEXTURE);
		}
	}
	CHECK(found_tree);
}

TEST_CASE("[Editor][BuildInspector] Something that is no build is refused") {
	const String path = TestUtils::get_temp_path("inspector_e.bin");
	Ref<FileAccess> out = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(out.is_valid());
	out->store_buffer(_bytes(5000, 5).ptr(), 5000);
	out.unref();
	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	CHECK(GodotNoaBuildInspector::inspect(path, options, build) != OK);
	CHECK(!build.warnings.is_empty());
	CHECK(GodotNoaBuildInspector::inspect(TestUtils::get_temp_path("does_not_exist.pck"), options, build) != OK);
}

TEST_CASE("[Editor][BuildInspector] An encrypted file list needs the key") {
	const String path = TestUtils::get_temp_path("inspector_f.pck");
	const String key_hex = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff";
	{
		PCKPacker packer;
		REQUIRE(packer.pck_start(path, 32, key_hex, true) == OK);
		REQUIRE(packer.add_file_from_buffer("res://a.bin", _bytes(5000, 1), true) == OK);
		REQUIRE(packer.add_file_from_buffer("res://b.bin", _bytes(7000, 2), false) == OK);
		REQUIRE(packer.flush() == OK);
	}
	GodotNoaBuildInspector::Options options;
	options.use_project = false;
	GodotNoaBuildInspector::Build build;
	ERR_PRINT_OFF;
	CHECK(GodotNoaBuildInspector::inspect(path, options, build) != OK);
	ERR_PRINT_ON;
	CHECK(!build.warnings.is_empty());

	Vector<uint8_t> key;
	key.resize(32);
	for (int i = 0; i < 32; i++) {
		key.write[i] = key_hex.substr(i * 2, 2).hex_to_int();
	}
	options.key = key;
	REQUIRE(GodotNoaBuildInspector::inspect(path, options, build) == OK);
	CHECK(build.pack_directory_encrypted);
	CHECK(build.entries.size() == 2);
	for (const GodotNoaBuildInspector::Entry &e : build.entries) {
		if (e.path == "res://a.bin") {
			CHECK(e.encrypted);
			CHECK(e.stored >= 5000 + 40);
		} else {
			CHECK(e.stored == 7000);
		}
	}
}

} // namespace TestGodotNoaBuildInspector

#endif // TOOLS_ENABLED
