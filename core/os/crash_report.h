/**************************************************************************/
/*  crash_report.h                                                        */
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

#include "core/string/ustring.h"
#include "core/templates/list.h"
#include "core/templates/vector.h"

#include <cstddef>
#include <cstdint>

// Local crash reports for the editor and for exported games.
//
// When the process crashes, the platform crash handler writes a plain text report to a folder
// on the machine it crashed on. Nothing is ever sent anywhere. The report holds the engine
// version, the system and GPU, a backtrace as `module+offset` (so it is useful even in release
// builds without symbols), the loaded modules with their build ids, and the last log lines.
//
// Everything the crash handler runs ("crash time" below) only uses fixed static buffers and plain
// system calls: it must not allocate, lock, or call into the engine in ways that can block.
// All other functions are for normal operation and may be called from any thread.
class CrashReport {
public:
	static constexpr int REPORT_FORMAT_VERSION = 1;

	enum Phase {
		PHASE_STARTUP,
		PHASE_RUNNING,
		PHASE_SHUTDOWN,
	};

	// Buffered report file writer. Crash time only: uses one static buffer, no allocation.
	class Writer {
		intptr_t handle = -1;
		char buffer[4096];
		size_t used = 0;
		bool is_mirrored = false;

	public:
		// Opens the file for writing (creating it exclusively). Returns false on failure.
		bool open(const char *p_utf8_path);
		bool is_open() const { return handle != -1; }
		intptr_t get_handle() const { return handle; }

		void write(const char *p_data, size_t p_len);
		void text(const char *p_text);
		void line(const char *p_text);
		void newline() { write("\n", 1); }
		void hex(uint64_t p_value, int p_min_digits = 1);
		void dec(int64_t p_value);
		// Writes a file path with the user's home folder and user name replaced.
		void path(const char *p_path);
		void field(const char *p_name, const char *p_value);
		void flush();
		void close();
	};

	// Normal operation.

	// Installs the log recorder and gathers what is known at process start. Safe to call twice.
	static void initialize();
	// The system, CPU, memory and command line. Needs the file system, so it is separate from initialize().
	static void update_system_info();
	// What is learned later during startup, once the project settings and the servers exist.
	static void set_gpu_info(const String &p_adapter, const String &p_vendor, const String &p_driver, const String &p_api_version, const String &p_rendering_method);
	static void set_project_info(const String &p_project_name, const String &p_mode, const String &p_display_driver);
	static void set_user_message(const String &p_message);
	static void set_max_reports(int p_max);
	// Folder the reports are written to. Created if needed; old reports beyond the limit are removed.
	static void set_report_directory(const String &p_dir);
	static String get_report_directory();
	static void set_enabled(bool p_enabled);
	static bool is_enabled();
	static void set_phase(Phase p_phase);
	// Remembers something that is likely to matter for a crash soon after, for example a GPU device loss.
	static void note_event(const char *p_text);

	// Replaces the home folder and the user name in a text with `~` and `<user>`.
	static String anonymize(const String &p_text);
	// Joins the command line for the report. The value of every argument whose name contains token, secret, password
	// or key (`--name=value` and `--name value`) becomes `<masked>`. User arguments (after `--`) are appended.
	static String mask_secret_arguments(const List<String> &p_args, const List<String> &p_user_args);
	// Reports in a folder, newest first. Only file names that this feature wrote.
	static Vector<String> list_reports(const String &p_dir);
	static String get_report_file_prefix();
	// Unix time of the newest report in the folder, or 0.
	static uint64_t get_newest_report_time(const String &p_dir);

	// Crash time.

	// True if a report should be written for a crash right now.
	static bool should_write_report();
	// Opens a new report file. Falls back to the temp folder, then gives up and returns false.
	static bool open_report(Writer &r_writer);
	// Title, time, process, uptime. The platform then writes the reason and the thread.
	static void write_banner(Writer &r_writer);
	// Engine, build, system, GPU, project, events before the crash.
	static void write_environment(Writer &r_writer);
	static void write_log_tail(Writer &r_writer);
	static void write_footer(Writer &r_writer);
	// While a mirror file is set, every line that is logged is also written to it (used for the
	// slow, unsafe second stage that adds symbols and script stacks after the safe report is done).
	static void set_mirror(intptr_t p_handle);
	static const char *get_report_path();
	static const char *get_user_message();
	// Executable path with the user's home folder already replaced.
	static const char *get_executable_path();
};
