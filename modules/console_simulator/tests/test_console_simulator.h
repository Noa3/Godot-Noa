/**************************************************************************/
/*  test_console_simulator.h                                              */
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

#include "../console_profile.h"

#include "core/io/file_access.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestConsoleSimulator {

TEST_CASE("[ConsoleSimulator] Display modes and timeline entries are parsed") {
	ConsoleProfile::DisplayMode m;
	CHECK(ConsoleProfile::parse_display_mode("1920x1080@60", m));
	CHECK(m.size == Size2i(1920, 1080));
	CHECK(m.fps == 60);
	CHECK(ConsoleProfile::parse_display_mode(" 1280X720 ", m));
	CHECK(m.fps == 60);
	CHECK(!ConsoleProfile::parse_display_mode("1920", m));
	CHECK(!ConsoleProfile::parse_display_mode("10x10@60", m));
	CHECK(!ConsoleProfile::parse_display_mode("1920x1080@0", m));
	CHECK(!ConsoleProfile::parse_display_mode("axb@60", m));

	ConsoleProfile::TimelineEvent e;
	CHECK(ConsoleProfile::parse_timeline_entry("3.5:suspend", e));
	CHECK(e.time == doctest::Approx(3.5));
	CHECK(e.action == "suspend");
	CHECK(ConsoleProfile::parse_timeline_entry("1:display_mode:1", e));
	CHECK(e.argument == "1");
	CHECK(!ConsoleProfile::parse_timeline_entry("suspend", e));
	CHECK(!ConsoleProfile::parse_timeline_entry("2:nonsense", e));
	CHECK(!ConsoleProfile::parse_timeline_entry("-1:suspend", e));
}

TEST_CASE("[ConsoleSimulator] Built-in profiles") {
	const Vector<String> names = ConsoleProfile::get_builtin_names();
	CHECK(names.size() == 3);
	for (const String &n : names) {
		ConsoleProfile p;
		CHECK(ConsoleProfile::get_builtin(n, p));
		CHECK(p.name == n);
		CHECK(p.controller_only);
		CHECK(!p.display_modes.is_empty());
		CHECK(p.memory_limit_mb > 0);
	}
	ConsoleProfile p;
	CHECK(!ConsoleProfile::get_builtin("not_a_profile", p));
	String message;
	CHECK(ConsoleProfile::resolve("not_a_profile", p, message) == ERR_DOES_NOT_EXIST);
	CHECK(message.contains("home_like"));
}

TEST_CASE("[ConsoleSimulator] Profile file") {
	const String path = TestUtils::get_temp_path("console_profile_test.cfg");
	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string(R"([simulator]
name="mine"
virtual_controller=false
timeline=PackedStringArray("2:resume", "1:suspend")

[display]
modes=PackedStringArray("1280x720@30")
safe_area_percent=85.0

[memory]
limit_mb=512
action="quit"

[users]
count=3

[services]
denied_permissions=PackedStringArray("chat", "voice")
age_limit=12
)");
	}
	ConsoleProfile p;
	String message;
	REQUIRE(ConsoleProfile::resolve(path, p, message) == OK);
	CHECK(p.name == "mine");
	CHECK(!p.virtual_controller);
	CHECK(p.memory_limit_mb == 512);
	CHECK(p.memory_action == ConsoleProfile::MEMORY_QUIT);
	CHECK(p.user_count == 3);
	CHECK(p.safe_area_percent == doctest::Approx(85.0f));
	CHECK(p.denied_permissions.has("voice"));
	CHECK(p.age_limit == 12);
	REQUIRE(p.timeline.size() == 2);
	CHECK(p.timeline[0].action == "suspend"); // Sorted by time.
	CHECK(p.timeline[1].action == "resume");

	{
		Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
		f->store_string("[display]\nmodes=PackedStringArray(\"wide\")\n");
	}
	CHECK(ConsoleProfile::resolve(path, p, message) == ERR_INVALID_DATA);
	CHECK(message.contains("wide"));
	DirAccess::remove_absolute(path);
}

} // namespace TestConsoleSimulator
