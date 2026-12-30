/**************************************************************************/
/*  test_project_checker.h                                                */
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

#include "../editor/project_checker.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/object/class_db.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestProjectChecker {

static void _write(const String &p_root, const String &p_path, const String &p_text) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(full, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_string(p_text);
}

static void _write_image(const String &p_root, const String &p_path, int p_w, int p_h) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<Image> img = Image::create_empty(p_w, p_h, false, Image::FORMAT_RGBA8);
	REQUIRE(img->save_png(full) == OK);
}

static void _clear(const String &p_root) {
	Ref<DirAccess> da = DirAccess::open(p_root);
	if (da.is_valid()) {
		da->erase_contents_recursive();
	}
}

static const ProjectChecker::Finding *_find(const Vector<ProjectChecker::Finding> &p_all, const String &p_check, const String &p_path = String()) {
	for (const ProjectChecker::Finding &f : p_all) {
		if (f.check == p_check && (p_path.is_empty() || f.path == p_path)) {
			return &f;
		}
	}
	return nullptr;
}

TEST_CASE("[ProjectChecker] image sizes are read from the header") {
	const String root = TestUtils::get_temp_path("project_checker_img");
	_clear(root);
	_write_image(root, "a.png", 37, 21);
	int w = 0;
	int h = 0;
	CHECK(ProjectChecker::read_image_size(root.path_join("a.png"), w, h));
	CHECK(w == 37);
	CHECK(h == 21);

	// A 24-bit BMP header and a TGA header, written by hand.
	Ref<FileAccess> bmp = FileAccess::open(root.path_join("b.bmp"), FileAccess::WRITE);
	bmp->store_8('B');
	bmp->store_8('M');
	bmp->store_32(0);
	bmp->store_32(0);
	bmp->store_32(54);
	bmp->store_32(40);
	bmp->store_32(300);
	bmp->store_32(200);
	bmp->store_buffer(Vector<uint8_t>({ 1, 0, 24, 0, 0, 0, 0, 0 }));
	bmp.unref();
	CHECK(ProjectChecker::read_image_size(root.path_join("b.bmp"), w, h));
	CHECK(w == 300);
	CHECK(h == 200);

	Ref<FileAccess> tga = FileAccess::open(root.path_join("c.tga"), FileAccess::WRITE);
	tga->store_buffer(Vector<uint8_t>({ 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));
	tga->store_16(64);
	tga->store_16(48);
	tga->store_buffer(Vector<uint8_t>({ 24, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 }));
	tga.unref();
	CHECK(ProjectChecker::read_image_size(root.path_join("c.tga"), w, h));
	CHECK(w == 64);
	CHECK(h == 48);

	_write(root, "d.png", "this is not a png file at all, only text of enough length");
	CHECK_FALSE(ProjectChecker::read_image_size(root.path_join("d.png"), w, h));
}

static void _write_bytes(const String &p_root, const String &p_path, const Vector<uint8_t> &p_bytes) {
	const String full = p_root.path_join(p_path);
	DirAccess::make_dir_recursive_absolute(full.get_base_dir());
	Ref<FileAccess> f = FileAccess::open(full, FileAccess::WRITE);
	REQUIRE(f.is_valid());
	f->store_buffer(p_bytes.ptr(), p_bytes.size());
}

// A minimal Ogg Vorbis file: an identification page and a last page with the granule position, padded to p_size.
static Vector<uint8_t> _fake_ogg(int p_rate, int64_t p_samples, int p_size) {
	Vector<uint8_t> out;
	out.resize(p_size);
	out.fill(0);
	const char *magic = "OggS";
	for (int i = 0; i < 4; i++) {
		out.write[i] = magic[i];
	}
	out.write[26] = 1; // One segment.
	out.write[27] = 30;
	const int id = 28;
	out.write[id] = 1;
	const char *vorbis = "vorbis";
	for (int i = 0; i < 6; i++) {
		out.write[id + 1 + i] = vorbis[i];
	}
	out.write[id + 11] = 2; // Channels.
	for (int b = 0; b < 4; b++) {
		out.write[id + 12 + b] = (p_rate >> (8 * b)) & 0xff;
	}
	const int last = p_size - 100;
	for (int i = 0; i < 4; i++) {
		out.write[last + i] = magic[i];
	}
	for (int b = 0; b < 8; b++) {
		out.write[last + 6 + b] = (p_samples >> (8 * b)) & 0xff;
	}
	return out;
}

// A constant-bitrate MPEG 1 layer III stream of 128 kbit/s at 44.1 kHz: only its first frame header matters.
static Vector<uint8_t> _fake_mp3(double p_seconds) {
	Vector<uint8_t> out;
	out.resize(int(p_seconds * 16000));
	out.fill(0);
	out.write[0] = 0xFF;
	out.write[1] = 0xFB;
	out.write[2] = 0x90;
	out.write[3] = 0x64;
	return out;
}

TEST_CASE("[ProjectChecker] long tracks imported In Memory get a note, streamed and short ones do not") {
	const String root = TestUtils::get_temp_path("project_checker_audio");
	_clear(root);
	_write(root, "project.godot", "config_version=5\n");
	const String mp3_import = "[remap]\n\nimporter=\"mp3\"\ntype=\"AudioStreamMP3\"\n\n[params]\n\nloop=false\n";
	const String streamed_import = "[remap]\n\nimporter=\"mp3\"\ntype=\"AudioStreamMP3\"\n\n[params]\n\nload_mode=1\n";
	const String ogg_import = "[remap]\n\nimporter=\"oggvorbisstr\"\ntype=\"AudioStreamOggVorbis\"\n\n[params]\n\nloop=false\n";

	_write_bytes(root, "long.mp3", _fake_mp3(90));
	_write(root, "long.mp3.import", mp3_import);
	_write_bytes(root, "short.mp3", _fake_mp3(20));
	_write(root, "short.mp3.import", mp3_import);
	_write_bytes(root, "streamed.mp3", _fake_mp3(90));
	_write(root, "streamed.mp3.import", streamed_import);
	_write_bytes(root, "long.ogg", _fake_ogg(44100, 44100 * 125, 200000));
	_write(root, "long.ogg.import", ogg_import);
	_write_bytes(root, "short.ogg", _fake_ogg(44100, 44100 * 5, 20000));
	_write(root, "short.ogg.import", ogg_import);

	CHECK(Math::abs(ProjectChecker::estimate_audio_seconds(root.path_join("long.mp3")) - 90.0) < 0.1);
	CHECK(Math::abs(ProjectChecker::estimate_audio_seconds(root.path_join("long.ogg")) - 125.0) < 0.01);

	ProjectChecker::Options opts;
	opts.root = root;
	const Vector<ProjectChecker::Finding> findings = ProjectChecker::run(opts);
	const ProjectChecker::Finding *long_mp3 = _find(findings, "audio_long_in_memory", "res://long.mp3");
	REQUIRE(long_mp3 != nullptr);
	CHECK(long_mp3->severity == ProjectChecker::SEVERITY_INFO);
	CHECK(!long_mp3->fix.is_valid());
	CHECK(_find(findings, "audio_long_in_memory", "res://long.ogg") != nullptr);
	CHECK(_find(findings, "audio_long_in_memory", "res://short.mp3") == nullptr);
	CHECK(_find(findings, "audio_long_in_memory", "res://short.ogg") == nullptr);
	CHECK(_find(findings, "audio_long_in_memory", "res://streamed.mp3") == nullptr);
}

TEST_CASE("[ProjectChecker] graphics memory estimate") {
	CHECK(ProjectChecker::estimate_gpu_bytes(1024, 1024, 0, false) == 4 * 1024 * 1024);
	CHECK(ProjectChecker::estimate_gpu_bytes(1024, 1024, 2, false) == 1024 * 1024);
	CHECK(ProjectChecker::estimate_gpu_bytes(1024, 1024, 2, true) == int64_t(1024 * 1024 * 4.0 / 3.0));
}

TEST_CASE("[ProjectChecker] finds the problems in a small project") {
	const String root = TestUtils::get_temp_path("project_checker_project");
	_clear(root);

	_write(root, "project.godot",
			"config_version=5\n\n[application]\n\nrun/main_scene=\"res://missing.tscn\"\ncustom/material=\"res://mat.tres\"\n\n[autoload]\n\nGlobal=\"*res://nothere.gd\"\n");
	_write_image(root, "big.png", 5000, 10);
	_write(root, "big.png.import", "[remap]\n\nimporter=\"texture\"\ntype=\"CompressedTexture2D\"\n\n[params]\n\ncompress/mode=2\nmipmaps/generate=false\nprocess/size_limit=0\n");
	_write_image(root, "tex.png", 1100, 1100);
	_write(root, "tex.png.import", "[remap]\n\nimporter=\"texture\"\ntype=\"CompressedTexture2D\"\n\n[params]\n\ncompress/mode=0\nmipmaps/generate=true\nprocess/size_limit=0\n");
	_write_image(root, "pixel.png", 2000, 2000);
	_write(root, "pixel.png.import", "[remap]\n\nimporter=\"texture\"\ntype=\"CompressedTexture2D\"\n\n[params]\n\ncompress/mode=0\nmipmaps/generate=false\nprocess/size_limit=0\n");
	_write(root, "mat.tres",
			"[gd_resource type=\"StandardMaterial3D\" load_steps=3 format=3]\n\n"
			"[ext_resource type=\"Texture2D\" path=\"res://big.png\" id=\"1_a\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://tex.png\" id=\"2_b\"]\n\n"
			"[resource]\nalbedo_texture = ExtResource(\"1_a\")\nnormal_texture = ExtResource(\"2_b\")\n");
	_write(root, "scene.tscn",
			"[gd_scene load_steps=2 format=3]\n\n"
			"[ext_resource type=\"Texture2D\" path=\"res://gone.png\" id=\"1_x\"]\n\n"
			"[node name=\"Root\" type=\"Node2D\"]\n");
	_write(root, "player.gd",
			"extends Node\n\n"
			"func _ready():\n\tvar a = $Sprite # fine here\n\n"
			"func _process(delta):\n"
			"\tvar target = get_node(\"Target\") # a path in a comment: $Nope\n"
			"\tvar speed = 5\n"
			"\tvar other = 3\n"
			"\tvar typed: int = 4\n"
			"\tprint(\"load(\")\n"
			"\tvar tex = preload(\"res://nothing.png\")\n\n"
			"func _physics_process(delta: float) -> void:\n"
			"\tvar ok := 1\n\tvar r = %Unique\n\n"
			"func helper():\n\tvar r = load(\"res://x.tres\")\n");
	_write(root, "copy1.bin", String("0123456789").repeat(600));
	_write(root, "sub/copy2.bin", String("0123456789").repeat(600));
	_write(root, "unused.dat", "nothing refers to me");
	_write(root, "README.md", "not a candidate");

	ProjectChecker::Options options;
	options.root = root;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);

	SUBCASE("textures") {
		const ProjectChecker::Finding *large = _find(all, "texture_too_large", "res://big.png");
		REQUIRE(large != nullptr);
		CHECK(large->severity == ProjectChecker::SEVERITY_WARNING);
		CHECK(large->fix.key == "process/size_limit"); // Used in 3D, so shrinking is safe.
		CHECK(large->saves_bytes > 0);

		const ProjectChecker::Finding *mips = _find(all, "texture_no_mipmaps", "res://big.png");
		REQUIRE(mips != nullptr);
		CHECK(mips->fix.key == "mipmaps/generate");
		CHECK(_find(all, "texture_no_mipmaps", "res://tex.png") == nullptr); // Already has mipmaps.

		const ProjectChecker::Finding *uncompressed = _find(all, "texture_uncompressed", "res://tex.png");
		REQUIRE(uncompressed != nullptr);
		CHECK(uncompressed->fix.value == Variant(2));
		CHECK(_find(all, "texture_uncompressed", "res://big.png") == nullptr); // Already compressed.
		// Used by nothing in 3D: a 2000 x 2000 pixel texture is left alone.
		CHECK(_find(all, "texture_uncompressed", "res://pixel.png") == nullptr);
		CHECK(_find(all, "texture_too_large", "res://pixel.png") == nullptr);
	}

	SUBCASE("scripts") {
		const ProjectChecker::Finding *calls = _find(all, "script_expensive_call", "res://player.gd");
		REQUIRE(calls != nullptr);
		CHECK(calls->line == 7);
		// The $Nope is in a comment, $Sprite is in _ready(), the text "load(" is a string, load() is in helper().
		CHECK(calls->title.ends_with("(get_node)"));
		// Only _process and _physics_process are looked at, not _ready() or helper().
		Vector<int> lines;
		for (const ProjectChecker::Finding &f : all) {
			if (f.check == "script_expensive_call") {
				lines.push_back(f.line);
			}
		}
		REQUIRE(lines.size() == 2);
		CHECK(lines[1] == 16); // %Unique in _physics_process.

		const ProjectChecker::Finding *untyped = _find(all, "script_untyped_variables", "res://player.gd");
		REQUIRE(untyped != nullptr);
		CHECK(untyped->title.contains("_process"));
		CHECK(untyped->title.contains("4")); // target, speed, other, tex.
	}

	SUBCASE("references") {
		const ProjectChecker::Finding *scene = _find(all, "missing_reference", "res://scene.tscn");
		REQUIRE(scene != nullptr);
		CHECK(scene->severity == ProjectChecker::SEVERITY_ERROR);
		CHECK(scene->line == 3);
		CHECK(scene->title.contains("res://gone.png"));

		const ProjectChecker::Finding *preload = _find(all, "missing_reference", "res://player.gd");
		REQUIRE(preload != nullptr);
		CHECK(preload->title.contains("res://nothing.png"));

		bool main_scene = false;
		bool autoload = false;
		for (const ProjectChecker::Finding &f : all) {
			if (f.check == "missing_reference" && f.path == "res://project.godot") {
				main_scene = main_scene || f.title.contains("main scene");
				autoload = autoload || f.title.contains("Global");
			}
		}
		CHECK(main_scene);
		CHECK(autoload);
	}

	SUBCASE("files") {
		const ProjectChecker::Finding *dup = _find(all, "duplicate_file");
		REQUIRE(dup != nullptr);
		CHECK(dup->path == "res://copy1.bin");
		CHECK(dup->saves_bytes == 6000);

		const ProjectChecker::Finding *unused = _find(all, "unused_file", "res://unused.dat");
		REQUIRE(unused != nullptr);
		CHECK(_find(all, "unused_file", "res://README.md") == nullptr);
		CHECK(_find(all, "unused_file", "res://pixel.png") != nullptr);
		CHECK(_find(all, "unused_file", "res://mat.tres") == nullptr); // project.godot names it.
		CHECK(_find(all, "unused_file", "res://tex.png") == nullptr); // The material uses it.
		CHECK(_find(all, "unused_file", "res://big.png") == nullptr); // The material uses it.
	}

	SUBCASE("settings") {
		// 3D material, so the project is not 2D-only.
		CHECK(_find(all, "renderer_2d_project") == nullptr);
		// The main scene is set (though missing), so there is no "no main scene" finding.
		CHECK(_find(all, "no_main_scene") == nullptr);
	}

	SUBCASE("sorted with errors first") {
		REQUIRE(all.size() > 2);
		CHECK(all[0].severity == ProjectChecker::SEVERITY_ERROR);
		CHECK(all[all.size() - 1].severity == ProjectChecker::SEVERITY_INFO);
	}

	SUBCASE("disabled checks and ignored findings") {
		options.disabled_checks.insert("duplicate_file");
		options.ignored.insert("unused_file|res://unused.dat");
		const Vector<ProjectChecker::Finding> fewer = ProjectChecker::run(options);
		CHECK(_find(fewer, "duplicate_file") == nullptr);
		CHECK(_find(fewer, "unused_file", "res://unused.dat") == nullptr);
		CHECK(_find(fewer, "texture_too_large") != nullptr);
	}

	SUBCASE("a fix changes only the import file and can be undone") {
		const ProjectChecker::Finding *mips = _find(all, "texture_no_mipmaps", "res://big.png");
		REQUIRE(mips != nullptr);
		const String import_path = root.path_join("big.png.import");
		const String before = FileAccess::get_file_as_string(import_path);
		String previous;
		REQUIRE(ProjectChecker::apply_fix(mips->fix, root, previous) == OK);
		CHECK(previous == before);
		const String after = FileAccess::get_file_as_string(import_path);
		CHECK(after.contains("mipmaps/generate=true"));
		CHECK(after.contains("compress/mode=2")); // Other settings are kept.

		// The finding is gone on the next run.
		CHECK(_find(ProjectChecker::run(options), "texture_no_mipmaps", "res://big.png") == nullptr);

		REQUIRE(ProjectChecker::restore_file("res://big.png.import", root, previous) == OK);
		CHECK(FileAccess::get_file_as_string(import_path) == before);
	}

	SUBCASE("reports") {
		const String text = ProjectChecker::to_text(all);
		CHECK(text.contains("[ERROR] res://scene.tscn:3"));
		CHECK(text.contains("Fix available in the editor"));
		const String json = ProjectChecker::to_json(all);
		CHECK(json.contains("\"check\": \"texture_too_large\""));
	}
}

TEST_CASE("[ProjectChecker] a project without 3D content on Forward+ gets a hint, a project with 3D does not") {
	const String root = TestUtils::get_temp_path("project_checker_2d");
	_clear(root);
	_write(root, "project.godot", "config_version=5\n\n[application]\n\nrun/main_scene=\"res://main.tscn\"\n");
	_write(root, "main.tscn", "[gd_scene format=3]\n\n[node name=\"Main\" type=\"Node2D\"]\n");
	_write(root, "main.gd", "extends Node2D\n");

	ProjectChecker::Options options;
	options.root = root;
	CHECK(_find(ProjectChecker::run(options), "renderer_2d_project") != nullptr);

	// A script that names a 3D class is enough to say "maybe 3D".
	_write(root, "main.gd", "extends Node2D\nvar cam: Camera3D\n");
	CHECK(_find(ProjectChecker::run(options), "renderer_2d_project") == nullptr);

	// Already on the Compatibility renderer: nothing to say.
	_write(root, "main.gd", "extends Node2D\n");
	_write(root, "project.godot", "config_version=5\n\n[application]\n\nrun/main_scene=\"res://main.tscn\"\n\n[rendering]\n\nrenderer/rendering_method=\"gl_compatibility\"\n");
	CHECK(_find(ProjectChecker::run(options), "renderer_2d_project") == nullptr);

	// Scenes but no main scene.
	_write(root, "project.godot", "config_version=5\n");
	CHECK(_find(ProjectChecker::run(options), "no_main_scene") != nullptr);
}

TEST_CASE("[ProjectChecker] console readiness checks run only when asked for") {
	const String root = TestUtils::get_temp_path("project_checker_console");
	_clear(root);
	_write(root, "project.godot",
			"config_version=5\n\n[application]\n\nrun/main_scene=\"res://main.tscn\"\n\n"
			"[input]\n\n"
			"jump={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventKey,\"resource_local_to_scene\":false,\"resource_name\":\"\",\"device\":-1,\"window_id\":0,\"alt_pressed\":false,\"shift_pressed\":false,\"ctrl_pressed\":false,\"meta_pressed\":false,\"pressed\":false,\"keycode\":0,\"physical_keycode\":32,\"key_label\":0,\"unicode\":32,\"location\":0,\"echo\":false,\"script\":null)\n]\n}\n"
			"fire={\n\"deadzone\": 0.5,\n\"events\": [Object(InputEventJoypadButton,\"resource_local_to_scene\":false,\"resource_name\":\"\",\"device\":-1,\"button_index\":0,\"pressure\":0.0,\"pressed\":true,\"script\":null)\n]\n}\n");
	_write(root, "main.tscn", "[gd_scene format=3]\n\n[node name=\"Main\" type=\"Control\"]\n\n[node name=\"Name\" type=\"LineEdit\" parent=\".\"]\n");
	_write(root, "main.gd",
			"extends Control\n\n"
			"func _process(_d):\n"
			"\tvar p = get_global_mouse_position()\n"
			"\tif Input.is_key_pressed(KEY_SPACE):\n\t\tpass\n"
			"\tvar f = FileAccess.open(\"res://save.dat\", FileAccess.WRITE)\n"
			"\tvar log = \"/home/me/log.txt\"\n"
			"\tvar r = HTTPRequest.new()\n"
			"\tOS.shell_open(\"https://example.com\")\n"
			"\tget_tree().quit()\n");
	_write(root, "plugin/ext.gdextension", "[configuration]\nentry_symbol=\"x\"\n");

	ProjectChecker::Options options;
	options.root = root;

	// Off by default.
	for (const ProjectChecker::Finding &f : ProjectChecker::run(options)) {
		CHECK(!f.check.begins_with("console_"));
	}

	options.console_checks = true;
	const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);
	CHECK(_find(all, "console_mouse_input", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_keyboard_input", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_os_process", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_write_res", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_absolute_path", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_quit_item", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_online_permission", "res://main.gd") != nullptr);
	CHECK(_find(all, "console_text_input", "res://main.tscn") != nullptr);
	CHECK(_find(all, "console_gdextension", "res://plugin/ext.gdextension") != nullptr);
	CHECK(_find(all, "console_no_suspend_handling") != nullptr);
	CHECK(_find(all, "console_no_controller_loss") != nullptr);
	CHECK(_find(all, "console_no_safe_area") != nullptr);
	CHECK(_find(all, "console_window_stretch") != nullptr);
	CHECK(_find(all, "console_csharp") == nullptr);

	// Only the action without a controller event is reported.
	const ProjectChecker::Finding *jump = _find(all, "console_action_without_pad");
	REQUIRE(jump != nullptr);
	CHECK(jump->title.contains("jump"));
	int pad_findings = 0;
	for (const ProjectChecker::Finding &f : all) {
		if (f.check == "console_action_without_pad") {
			pad_findings++;
		}
	}
	CHECK(pad_findings == 1);

	// A script that handles all of it and guards the quit call is clean, and a check can be switched off.
	_write(root, "main.gd",
			"extends Control\n\n"
			"func _ready():\n"
			"\tPlatformServices.suspending.connect(_on_suspend)\n"
			"\tInput.joy_connection_changed.connect(_on_pad)\n"
			"\tvar safe = PlatformServices.get_safe_area()\n"
			"\tif OS.has_feature(\"pc\"):\n\t\tget_tree().quit()\n");
	options.disabled_checks.insert("console_window_stretch");
	const Vector<ProjectChecker::Finding> clean = ProjectChecker::run(options);
	CHECK(_find(clean, "console_quit_item") == nullptr);
	CHECK(_find(clean, "console_no_suspend_handling") == nullptr);
	CHECK(_find(clean, "console_no_controller_loss") == nullptr);
	CHECK(_find(clean, "console_no_safe_area") == nullptr);
	CHECK(_find(clean, "console_window_stretch") == nullptr);
	CHECK(_find(clean, "console_mouse_input") == nullptr);

	// A project with C# gets a note and no GDScript-based "nothing reacts" notes.
	_write(root, "Game.cs", "public partial class Game {}\n");
	const Vector<ProjectChecker::Finding> cs = ProjectChecker::run(options);
	CHECK(_find(cs, "console_csharp") != nullptr);
	CHECK(_find(cs, "console_no_suspend_handling") == nullptr);
}

TEST_CASE("[ProjectChecker] suggests texture streaming for large 3D textures, once, with the reasons it applies") {
	if (!ClassDB::class_exists("StreamedTexture2D")) {
		return; // Built without the texture streaming module: the check stays quiet.
	}
	const String root = TestUtils::get_temp_path("project_checker_streaming");
	_clear(root);
	const String import_head = "[remap]\n\nimporter=\"texture\"\ntype=\"CompressedTexture2D\"\n\n[params]\n\ncompress/mode=2\nmipmaps/generate=true\n";
	for (const char *name : { "a", "b", "c" }) {
		_write_image(root, String(name) + ".png", 1024, 1024);
		_write(root, String(name) + ".png.import", import_head);
	}
	_write_image(root, "limited.png", 1024, 1024);
	_write(root, "limited.png.import", import_head + "process/size_limit=512\n"); // The streamed importer cannot do this.
	_write_image(root, "small.png", 128, 128);
	_write(root, "small.png.import", import_head);
	_write_image(root, "ui.png", 1024, 1024);
	_write(root, "ui.png.import", import_head);
	_write(root, "project.godot", "config_version=5\n");
	_write(root, "mat.tres",
			"[gd_resource type=\"StandardMaterial3D\" load_steps=7 format=3]\n\n"
			"[ext_resource type=\"Texture2D\" path=\"res://a.png\" id=\"1\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://b.png\" id=\"2\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://c.png\" id=\"3\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://limited.png\" id=\"4\"]\n"
			"[ext_resource type=\"Texture2D\" path=\"res://small.png\" id=\"5\"]\n\n"
			"[resource]\nalbedo_texture = ExtResource(\"1\")\nnormal_texture = ExtResource(\"2\")\nroughness_texture = ExtResource(\"3\")\n"
			"emission_texture = ExtResource(\"4\")\nao_texture = ExtResource(\"5\")\n");

	ProjectChecker::Options options;
	options.root = root;
	options.offer_streaming_convert = true;
	options.streaming_hint_min_bytes = 1024;

	SUBCASE("one finding for the textures that can stream") {
		const Vector<ProjectChecker::Finding> all = ProjectChecker::run(options);
		const ProjectChecker::Finding *hint = _find(all, "texture_streaming_candidates");
		REQUIRE(hint != nullptr);
		CHECK(hint->title.begins_with("3 large 3D textures"));
		CHECK(hint->severity == ProjectChecker::SEVERITY_INFO);
		CHECK_FALSE(hint->fix.is_valid()); // Nothing is changed by the check.
		CHECK(hint->explanation.contains("res://a.png"));
		CHECK_FALSE(hint->explanation.contains("limited.png"));
		CHECK_FALSE(hint->explanation.contains("small.png"));
		CHECK_FALSE(hint->explanation.contains("ui.png"));
	}

	SUBCASE("not when the convert tool is missing, the memory is small, or the renderer cannot stream") {
		ProjectChecker::Options without_tool = options;
		without_tool.offer_streaming_convert = false;
		CHECK(_find(ProjectChecker::run(without_tool), "texture_streaming_candidates") == nullptr);

		ProjectChecker::Options small_total = options;
		small_total.streaming_hint_min_bytes = int64_t(1) << 40;
		CHECK(_find(ProjectChecker::run(small_total), "texture_streaming_candidates") == nullptr);

		_write(root, "project.godot", "config_version=5\n\n[rendering]\n\nrenderer/rendering_method=\"gl_compatibility\"\n");
		CHECK(_find(ProjectChecker::run(options), "texture_streaming_candidates") == nullptr);
	}

	SUBCASE("the minimum size comes from the project settings") {
		_write(root, "project.godot", "config_version=5\n\n[rendering]\n\ntextures/streaming/auto_import/min_size=2048\n");
		CHECK(_find(ProjectChecker::run(options), "texture_streaming_candidates") == nullptr);
	}
}

TEST_CASE("[ProjectChecker] a file with many findings is cut off with a count") {
	const String root = TestUtils::get_temp_path("project_checker_many");
	_clear(root);
	_write(root, "project.godot", "config_version=5\n");
	for (int i = 0; i < 12; i++) {
		_write(root, vformat("s%d.tscn", i), "[gd_scene format=3]\n\n[ext_resource type=\"Texture2D\" path=\"res://gone.png\" id=\"1\"]\n");
	}
	ProjectChecker::Options options;
	options.root = root;
	options.max_per_check = 5;
	int shown = 0;
	bool note = false;
	for (const ProjectChecker::Finding &f : ProjectChecker::run(options)) {
		if (f.check == "missing_reference") {
			if (f.path.is_empty()) {
				note = true;
			} else {
				shown++;
			}
		}
	}
	CHECK(shown == 5);
	CHECK(note);
}

} //namespace TestProjectChecker

#endif // TOOLS_ENABLED
