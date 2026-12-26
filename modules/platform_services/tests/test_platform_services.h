/**************************************************************************/
/*  test_platform_services.h                                              */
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

#include "../platform_services.h"
#include "../platform_services_provider.h"

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/os.h"
#include "tests/test_macros.h"

namespace TestPlatformServices {

static Dictionary make_user(const String &p_id) {
	Dictionary u;
	u["id"] = p_id;
	u["display_name"] = p_id;
	return u;
}

TEST_CASE("[PlatformServices] Default provider acts like a PC with one local user") {
	PlatformServices *ps = PlatformServices::get_singleton();
	REQUIRE(ps != nullptr);
	ps->set_provider(Ref<PlatformServicesProvider>());

	CHECK(ps->is_default_provider());
	CHECK(ps->is_signed_in());
	CHECK(ps->get_primary_user_id() == "local");
	CHECK(ps->get_users().size() == 1);
	CHECK(ps->has_capability("controller_assignment"));
	CHECK(ps->has_capability("local_achievements"));
	CHECK(!ps->has_capability("presence"));

	const Dictionary limits = ps->get_save_limits();
	CHECK(int64_t(limits["max_slot_bytes"]) == -1);
	const Dictionary restr = ps->get_content_restrictions();
	CHECK(int(restr["age_limit"]) == -1);
	CHECK(bool(restr["chat_allowed"]));
	CHECK(ps->check_permission("online_play") == PlatformServices::PERMISSION_ALLOWED);
	CHECK(!ps->get_system_language().is_empty());
}

TEST_CASE("[PlatformServices] Users and controllers") {
	PlatformServices *ps = PlatformServices::get_singleton();
	ps->set_provider(Ref<PlatformServicesProvider>());

	ps->notify_user_signed_in(make_user("alice"));
	CHECK(ps->get_users().size() == 2);

	ps->assign_controller(7, "alice");
	CHECK(ps->get_controller_user(7) == "alice");
	CHECK(ps->get_user_controllers("alice").size() == 1);
	// Device 7 is not connected in the test, so it counts as lost until it appears.
	if (Input::get_singleton()) {
		CHECK(ps->is_controller_lost(7));
		CHECK(ps->is_pause_recommended());
	}

	ps->unassign_controller(7);
	CHECK(ps->get_controller_user(7).is_empty());
	CHECK(!ps->is_pause_recommended());

	ps->assign_controller(8, "alice");
	ps->notify_user_signed_out("alice");
	CHECK(ps->get_controller_user(8).is_empty());
	CHECK(ps->get_primary_user_id() == "local");
	ps->notify_user_signed_out("local");
	CHECK(!ps->is_signed_in());
	// Back to the default state for the other tests.
	ps->set_provider(Ref<PlatformServicesProvider>());
}

TEST_CASE("[PlatformServices] Suspend, resume and constrained") {
	PlatformServices *ps = PlatformServices::get_singleton();
	CHECK(!ps->is_suspended());
	ps->notify_suspend();
	CHECK(ps->is_suspended());
	ps->notify_suspend(); // A second call changes nothing.
	CHECK(ps->is_suspended());
	ps->notify_resume();
	CHECK(!ps->is_suspended());

	ps->notify_constrained(true);
	CHECK(ps->is_constrained());
	ps->notify_constrained(false);
	CHECK(!ps->is_constrained());
}

TEST_CASE("[PlatformServices] Local achievements never go back") {
	PlatformServices *ps = PlatformServices::get_singleton();
	ps->set_provider(Ref<PlatformServicesProvider>());

	ps->set_achievement_progress("test_ach_progress", 40.0f);
	ps->set_achievement_progress("test_ach_progress", 20.0f);
	ps->unlock_achievement("test_ach_unlock");

	bool found_progress = false;
	bool found_unlock = false;
	const TypedArray<Dictionary> list = ps->get_achievements();
	for (int i = 0; i < list.size(); i++) {
		const Dictionary e = list[i];
		if (e["id"] == Variant("test_ach_progress")) {
			found_progress = true;
			CHECK(float(e["percent"]) == doctest::Approx(40.0f));
			CHECK(!bool(e["unlocked"]));
		} else if (e["id"] == Variant("test_ach_unlock")) {
			found_unlock = true;
			CHECK(bool(e["unlocked"]));
		}
	}
	CHECK(found_progress);
	CHECK(found_unlock);
	// The test must not leave a file in the user folder.
	DirAccess::remove_absolute(OS::get_singleton()->get_user_data_dir().path_join("platform_services_achievements.json"));
}

} // namespace TestPlatformServices
