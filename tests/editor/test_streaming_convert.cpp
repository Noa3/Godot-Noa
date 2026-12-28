/**************************************************************************/
/*  test_streaming_convert.cpp                                            */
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

TEST_FORCE_LINK(test_streaming_convert)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/marshalls.h"
#include "editor/import/godot_noa_streaming_convert.h"
#include "tests/test_utils.h"

namespace TestStreamingConvert {

using Convert = GodotNoaStreamingConvert;

static void _write_text(const String &p_path, const String &p_text) {
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> file = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string(p_text);
}

static Vector<uint8_t> _read_bytes(const String &p_path) {
	Error err;
	Vector<uint8_t> bytes = FileAccess::get_file_as_bytes(p_path, &err);
	REQUIRE(err == OK);
	return bytes;
}

// What the editor writes for a texture that was detected as 3D: VRAM compressed with mipmaps.
static String _import_text(const String &p_source, const String &p_params = String(), const String &p_importer = "texture") {
	return vformat(
			"[remap]\r\n\r\nimporter=\"%s\"\r\ntype=\"CompressedTexture2D\"\r\nuid=\"uid://b1abc2def3\"\r\npath.s3tc=\"%s.ctex\"\r\nmetadata={\r\n\"vram_texture\": true\r\n}\r\n\r\n[deps]\r\n\r\nsource_file=\"%s\"\r\ndest_files=[\"%s.ctex\"]\r\n\r\n[params]\r\n\r\ncompress/mode=2\r\ncompress/high_quality=true\r\ncompress/hdr_compression=1\r\ncompress/normal_map=0\r\ncompress/channel_pack=0\r\nmipmaps/generate=true\r\nmipmaps/limit=-1\r\nroughness/mode=0\r\nroughness/src_normal=\"\"\r\nprocess/fix_alpha_border=false\r\nprocess/premult_alpha=false\r\n%s\r\n",
			p_importer, p_source, p_source, p_source, p_params);
}

static Ref<ConfigFile> _parse(const String &p_text) {
	Ref<ConfigFile> cf;
	cf.instantiate();
	REQUIRE(cf->parse(p_text) == OK);
	return cf;
}

static Convert::Input _input(const String &p_params = String(), int p_size = 2048, const String &p_importer = "texture") {
	Convert::Input in;
	in.source_path = "res://tex/wall.png";
	in.import = _parse(_import_text("res://tex/wall.png", p_params, p_importer));
	in.width = p_size;
	in.height = p_size / 2;
	in.usage.used_in_3d = true;
	return in;
}

static void _write_ctex(const String &p_path, int p_width, int p_height) {
	Vector<uint8_t> data;
	data.resize(32);
	data.fill(0);
	memcpy(data.ptrw(), "GST2", 4);
	encode_uint32(1, data.ptrw() + 4);
	encode_uint32(p_width, data.ptrw() + 8);
	encode_uint32(p_height, data.ptrw() + 12);
	DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_buffer(data.ptr(), data.size());
}

TEST_CASE("[Editor][StreamingConvert] qualify decides on importer, size, compression, options and use") {
	Convert::Settings settings;
	settings.min_size = 512;

	CHECK(Convert::qualify(_input(), settings).reason == Convert::REASON_OK);

	CHECK(Convert::qualify(_input(String(), 2048, "streamed_texture_2d"), settings).reason == Convert::REASON_ALREADY_STREAMED);
	CHECK(Convert::qualify(_input(String(), 2048, "svg"), settings).reason == Convert::REASON_NOT_TEXTURE);
	CHECK(Convert::qualify(_input(String(), 256), settings).reason == Convert::REASON_TOO_SMALL);
	CHECK(Convert::qualify(_input(String(), 512), settings).reason == Convert::REASON_OK); // The longer side counts.

	Convert::Input unknown = _input();
	unknown.width = 0;
	CHECK(Convert::qualify(unknown, settings).reason == Convert::REASON_UNKNOWN_SIZE);

	Convert::Input lossless = _input();
	lossless.import->set_value("params", "compress/mode", 0);
	CHECK(Convert::qualify(lossless, settings).reason == Convert::REASON_NOT_VRAM_COMPRESSED);

	Convert::Input basis = _input();
	basis.import->set_value("params", "compress/mode", 4);
	CHECK(Convert::qualify(basis, settings).reason == Convert::REASON_NOT_VRAM_COMPRESSED);

	Convert::Input no_mips = _input();
	no_mips.import->set_value("params", "mipmaps/generate", false);
	CHECK(Convert::qualify(no_mips, settings).reason == Convert::REASON_NO_MIPMAPS);

	const char *unsupported[][2] = {
		{ "mipmaps/limit", "4" },
		{ "mipmaps/preserve_alpha_test_coverage", "true" },
		{ "process/channel_remap/red", "1" },
		{ "process/premult_alpha", "true" },
		{ "process/normal_map_invert_y", "true" },
		{ "process/hdr_as_srgb", "true" },
		{ "process/hdr_clamp_exposure", "true" },
		{ "process/size_limit", "1024" },
		{ "export/lower_resolution", "2" },
	};
	for (const auto &u : unsupported) {
		Convert::Input in = _input();
		in.import->set_value("params", u[0], u[1] == String("true") ? Variant(true) : Variant(String(u[1]).to_int()));
		const Convert::Decision d = Convert::qualify(in, settings);
		CHECK_MESSAGE(d.reason == Convert::REASON_UNSUPPORTED_OPTION, u[0]);
		CHECK(d.detail == String(u[0]));
		CHECK_FALSE(d.is_overridable());
	}

	Convert::Input alpha = _input();
	alpha.import->set_value("params", "process/fix_alpha_border", true);
	alpha.has_alpha = true;
	CHECK(Convert::qualify(alpha, settings).reason == Convert::REASON_ALPHA_BORDER);
	alpha.has_alpha = false;
	CHECK(Convert::qualify(alpha, settings).reason == Convert::REASON_OK);

	Convert::Input ui = _input();
	ui.usage.used_outside_3d = true;
	ui.usage.outside_detail = "Sprite2D";
	const Convert::Decision ui_decision = Convert::qualify(ui, settings);
	CHECK(ui_decision.reason == Convert::REASON_USED_OUTSIDE_3D);
	CHECK(ui_decision.detail == "Sprite2D");
	CHECK_FALSE(ui_decision.is_overridable());

	Convert::Input script = _input();
	script.usage.used_by_script = true;
	CHECK(Convert::qualify(script, settings).reason == Convert::REASON_USED_BY_SCRIPT);
	CHECK(Convert::qualify(script, settings).is_overridable());

	Convert::Input unused = _input();
	unused.usage.used_in_3d = false;
	CHECK(Convert::qualify(unused, settings).reason == Convert::REASON_NO_3D_USE);
	CHECK(Convert::qualify(unused, settings).is_overridable());

	settings.exclude.push_back("res://tex/*");
	CHECK(Convert::qualify(_input(), settings).reason == Convert::REASON_EXCLUDED);

	// Every kept reason has a text for the list.
	CHECK_FALSE(Convert::get_reason_text(ui_decision).is_empty());
}

TEST_CASE("[Editor][StreamingConvert] scan_usage tells 3D materials from 2D users and scripts") {
	const String dir = TestUtils::get_temp_path("streaming_convert_usage");
	DirAccess::make_dir_recursive_absolute(dir);
	const String wall = dir.path_join("wall.png");
	const String hud = dir.path_join("hud.png");
	const String both = dir.path_join("both.png");
	const String shader_tex = dir.path_join("canvas.png");
	const String spatial_tex = dir.path_join("spatial.png");
	const String scripted = dir.path_join("scripted.png");
	const String unused = dir.path_join("unused.png");

	_write_text(dir.path_join("canvas.gdshader"), "shader_type canvas_item;\nuniform sampler2D t;\n");
	_write_text(dir.path_join("spatial.gdshader"), "shader_type spatial;\nuniform sampler2D t;\n");
	_write_text(dir.path_join("level.tscn"), vformat(R"([gd_scene load_steps=9 format=3]

[ext_resource type="Texture2D" path="%s" id="1_wall"]
[ext_resource type="Texture2D" path="%s" id="2_hud"]
[ext_resource type="Texture2D" path="%s" id="3_both"]
[ext_resource type="Texture2D" path="%s" id="4_canvas"]
[ext_resource type="Texture2D" path="%s" id="5_spatial"]
[ext_resource type="Shader" path="%s" id="6_canvas_shader"]
[ext_resource type="Shader" path="%s" id="7_spatial_shader"]

[sub_resource type="StandardMaterial3D" id="Mat_1"]
albedo_texture = ExtResource("1_wall")

[sub_resource type="StandardMaterial3D" id="Mat_2"]
albedo_texture = ExtResource("3_both")

[sub_resource type="ShaderMaterial" id="Mat_3"]
shader = ExtResource("6_canvas_shader")
shader_parameter/t = ExtResource("4_canvas")

[sub_resource type="ShaderMaterial" id="Mat_4"]
shader = ExtResource("7_spatial_shader")
shader_parameter/t = ExtResource("5_spatial")

[node name="Root" type="Node3D"]

[node name="Icon" type="Sprite2D" parent="."]
texture = ExtResource("2_hud")

[node name="Also" type="TextureRect" parent="."]
texture = ExtResource("3_both")
)",
													 wall, hud, both, shader_tex, spatial_tex, dir.path_join("canvas.gdshader"), dir.path_join("spatial.gdshader")));
	_write_text(dir.path_join("player.gd"), vformat("extends Node\nvar t = preload(\"%s\")\n", scripted));

	HashSet<String> textures;
	for (const String &t : { wall, hud, both, shader_tex, spatial_tex, scripted, unused }) {
		textures.insert(t);
	}
	HashMap<String, Convert::Usage> usage;
	Convert::scan_usage(dir, textures, usage);

	CHECK(usage[wall].used_in_3d);
	CHECK_FALSE(usage[wall].used_outside_3d);

	CHECK(usage[hud].used_outside_3d);
	CHECK(usage[hud].outside_detail == "Sprite2D");
	CHECK_FALSE(usage[hud].used_in_3d);

	CHECK(usage[both].used_in_3d);
	CHECK(usage[both].used_outside_3d);

	CHECK(usage[shader_tex].used_outside_3d);
	CHECK_FALSE(usage[shader_tex].used_in_3d);

	CHECK(usage[spatial_tex].used_in_3d);
	CHECK_FALSE(usage[spatial_tex].used_outside_3d);

	CHECK(usage[scripted].used_by_script);
	CHECK_FALSE(usage.has(unused));
}

TEST_CASE("[Editor][StreamingConvert] convert then revert gives back identical .import files") {
	const String dir = TestUtils::get_temp_path("streaming_convert_revert");
	DirAccess::make_dir_recursive_absolute(dir);
	const String backup = dir.path_join(".noa/backup.cfg");
	Ref<DirAccess>(DirAccess::create_for_path(backup))->remove(backup);

	Vector<String> sources;
	Vector<Vector<uint8_t>> originals;
	for (int i = 0; i < 4; i++) {
		const String source = dir.path_join(vformat("tex_%d.png", i));
		// Different line endings and trailing text on purpose: the bytes must come back exactly.
		String text = _import_text(source, i == 1 ? "compress/normal_map=1\r\n" : String());
		if (i == 2) {
			text = text.replace("\r\n", "\n") + "\n\n# note ünïcode\n";
		}
		_write_text(source + ".import", text);
		sources.push_back(source);
		originals.push_back(_read_bytes(source + ".import"));
	}

	Vector<String> converted;
	REQUIRE(Convert::convert(sources, backup, &converted) == OK);
	CHECK(converted.size() == 4);
	CHECK(FileAccess::exists(backup));
	CHECK(Convert::get_backed_up_sources(backup).size() == 4);

	for (int i = 0; i < 4; i++) {
		Ref<ConfigFile> cf = _parse(String::utf8((const char *)_read_bytes(sources[i] + ".import").ptr()));
		CHECK(String(cf->get_value("remap", "importer")) == "streamed_texture_2d");
		CHECK(String(cf->get_value("remap", "uid")) == "uid://b1abc2def3"); // References keep working.
		CHECK(String(cf->get_value("deps", "source_file")) == sources[i]);
		CHECK(bool(cf->get_value("params", "compress/high_quality")) == true);
		CHECK(int(cf->get_value("params", "compress/normal_map")) == (i == 1 ? 1 : 0));
		CHECK_FALSE(cf->has_section_key("params", "compress/mode"));
		CHECK(int(cf->get_value("params", "streaming/min_lod_override")) == 0);
		CHECK(_read_bytes(sources[i] + ".import") != originals[i]);
		CHECK_FALSE(FileAccess::exists(sources[i] + ".import.tmp"));
	}

	// Converting the same files again changes nothing and does not overwrite the stored originals.
	REQUIRE(Convert::convert(sources, backup, &converted) == OK);
	CHECK(converted.is_empty());

	Vector<String> restored;
	int edited = -1;
	REQUIRE(Convert::revert(backup, &restored, &edited) == OK);
	CHECK(restored.size() == 4);
	CHECK(edited == 0);
	for (int i = 0; i < 4; i++) {
		CHECK(_read_bytes(sources[i] + ".import") == originals[i]);
	}
	CHECK_FALSE(FileAccess::exists(backup));
	CHECK(Convert::revert(backup) == ERR_FILE_NOT_FOUND);
}

TEST_CASE("[Editor][StreamingConvert] revert counts files that were edited after the conversion") {
	const String dir = TestUtils::get_temp_path("streaming_convert_edited");
	const String backup = dir.path_join(".noa/backup.cfg");
	const String source = dir.path_join("a.png");
	_write_text(source + ".import", _import_text(source));
	const Vector<uint8_t> original = _read_bytes(source + ".import");

	REQUIRE(Convert::convert({ source }, backup) == OK);

	// The editor rewrites the file when it reimports it (new paths, same options): not an edit.
	Ref<ConfigFile> reimported;
	reimported.instantiate();
	REQUIRE(reimported->load(source + ".import") == OK);
	reimported->set_value("remap", "type", "StreamedTexture2D");
	reimported->set_value("remap", "path.s3tc", "res://.godot/imported/a.s3tc.stex");
	REQUIRE(reimported->save(source + ".import") == OK);
	int edited = -1;
	REQUIRE(Convert::revert(backup, nullptr, &edited) == OK);
	CHECK(edited == 0);
	CHECK(_read_bytes(source + ".import") == original);

	// A changed option is an edit, and the revert still restores the original.
	REQUIRE(Convert::convert({ source }, backup) == OK);
	REQUIRE(reimported->load(source + ".import") == OK);
	reimported->set_value("params", "compress/high_quality", false);
	REQUIRE(reimported->save(source + ".import") == OK);
	REQUIRE(Convert::revert(backup, nullptr, &edited) == OK);
	CHECK(edited == 1);
	CHECK(_read_bytes(source + ".import") == original);
}

TEST_CASE("[Editor][StreamingConvert] a run that stops halfway can be finished or undone") {
	const String dir = TestUtils::get_temp_path("streaming_convert_interrupted");
	DirAccess::make_dir_recursive_absolute(dir);
	const String backup = dir.path_join(".noa/backup.cfg");
	Ref<DirAccess>(DirAccess::create_for_path(backup))->remove(backup);

	Vector<String> sources;
	Vector<Vector<uint8_t>> originals;
	for (int i = 0; i < 3; i++) {
		const String source = dir.path_join(vformat("tex_%d.png", i));
		_write_text(source + ".import", _import_text(source));
		sources.push_back(source);
		originals.push_back(_read_bytes(source + ".import"));
	}

	// A file that cannot be converted stops the whole run before anything is written.
	const String other = dir.path_join("icon.svg");
	_write_text(other + ".import", _import_text(other, String(), "svg"));
	CHECK(Convert::convert({ sources[0], other }, backup) == ERR_INVALID_DATA);
	CHECK_FALSE(FileAccess::exists(backup));
	CHECK(_read_bytes(sources[0] + ".import") == originals[0]);

	// Unsupported options also stop it before anything is written.
	const String limited = dir.path_join("limited.png");
	_write_text(limited + ".import", _import_text(limited, "process/size_limit=512\r\n"));
	CHECK(Convert::convert({ sources[0], limited }, backup) == ERR_UNAVAILABLE);
	CHECK_FALSE(FileAccess::exists(backup));

	// Convert the first two, then pretend the process died before the second file was replaced.
	REQUIRE(Convert::convert({ sources[0], sources[1] }, backup) == OK);
	_write_text(sources[1] + ".import", String::utf8((const char *)originals[1].ptr(), originals[1].size()));
	_write_text(sources[1] + ".import.tmp", "half a file");

	// Every file is valid at this point: converted or original, never half of each.
	CHECK(String(_parse(String::utf8((const char *)_read_bytes(sources[0] + ".import").ptr()))->get_value("remap", "importer")) == "streamed_texture_2d");
	CHECK(_read_bytes(sources[1] + ".import") == originals[1]);

	// Running it again finishes the job (the first file is skipped, the others follow) ...
	Vector<String> converted;
	REQUIRE(Convert::convert(sources, backup, &converted) == OK);
	CHECK(converted.size() == 2);
	CHECK(Convert::get_backed_up_sources(backup).size() == 3);

	// ... and revert undoes all of it, also the file of the first run.
	REQUIRE(Convert::revert(backup) == OK);
	for (int i = 0; i < 3; i++) {
		CHECK(_read_bytes(sources[i] + ".import") == originals[i]);
	}
}

TEST_CASE("[Editor][StreamingConvert] scan_project lists textures with the decision and the reason") {
	const String dir = TestUtils::get_temp_path("streaming_convert_scan");
	DirAccess::make_dir_recursive_absolute(dir);
	const String wall = dir.path_join("wall.png");
	const String hud = dir.path_join("hud.png");
	const String small = dir.path_join("small.png");
	const String ignored = dir.path_join(".godot/skip.png");

	for (const String &s : { wall, hud, small }) {
		_write_text(s + ".import", _import_text(s));
		const int size = s == small ? 128 : 2048;
		_write_ctex(s + ".ctex", size, size);
	}
	_write_text(ignored + ".import", _import_text(ignored));
	_write_text(dir.path_join("level.tscn"), vformat(R"([gd_scene format=3]

[ext_resource type="Texture2D" path="%s" id="1_a"]
[ext_resource type="Texture2D" path="%s" id="2_b"]

[sub_resource type="StandardMaterial3D" id="M"]
albedo_texture = ExtResource("1_a")

[node name="Root" type="Node3D"]

[node name="Hud" type="Sprite2D" parent="."]
texture = ExtResource("2_b")
)",
													 wall, hud));

	Convert::Settings settings;
	settings.min_size = 512;
	const Vector<Convert::Entry> entries = Convert::scan_project(dir, settings);

	HashMap<String, Convert::Entry> by_path;
	for (const Convert::Entry &e : entries) {
		by_path[e.source_path] = e;
	}
	CHECK(entries.size() == 3); // The hidden folder is not scanned.
	REQUIRE(by_path.has(wall));
	CHECK(by_path[wall].decision.reason == Convert::REASON_OK);
	CHECK(by_path[wall].width == 2048);
	CHECK(by_path[hud].decision.reason == Convert::REASON_USED_OUTSIDE_3D);
	CHECK(by_path[small].decision.reason == Convert::REASON_TOO_SMALL);
}

TEST_CASE("[Editor][StreamingConvert] reverted textures go on a skip list that converting clears") {
	const String dir = TestUtils::get_temp_path("streaming_convert_skip");
	DirAccess::make_dir_recursive_absolute(dir);
	const String backup = dir.path_join(".noa/backup.cfg");
	const String skip_path = dir.path_join(".noa/skip.cfg");
	Ref<DirAccess>(DirAccess::create_for_path(skip_path))->remove(skip_path);

	CHECK(Convert::get_auto_mode() == Convert::AUTO_OFF); // Existing projects are not touched.
	CHECK(Convert::load_skip_list(skip_path).is_empty());

	Vector<String> sources;
	for (int i = 0; i < 2; i++) {
		const String source = dir.path_join(vformat("s_%d.png", i));
		_write_text(source + ".import", _import_text(source));
		sources.push_back(source);
	}
	REQUIRE(Convert::convert(sources, backup, nullptr, Callable(), skip_path) == OK);
	CHECK(Convert::load_skip_list(skip_path).is_empty());

	REQUIRE(Convert::revert(backup, nullptr, nullptr, Callable(), skip_path) == OK);
	HashSet<String> skip = Convert::load_skip_list(skip_path);
	CHECK(skip.size() == 2);
	CHECK(skip.has(sources[0]));

	// Converting one of them by hand takes it off the list again.
	REQUIRE(Convert::convert({ sources[0] }, backup, nullptr, Callable(), skip_path) == OK);
	skip = Convert::load_skip_list(skip_path);
	CHECK(skip.size() == 1);
	CHECK(skip.has(sources[1]));

	REQUIRE(Convert::revert(backup, nullptr, nullptr, Callable(), skip_path) == OK);
	REQUIRE(Convert::convert(sources, backup, nullptr, Callable(), skip_path) == OK);
	CHECK(Convert::load_skip_list(skip_path).is_empty());
	CHECK_FALSE(FileAccess::exists(skip_path)); // An empty list is no file.
	REQUIRE(Convert::revert(backup) == OK);
}

} // namespace TestStreamingConvert

#endif // TOOLS_ENABLED
