/**************************************************************************/
/*  test_crash_report.cpp                                               */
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

TEST_FORCE_LINK(test_crash_report)

#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/os/crash_report.h"
#include "core/os/os.h"

namespace TestCrashReport {

static String make_temp_dir(const String &p_name) {
	const String dir = OS::get_singleton()->get_cache_path().path_join("crash_report_test_" + p_name + "_" + itos(OS::get_singleton()->get_process_id()));
	DirAccess::make_dir_recursive_absolute(dir);
	return dir;
}

static void remove_dir(const String &p_dir) {
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_valid()) {
		for (const String &file : da->get_files()) {
			da->remove(file);
		}
	}
	DirAccess::remove_absolute(p_dir);
}

TEST_CASE("[CrashReport] The home folder is hidden in texts and paths") {
	CrashReport::initialize();
#ifdef WINDOWS_ENABLED
	const String home = OS::get_singleton()->get_environment("USERPROFILE").replace("\\", "/");
#else
	const String home = OS::get_singleton()->get_environment("HOME");
#endif
	if (home.length() < 3) {
		return;
	}
	CHECK(CrashReport::anonymize(home + "/projects/game.pck") == "~/projects/game.pck");
	CHECK(CrashReport::anonymize("opened " + home + "/a and " + home + "/b") == "opened ~/a and ~/b");
	CHECK(CrashReport::anonymize("nothing to hide here") == "nothing to hide here");
}

TEST_CASE("[CrashReport] Secret values in the command line are masked") {
	List<String> args;
	args.push_back("--editor");
	args.push_back("--remote-control-token=abc==");
	args.push_back("--mcp-client-secret");
	args.push_back("hunter2");
	args.push_back("--aw-e2e-token");
	args.push_back("tok");
	args.push_back("--Password=pw");
	args.push_back("--path");
	args.push_back("/some/project");
	args.push_back("--api-key");
	args.push_back("--verbose");
	List<String> user_args;
	user_args.push_back("--client-token=xyz");
	user_args.push_back("plain");

	const String masked = CrashReport::mask_secret_arguments(args, user_args);
	CHECK(masked == "--editor --remote-control-token=<masked> --mcp-client-secret <masked> --aw-e2e-token <masked> --Password=<masked> --path /some/project --api-key --verbose -- --client-token=<masked> plain");
	CHECK(!masked.contains("hunter2"));
	CHECK(!masked.contains("abc"));
	CHECK(CrashReport::mask_secret_arguments(List<String>(), List<String>()).is_empty());
}

TEST_CASE("[CrashReport] A report holds the engine, the events and the last log lines") {
	CrashReport::initialize();
	const String dir = make_temp_dir("report");
	CrashReport::set_report_directory(dir);
	CrashReport::set_enabled(true);
	CrashReport::set_gpu_info("Test GPU 9000", "Test Vendor", "vulkan", "1.3.0", "forward_plus");

	print_line("crash report test line one");
	ERR_PRINT("crash report test error line");
	CrashReport::note_event("test event: the GPU did something odd");

	CrashReport::Writer writer;
	REQUIRE(CrashReport::should_write_report());
	REQUIRE(CrashReport::open_report(writer));
	const String path = String::utf8(CrashReport::get_report_path());
	CrashReport::write_banner(writer);
	writer.text("Reason: test ");
	writer.hex(0xdeadbeef, 12);
	writer.text(" ");
	writer.dec(-42);
	writer.newline();
	CrashReport::write_environment(writer);
	CrashReport::write_log_tail(writer);
	CrashReport::write_footer(writer);
	writer.close();

	CHECK(path.begins_with(dir));
	const String text = FileAccess::get_file_as_string(path);
	CHECK(text.contains("GodotN crash report"));
	CHECK(text.contains("Reason: test 0x0000deadbeef -42"));
	CHECK(text.contains("Engine: "));
	CHECK(text.contains("GPU: Test GPU 9000"));
	CHECK(text.contains("Renderer: forward_plus"));
	CHECK(text.contains("test event: the GPU did something odd"));
	CHECK(text.contains("crash report test line one"));
	CHECK(text.contains("! ERROR: crash report test error line"));
	CHECK(text.ends_with("-- END OF REPORT --\n"));

	const Vector<String> reports = CrashReport::list_reports(dir);
	CHECK(reports.size() == 1);

	remove_dir(dir);
}

TEST_CASE("[CrashReport] Only the newest reports are kept") {
	CrashReport::initialize();
	const String dir = make_temp_dir("prune");
	for (int i = 1; i <= 5; i++) {
		Ref<FileAccess> f = FileAccess::open(dir.path_join(vformat("crash_20261229-00000%d_1.txt", i)), FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("x");
	}
	Ref<FileAccess> other = FileAccess::open(dir.path_join("notes.txt"), FileAccess::WRITE);
	other->store_string("not a report");
	other.unref();

	CrashReport::set_max_reports(3);
	CrashReport::set_report_directory(dir);
	const Vector<String> reports = CrashReport::list_reports(dir);
	// One place is left free for the report of the run that is starting.
	REQUIRE(reports.size() == 2);
	CHECK(reports[0] == "crash_20261229-000005_1.txt"); // Newest first.
	CHECK(reports[1] == "crash_20261229-000004_1.txt");
	CHECK(FileAccess::exists(dir.path_join("notes.txt")));

	CrashReport::set_max_reports(20);
	remove_dir(dir);
}

TEST_CASE("[CrashReport] A switched off report neither creates the folder nor deletes old reports") {
	CrashReport::initialize();
	const String base = make_temp_dir("off");
	const String missing = base.path_join("crash_reports");
	CrashReport::set_enabled(false);
	CrashReport::set_report_directory(missing);
	CHECK_FALSE(DirAccess::dir_exists_absolute(missing));
	CHECK_FALSE(CrashReport::should_write_report());

	for (int i = 1; i <= 5; i++) {
		Ref<FileAccess> f = FileAccess::open(base.path_join(vformat("crash_20261229-00000%d_1.txt", i)), FileAccess::WRITE);
		REQUIRE(f.is_valid());
		f->store_string("x");
	}
	CrashReport::set_max_reports(3);
	CrashReport::set_report_directory(base);
	CHECK(CrashReport::list_reports(base).size() == 5);

	CrashReport::set_enabled(true);
	CrashReport::set_report_directory(missing);
	CHECK(DirAccess::dir_exists_absolute(missing));

	CrashReport::set_max_reports(20);
	remove_dir(missing);
	remove_dir(base);
}

TEST_CASE("[CrashReport] No report is written while it is switched off") {
	CrashReport::initialize();
	CrashReport::set_enabled(false);
	CHECK_FALSE(CrashReport::should_write_report());
	CrashReport::set_enabled(true);
}

} // namespace TestCrashReport
