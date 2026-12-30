/**************************************************************************/
/*  test_godot_noa_strip_unused.cpp                                       */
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

TEST_FORCE_LINK(test_godot_noa_strip_unused)

#ifdef TOOLS_ENABLED

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "editor/export/godot_noa_strip_unused.h"
#include "tests/test_utils.h"

namespace TestGodotNoaStripUnused {

static String player_cs_path;

// "res://Player.cs" is read from a temporary file, everything else is empty.
static String _read(const String &p_path, GodotNoaStripUnused::Input::ReadKind &r_kind) {
	r_kind = GodotNoaStripUnused::Input::READ_OK;
	if (p_path == "res://Player.cs") {
		return GodotNoaStripUnused::read_file_text(player_cs_path, r_kind);
	}
	return String();
}

static GodotNoaStripUnused::Result _analyze_player(const String &p_source) {
	player_cs_path = TestUtils::get_temp_path("strip_unused_cs/Player.cs");
	REQUIRE(DirAccess::make_dir_recursive_absolute(player_cs_path.get_base_dir()) == OK);
	{
		Ref<FileAccess> f = FileAccess::open(player_cs_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(p_source);
	}

	GodotNoaStripUnused::Input input;
	input.read_text = _read;
	input.strip_scripts = false;
	input.strip_files = true;
	input.files.push_back("res://Player.cs");
	input.files.push_back("res://data/level1.tscn");
	input.files.push_back("res://data/verbatim.tscn");
	input.files.push_back("res://data/lvl_2.tscn");
	input.files.push_back("res://data/unused.tscn");
	input.root_paths.push_back("res://Player.cs");
	return GodotNoaStripUnused::analyze(input);
}

TEST_CASE("[Editor][StripUnused] A C# file is read as text: res:// paths in its string literals are kept") {
	const GodotNoaStripUnused::Result result = _analyze_player(
			"using Godot;\n"
			"public partial class Player : Node\n"
			"{\n"
			"\tpublic override void _Ready()\n"
			"\t{\n"
			"\t\tvar level = GD.Load<PackedScene>(\"res://data/level1.tscn\");\n"
			"\t\tvar other = ResourceLoader.Load(@\"res://data/verbatim.tscn\");\n"
			"\t\tvar next = GD.Load<PackedScene>($\"res://data/lvl_{n}.tscn\");\n"
			"\t}\n"
			"}\n");

	CHECK(result.kept.has("res://data/level1.tscn"));
	CHECK(result.kept.has("res://data/verbatim.tscn"));
	CHECK(result.kept.has("res://data/lvl_2.tscn"));
	CHECK_FALSE(result.kept.has("res://data/unused.tscn"));
	CHECK(result.stripped_files.has("res://data/unused.tscn"));
	CHECK_FALSE(result.unknown_targets);
	CHECK(result.dynamic_load_notes.is_empty());
}

TEST_CASE("[Editor][StripUnused] A C# load of a variable is followed like in GDScript, a computed one is reported") {
	GodotNoaStripUnused::Result result = _analyze_player(
			"public partial class Player : Node\n"
			"{\n"
			"\tconst string ScenePath = \"res://data/level1.tscn\";\n"
			"\tvoid A() { GD.Load<PackedScene>(ScenePath); }\n"
			"}\n");
	CHECK(result.kept.has("res://data/level1.tscn"));
	CHECK_FALSE(result.unknown_targets);
	CHECK(result.variable_load_scripts.size() == 1);

	// The path is made while the game runs: what is loaded cannot be known, so leaving files out is only a guess.
	result = _analyze_player(
			"public partial class Player : Node\n"
			"{\n"
			"\tvoid A() { GD.Load<PackedScene>(MakePath(3)); }\n"
			"}\n");
	CHECK(result.unknown_targets);
	CHECK(result.dynamic_load_notes.size() == 1);

	// A method of the game that happens to be called Load is not the engine's loader.
	result = _analyze_player(
			"public partial class Player : Node\n"
			"{\n"
			"\tvoid A() { Load(MakePath(3)); SaveGame.Load(MakePath(4)); }\n"
			"}\n");
	CHECK_FALSE(result.unknown_targets);
}

} // namespace TestGodotNoaStripUnused

#endif // TOOLS_ENABLED
