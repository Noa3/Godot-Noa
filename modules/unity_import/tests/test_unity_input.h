/**************************************************************************/
/*  test_unity_input.h                                                    */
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

#include "../unity_input.h"
#include "../unity_project.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestUnityInput {

static const char *INPUT_MANAGER_TEXT =
		"%YAML 1.1\n"
		"%TAG !u! tag:unity3d.com,2011:\n"
		"--- !u!13 &1\n"
		"InputManager:\n"
		"  m_ObjectHideFlags: 0\n"
		"  serializedVersion: 2\n"
		"  m_Axes:\n"
		"  - serializedVersion: 3\n"
		"    m_Name: Horizontal\n"
		"    descriptiveName: \n"
		"    descriptiveNegativeName: \n"
		"    negativeButton: left\n"
		"    positiveButton: right\n"
		"    altNegativeButton: a\n"
		"    altPositiveButton: d\n"
		"    gravity: 3\n"
		"    dead: 0.001\n"
		"    sensitivity: 3\n"
		"    snap: 1\n"
		"    invert: 0\n"
		"    type: 0\n"
		"    axis: 0\n"
		"    joyNum: 0\n"
		"  - serializedVersion: 3\n"
		"    m_Name: Mouse X\n"
		"    descriptiveName: \n"
		"    descriptiveNegativeName: \n"
		"    negativeButton: \n"
		"    positiveButton: \n"
		"    altNegativeButton: \n"
		"    altPositiveButton: \n"
		"    gravity: 0\n"
		"    dead: 0\n"
		"    sensitivity: 0.1\n"
		"    snap: 0\n"
		"    invert: 1\n"
		"    type: 1\n"
		"    axis: 0\n"
		"    joyNum: 0\n"
		"  - serializedVersion: 3\n"
		"    m_Name: Pad Look\n"
		"    descriptiveName: \n"
		"    descriptiveNegativeName: \n"
		"    negativeButton: \n"
		"    positiveButton: \n"
		"    altNegativeButton: \n"
		"    altPositiveButton: \n"
		"    gravity: 0\n"
		"    dead: 0.19\n"
		"    sensitivity: 1\n"
		"    snap: 0\n"
		"    invert: 0\n"
		"    type: 2\n"
		"    axis: 3\n"
		"    joyNum: 2\n";

TEST_CASE("[UnityInput] Input Manager axes keep every Unity field") {
	UnityInput::Result result;
	REQUIRE(UnityInput::convert_axes_text(INPUT_MANAGER_TEXT, result) == OK);
	REQUIRE(result.axes.size() == 3);

	const Dictionary horizontal = result.axes[0];
	CHECK(String(horizontal["name"]) == "Horizontal");
	CHECK(String(horizontal["negative_button"]) == "left");
	CHECK(String(horizontal["alt_positive_button"]) == "d");
	CHECK(double(horizontal["gravity"]) == doctest::Approx(3.0));
	CHECK(double(horizontal["dead"]) == doctest::Approx(0.001));
	CHECK(bool(horizontal["snap"]));
	CHECK_FALSE(bool(horizontal["invert"]));

	const Dictionary mouse = result.axes[1];
	CHECK(int(mouse["type"]) == 1);
	CHECK(bool(mouse["invert"]));
	CHECK(double(mouse["sensitivity"]) == doctest::Approx(0.1));
	CHECK(String(mouse["positive_button"]) == "");

	const Dictionary pad = result.axes[2];
	CHECK(int(pad["type"]) == 2);
	CHECK(int(pad["axis"]) == 3);
	CHECK(int(pad["joy_num"]) == 2);
}

TEST_CASE("[UnityInput] a file without an InputManager document is refused") {
	UnityInput::Result result;
	CHECK(UnityInput::convert_axes_text("%YAML 1.1\n--- !u!129 &1\nPlayerSettings:\n  productName: A\n", result) == ERR_PARSE_ERROR);
	CHECK(result.axes.is_empty());
}

TEST_CASE("[UnityInput] a converted project gets the axes and the action asset in project.godot") {
	const String dir = TestUtils::get_temp_path("unity_input_project");
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	da->make_dir_recursive(dir.path_join("Assets"));
	da->make_dir_recursive(dir.path_join("ProjectSettings"));
	const auto write = [](const String &p_path, const String &p_text) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(p_text);
	};
	write(dir.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.0.1f1\n");
	write(dir.path_join("ProjectSettings/InputManager.asset"), INPUT_MANAGER_TEXT);
	write(dir.path_join("Assets/Controls.inputactions"), "{}");

	REQUIRE(UnityProject::prepare_godot_project(dir) == OK);
	Ref<FileAccess> f = FileAccess::open(dir.path_join("project.godot"), FileAccess::READ);
	REQUIRE(f.is_valid());
	const String text = f->get_as_utf8_string();
	CHECK(text.contains("[input_manager]"));
	CHECK(text.contains("\"name\": \"Horizontal\""));
	CHECK(text.contains("[input_actions]"));
	CHECK(text.contains("project_actions=\"res://Assets/Controls.inputactions\""));

	// Two action assets and none of them called InputSystem_Actions: nothing is guessed.
	write(dir.path_join("Assets/Other.inputactions"), "{}");
	CHECK(UnityInput::find_project_actions(dir) == "");
	write(dir.path_join("Assets/InputSystem_Actions.inputactions"), "{}");
	CHECK(UnityInput::find_project_actions(dir) == "res://Assets/InputSystem_Actions.inputactions");

	da->change_dir(dir);
	da->erase_contents_recursive();
}

TEST_CASE("[UnityInput] the border of a single sprite is kept in project.godot") {
	const String dir = TestUtils::get_temp_path("unity_sprite_border_project");
	Ref<DirAccess> da = DirAccess::create(DirAccess::ACCESS_FILESYSTEM);
	da->make_dir_recursive(dir.path_join("Assets/My UI"));
	da->make_dir_recursive(dir.path_join("ProjectSettings"));
	const auto write = [](const String &p_path, const String &p_text) {
		Ref<FileAccess> f = FileAccess::open(p_path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(p_text);
	};
	write(dir.path_join("ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.0.1f1\n");
	write(dir.path_join("Assets/My UI/Frame.png"), "x");
	// Border (x, y, z, w) = left, bottom, right, top.
	write(dir.path_join("Assets/My UI/Frame.png.meta"), "fileFormatVersion: 2\nguid: aaaa\nTextureImporter:\n  spriteMode: 1\n  spriteBorder: {x: 90, y: 56, z: 89, w: 55}\n");
	write(dir.path_join("Assets/My UI/Plain.png"), "x");
	write(dir.path_join("Assets/My UI/Plain.png.meta"), "fileFormatVersion: 2\nguid: bbbb\nTextureImporter:\n  spriteMode: 1\n  spriteBorder: {x: 0, y: 0, z: 0, w: 0}\n");

	REQUIRE(UnityProject::prepare_godot_project(dir) == OK);
	Ref<FileAccess> f = FileAccess::open(dir.path_join("project.godot"), FileAccess::READ);
	REQUIRE(f.is_valid());
	const String text = f->get_as_utf8_string();
	CHECK(text.contains("sprite_borders={\"res://Assets/My UI/Frame.png\": [90, 55, 89, 56]}")); // left, top, right, bottom
	CHECK_FALSE(text.contains("Plain.png"));

	da->change_dir(dir);
	da->erase_contents_recursive();
}

} // namespace TestUnityInput
