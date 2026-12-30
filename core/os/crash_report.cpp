/**************************************************************************/
/*  crash_report.cpp                                                      */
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

#include "crash_report.h"

#include "core/config/engine.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/logger.h"
#include "core/os/os.h"
#include "core/version.h"

#include <atomic>
#include <cerrno>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>

#ifdef WINDOWS_ENABLED
// Implemented in platform/windows/crash_handler_windows_report.cpp, so that this file does not need <windows.h>.
intptr_t crash_report_os_open(const char *p_utf8_path);
void crash_report_os_write(intptr_t p_handle, const void *p_data, size_t p_len);
void crash_report_os_close(intptr_t p_handle);
bool crash_report_os_temp_dir(char *r_dir, size_t p_size);
uint64_t crash_report_os_process_id();
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

constexpr size_t LOG_RING_SIZE = 64 * 1024;
constexpr size_t LOG_LINE_MAX = 1024;
constexpr int EVENT_SLOTS = 16;
constexpr size_t EVENT_LENGTH = 200;
constexpr int MASK_COUNT = 8;
constexpr size_t MASK_LENGTH = 300;

struct Info {
	char engine[192] = {};
	char build[160] = {};
	char exe[600] = {};
	char cmdline[600] = {};
	char os_name[240] = {};
	char cpu[180] = {};
	char memory[100] = {};
	char display[100] = {};
	char gpu_adapter[240] = {};
	char gpu_vendor[100] = {};
	char gpu_driver[160] = {};
	char gpu_api[160] = {};
	char gpu_method[100] = {};
	char project[240] = {};
	char mode[60] = {};
	char message[500] = {};
};

struct Mask {
	char text[MASK_LENGTH] = {};
	size_t length = 0;
	const char *replacement = "~";
};

Info info;
Mask masks[MASK_COUNT];
int mask_count = 0;

char report_dir[1024] = {};
char report_path[1280] = {};
std::atomic<bool> enabled{ true };
std::atomic<int> phase{ CrashReport::PHASE_STARTUP };
std::atomic<intptr_t> mirror_handle{ -1 };
time_t start_time = 0;
bool initialized = false;
int max_reports = 20;

char log_ring[LOG_RING_SIZE];
std::atomic<uint64_t> log_head{ 0 };

char events[EVENT_SLOTS][EVENT_LENGTH];
std::atomic<uint32_t> event_head{ 0 };

// Copies text into a fixed buffer, as one line of printable UTF-8, truncating if needed.
void copy_line(char *r_dest, size_t p_size, const char *p_src) {
	size_t i = 0;
	for (; p_src && p_src[i] && i + 1 < p_size; i++) {
		const unsigned char c = (unsigned char)p_src[i];
		r_dest[i] = (c < 0x20 || c == 0x7f) ? ' ' : (char)c;
	}
	r_dest[i] = 0;
}

void copy_string(char *r_dest, size_t p_size, const String &p_src) {
	const CharString utf8 = p_src.utf8();
	copy_line(r_dest, p_size, utf8.get_data());
}

void os_write(intptr_t p_handle, const void *p_data, size_t p_len) {
#ifdef WINDOWS_ENABLED
	crash_report_os_write(p_handle, p_data, p_len);
#else
	const char *ptr = (const char *)p_data;
	while (p_len > 0) {
		const ssize_t n = ::write((int)p_handle, ptr, p_len);
		if (n < 0) {
			if (errno == EINTR) {
				continue;
			}
			return;
		}
		ptr += n;
		p_len -= (size_t)n;
	}
#endif
}

bool char_equals(char p_a, char p_b) {
#ifdef WINDOWS_ENABLED
	if (p_a == '\\') {
		p_a = '/';
	}
	if (p_b == '\\') {
		p_b = '/';
	}
	if (p_a >= 'A' && p_a <= 'Z') {
		p_a += 'a' - 'A';
	}
	if (p_b >= 'A' && p_b <= 'Z') {
		p_b += 'a' - 'A';
	}
#endif
	return p_a == p_b;
}

// Number of bytes at the start of the path that a mask covers, or 0. The mask must end at a path boundary.
size_t mask_match_length(const char *p_path) {
	for (int i = 0; i < mask_count; i++) {
		const Mask &m = masks[i];
		size_t j = 0;
		while (j < m.length && p_path[j] && char_equals(p_path[j], m.text[j])) {
			j++;
		}
		if (j == m.length) {
			const char next = p_path[j];
			if (next == 0 || next == '/' || next == '\\') {
				return j;
			}
		}
	}
	return 0;
}

void add_mask(const String &p_text, const char *p_replacement) {
	String text = p_text;
	while (text.length() > 1 && (text.ends_with("/") || text.ends_with("\\"))) {
		text = text.substr(0, text.length() - 1);
	}
	if (text.length() < 3 || mask_count >= MASK_COUNT) {
		return;
	}
	const CharString utf8 = text.utf8();
	if (utf8.length() >= (int)MASK_LENGTH) {
		return;
	}
	for (int i = 0; i < mask_count; i++) {
		if (strcmp(masks[i].text, utf8.get_data()) == 0) {
			return;
		}
	}
	Mask &m = masks[mask_count++];
	memcpy(m.text, utf8.get_data(), utf8.length() + 1);
	m.length = utf8.length();
	m.replacement = p_replacement;
}

// Civil date from a day count since 1970-01-01 (public domain algorithm by Howard Hinnant).
void civil_from_days(int64_t p_days, int64_t &r_year, int &r_month, int &r_day) {
	p_days += 719468;
	const int64_t era = (p_days >= 0 ? p_days : p_days - 146096) / 146097;
	const int64_t doe = p_days - era * 146097;
	const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
	const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
	const int64_t mp = (5 * doy + 2) / 153;
	r_day = (int)(doy - (153 * mp + 2) / 5 + 1);
	r_month = (int)(mp < 10 ? mp + 3 : mp - 9);
	r_year = yoe + era * 400 + (r_month <= 2 ? 1 : 0);
}

void format_utc_time(time_t p_time, char *r_text, size_t p_size, bool p_for_file_name) {
	const int64_t t = (int64_t)p_time;
	const int64_t days = t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
	const int64_t secs = t - days * 86400;
	int64_t year;
	int month, day;
	civil_from_days(days, year, month, day);
	if (p_for_file_name) {
		snprintf(r_text, p_size, "%04d%02d%02d-%02d%02d%02d", (int)year, month, day, (int)(secs / 3600), (int)((secs / 60) % 60), (int)(secs % 60));
	} else {
		snprintf(r_text, p_size, "%04d-%02d-%02d %02d:%02d:%02d", (int)year, month, day, (int)(secs / 3600), (int)((secs / 60) % 60), (int)(secs % 60));
	}
}

uint64_t get_process_id() {
#ifdef WINDOWS_ENABLED
	return crash_report_os_process_id();
#else
	return (uint64_t)getpid();
#endif
}

const char *get_phase_name(int p_phase) {
	switch (p_phase) {
		case CrashReport::PHASE_STARTUP:
			return "startup";
		case CrashReport::PHASE_RUNNING:
			return "running";
		case CrashReport::PHASE_SHUTDOWN:
			return "shutdown";
	}
	return "unknown";
}

// Remembers the last log lines in a fixed ring, so that a crash report can show what happened just before.
class CrashLogger : public Logger {
public:
	virtual void logv(const char *p_format, va_list p_list, bool p_err) override _PRINTF_FORMAT_ATTRIBUTE_2_0;
};

void CrashLogger::logv(const char *p_format, va_list p_list, bool p_err) {
	char raw[LOG_LINE_MAX];
	va_list copy;
	va_copy(copy, p_list);
	vsnprintf(raw, sizeof(raw), p_format, copy);
	va_end(copy);

	// Drop terminal escape sequences and other control characters.
	char clean[LOG_LINE_MAX + 8];
	size_t len = 0;
	for (size_t i = 0; raw[i] && len < LOG_LINE_MAX - 2; i++) {
		const unsigned char c = (unsigned char)raw[i];
		if (c == 0x1b) {
			while (raw[i + 1] && !((raw[i + 1] >= 'A' && raw[i + 1] <= 'Z') || (raw[i + 1] >= 'a' && raw[i + 1] <= 'z'))) {
				i++;
			}
			if (raw[i + 1]) {
				i++;
			}
			continue;
		}
		if (c < 0x20 && c != '\n' && c != '\t') {
			continue;
		}
		clean[len++] = (char)c;
	}
	while (len > 0 && clean[len - 1] == '\n') {
		len--;
	}
	clean[len] = 0;
	if (len == 0) {
		return;
	}

	// Mask the user's home folder. Only touch the text if it can contain one.
	bool needs_mask = false;
	for (int i = 0; i < mask_count && !needs_mask; i++) {
		if (strstr(clean, masks[i].text)) {
			needs_mask = true;
		}
	}
#ifdef WINDOWS_ENABLED
	needs_mask = needs_mask || mask_count > 0;
#endif
	if (needs_mask) {
		const String masked = CrashReport::anonymize(String::utf8(clean, (int)len));
		const CharString utf8 = masked.utf8();
		len = MIN((size_t)utf8.length(), LOG_LINE_MAX);
		memcpy(clean, utf8.get_data(), len);
	}
	clean[len++] = '\n';

	// Lines that went to the error output start with "! " in the ring.
	const size_t prefix = p_err ? 2 : 0;
	const uint64_t pos = log_head.fetch_add(len + prefix);
	if (p_err) {
		log_ring[pos % LOG_RING_SIZE] = '!';
		log_ring[(pos + 1) % LOG_RING_SIZE] = ' ';
	}
	for (size_t i = 0; i < len; i++) {
		log_ring[(pos + prefix + i) % LOG_RING_SIZE] = clean[i];
	}

	const intptr_t mirror = mirror_handle.load();
	if (mirror != -1) {
		os_write(mirror, clean, len);
	}
}

} // namespace

// Writer.

bool CrashReport::Writer::open(const char *p_utf8_path) {
#ifdef WINDOWS_ENABLED
	handle = crash_report_os_open(p_utf8_path);
#else
	handle = ::open(p_utf8_path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
#endif
	used = 0;
	return handle != -1;
}

void CrashReport::Writer::write(const char *p_data, size_t p_len) {
	if (handle == -1) {
		return;
	}
	while (p_len > 0) {
		const size_t room = sizeof(buffer) - used;
		const size_t n = p_len < room ? p_len : room;
		memcpy(buffer + used, p_data, n);
		used += n;
		p_data += n;
		p_len -= n;
		if (used == sizeof(buffer)) {
			flush();
		}
	}
}

void CrashReport::Writer::text(const char *p_text) {
	if (p_text) {
		write(p_text, strlen(p_text));
	}
}

void CrashReport::Writer::line(const char *p_text) {
	text(p_text);
	newline();
}

void CrashReport::Writer::hex(uint64_t p_value, int p_min_digits) {
	char digits[20];
	int n = 0;
	do {
		digits[n++] = "0123456789abcdef"[p_value & 15];
		p_value >>= 4;
	} while (p_value && n < 16);
	char out[20];
	int len = 0;
	out[len++] = '0';
	out[len++] = 'x';
	for (int i = n; i < p_min_digits && len < 18; i++) {
		out[len++] = '0';
	}
	while (n > 0) {
		out[len++] = digits[--n];
	}
	write(out, len);
}

void CrashReport::Writer::dec(int64_t p_value) {
	char digits[24];
	int n = 0;
	uint64_t v = p_value < 0 ? (uint64_t)(-(p_value + 1)) + 1 : (uint64_t)p_value;
	do {
		digits[n++] = (char)('0' + v % 10);
		v /= 10;
	} while (v && n < 22);
	char out[26];
	int len = 0;
	if (p_value < 0) {
		out[len++] = '-';
	}
	while (n > 0) {
		out[len++] = digits[--n];
	}
	write(out, len);
}

void CrashReport::Writer::path(const char *p_path) {
	if (!p_path) {
		return;
	}
	const size_t covered = mask_match_length(p_path);
	if (covered > 0) {
		text("~");
		text(p_path + covered);
	} else {
		text(p_path);
	}
}

void CrashReport::Writer::field(const char *p_name, const char *p_value) {
	if (!p_value || !p_value[0]) {
		return;
	}
	text(p_name);
	text(": ");
	line(p_value);
}

void CrashReport::Writer::flush() {
	if (handle != -1 && used > 0) {
		os_write(handle, buffer, used);
	}
	used = 0;
}

void CrashReport::Writer::close() {
	flush();
	if (handle == -1) {
		return;
	}
#ifdef WINDOWS_ENABLED
	crash_report_os_close(handle);
#else
	::close((int)handle);
#endif
	handle = -1;
}

// Normal operation.

void CrashReport::initialize() {
	if (initialized) {
		return;
	}
	initialized = true;
	start_time = time(nullptr);

	// Which text to hide from the report: the home folder and the user name inside the usual user folders.
	OS *os = OS::get_singleton();
	if (os) {
#ifdef WINDOWS_ENABLED
		const String home = os->get_environment("USERPROFILE");
		const String user = os->get_environment("USERNAME");
#else
		const String home = os->get_environment("HOME");
		String user = os->get_environment("USER");
		if (user.is_empty()) {
			user = os->get_environment("LOGNAME");
		}
#endif
		add_mask(home, "~");
		add_mask(home.replace("\\", "/"), "~");
		add_mask(home.replace("/", "\\"), "~");
		if (user.length() >= 2) {
			add_mask("/home/" + user, "~");
			add_mask("/Users/" + user, "~");
			add_mask("C:/Users/" + user, "~");
			add_mask("C:\\Users\\" + user, "~");
		}
	}

	copy_line(info.engine, sizeof(info.engine), GODOT_VERSION_FULL_NAME);
	if (!String(GODOT_VERSION_HASH).is_empty()) {
		char tmp[sizeof(info.engine) + 80];
		snprintf(tmp, sizeof(tmp), "%s (%s)", info.engine, GODOT_VERSION_HASH);
		copy_line(info.engine, sizeof(info.engine), tmp);
	}

	const char *kind =
#ifdef TOOLS_ENABLED
			"editor";
#elif defined(DEBUG_ENABLED)
			"template_debug";
#else
			"template_release";
#endif
	char build[sizeof(info.build)];
	// The engine singleton does not exist yet when this runs, so the architecture is named here.
	const char *arch =
#if defined(__x86_64) || defined(__x86_64__) || defined(__amd64__) || defined(_M_X64)
			"x86_64";
#elif defined(__i386) || defined(__i386__) || defined(_M_IX86)
			"x86_32";
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
			"arm64";
#elif defined(__arm__) || defined(_M_ARM)
			"arm32";
#elif defined(__riscv)
			"riscv";
#elif defined(__powerpc64__)
			"ppc64";
#else
			"unknown";
#endif
	snprintf(build, sizeof(build), "%s, %s%s%s", kind, arch,
#ifdef REAL_T_IS_DOUBLE
			", double precision",
#else
			"",
#endif
#ifdef DEV_ENABLED
			", dev build"
#else
			""
#endif
	);
	copy_line(info.build, sizeof(info.build), build);

	if (os) {
		copy_string(info.exe, sizeof(info.exe), anonymize(os->get_executable_path()));
		// Where reports go until the project is known. Not created yet: a game that never crashes
		// should not leave editor folders behind.
		copy_string(report_dir, sizeof(report_dir), os->get_data_path().path_join(os->get_godot_dir_name()).path_join("crash_reports").replace("\\", "/"));
	}

	if (os) {
		os->add_logger(memnew(CrashLogger));
	}
}

void CrashReport::update_system_info() {
	OS *os = OS::get_singleton();
	if (!os) {
		return;
	}
	// These read files, so they can only run once the file system is up (after OS::initialize()).
	copy_string(info.os_name, sizeof(info.os_name), os->get_name() + " " + os->get_version() + (os->get_distribution_name().is_empty() ? String() : " (" + os->get_distribution_name() + ")"));
	copy_string(info.cpu, sizeof(info.cpu), os->get_processor_name() + ", " + itos(os->get_processor_count()) + " threads");
	const Dictionary mem = os->get_memory_info();
	if (mem.has("physical") && int64_t(mem["physical"]) > 0) {
		snprintf(info.memory, sizeof(info.memory), "%d MiB physical", (int)(int64_t(mem["physical"]) / (1024 * 1024)));
	}
	const List<String> user_args = os->get_cmdline_user_args();
	copy_string(info.cmdline, sizeof(info.cmdline), anonymize(mask_secret_arguments(os->get_cmdline_args(), user_args)));
}

// A name that looks like it carries a secret: --remote-control-token, --mcp-client-secret, --password, --api-key, ...
static bool is_secret_argument_name(const String &p_name) {
	const String name = p_name.to_lower();
	return name.contains("token") || name.contains("secret") || name.contains("password") || name.contains("key");
}

String CrashReport::mask_secret_arguments(const List<String> &p_args, const List<String> &p_user_args) {
	String ret;
	for (int pass = 0; pass < 2; pass++) {
		const List<String> &list = pass == 0 ? p_args : p_user_args;
		if (pass == 1 && !list.is_empty()) {
			ret += " --";
		}
		bool mask_next = false;
		for (const String &arg : list) {
			String shown = arg;
			if (mask_next && !arg.begins_with("-")) {
				shown = "<masked>"; // "--name value" form.
				mask_next = false;
			} else if (arg.begins_with("-")) {
				const int eq = arg.find_char('=');
				const String name = eq >= 0 ? arg.left(eq) : arg;
				mask_next = false;
				if (is_secret_argument_name(name)) {
					if (eq >= 0) {
						shown = name + "=<masked>"; // "--name=value" form.
					} else {
						mask_next = true;
					}
				}
			} else {
				mask_next = false;
			}
			ret += " " + shown;
		}
	}
	return ret.strip_edges();
}

void CrashReport::set_report_directory(const String &p_dir) {
	if (p_dir.is_empty()) {
		return;
	}
	String dir = p_dir.replace("\\", "/");
	copy_string(report_dir, sizeof(report_dir), dir);
	if (!enabled.load()) {
		// No report will be written, so do not create the folder and do not delete old reports.
		return;
	}
	DirAccess::make_dir_recursive_absolute(dir);

	// Keep the newest reports only, with room for the one this run may still write (nothing can be deleted safely at
	// crash time), so the folder never holds more than max_reports files.
	Vector<String> reports = list_reports(dir);
	for (int i = max_reports - 1; i < reports.size(); i++) {
		DirAccess::remove_absolute(dir.path_join(reports[i]));
	}
}

String CrashReport::get_report_directory() {
	return String::utf8(report_dir);
}

void CrashReport::set_enabled(bool p_enabled) {
	enabled.store(p_enabled);
}

bool CrashReport::is_enabled() {
	return enabled.load();
}

void CrashReport::set_phase(Phase p_phase) {
	phase.store(p_phase);
}

void CrashReport::set_gpu_info(const String &p_adapter, const String &p_vendor, const String &p_driver, const String &p_api_version, const String &p_rendering_method) {
	copy_string(info.gpu_adapter, sizeof(info.gpu_adapter), p_adapter);
	copy_string(info.gpu_vendor, sizeof(info.gpu_vendor), p_vendor);
	copy_string(info.gpu_driver, sizeof(info.gpu_driver), p_driver);
	copy_string(info.gpu_api, sizeof(info.gpu_api), p_api_version);
	copy_string(info.gpu_method, sizeof(info.gpu_method), p_rendering_method);
}

void CrashReport::set_project_info(const String &p_project_name, const String &p_mode, const String &p_display_driver) {
	copy_string(info.project, sizeof(info.project), p_project_name);
	copy_string(info.mode, sizeof(info.mode), p_mode);
	copy_string(info.display, sizeof(info.display), p_display_driver);
}

void CrashReport::set_user_message(const String &p_message) {
	copy_string(info.message, sizeof(info.message), p_message);
}

void CrashReport::set_max_reports(int p_max) {
	max_reports = MAX(p_max, 1);
}

void CrashReport::note_event(const char *p_text) {
	const uint32_t slot = event_head.fetch_add(1) % EVENT_SLOTS;
	char line[EVENT_LENGTH];
	snprintf(line, sizeof(line), "[+%ds] %s", (int)(time(nullptr) - start_time), p_text);
	copy_line(events[slot], EVENT_LENGTH, line);
}

String CrashReport::anonymize(const String &p_text) {
	String ret = p_text;
	for (int i = 0; i < mask_count; i++) {
		const String mask = String::utf8(masks[i].text);
#ifdef WINDOWS_ENABLED
		ret = ret.replacen(mask, masks[i].replacement);
#else
		ret = ret.replace(mask, masks[i].replacement);
#endif
	}
	return ret;
}

String CrashReport::get_report_file_prefix() {
	return "crash_";
}

Vector<String> CrashReport::list_reports(const String &p_dir) {
	Vector<String> ret;
	Ref<DirAccess> da = DirAccess::open(p_dir);
	if (da.is_null()) {
		return ret;
	}
	da->list_dir_begin();
	String file = da->get_next();
	while (!file.is_empty()) {
		if (!da->current_is_dir() && file.begins_with(get_report_file_prefix()) && file.ends_with(".txt")) {
			ret.push_back(file);
		}
		file = da->get_next();
	}
	da->list_dir_end();
	// The names start with the date, so a sort by name is a sort by time. Newest first.
	ret.sort();
	ret.reverse();
	return ret;
}

uint64_t CrashReport::get_newest_report_time(const String &p_dir) {
	const Vector<String> reports = list_reports(p_dir);
	if (reports.is_empty()) {
		return 0;
	}
	return FileAccess::get_modified_time(p_dir.path_join(reports[0]));
}

// Crash time.

bool CrashReport::should_write_report() {
	return enabled.load() && report_dir[0];
}

bool CrashReport::open_report(Writer &r_writer) {
	char stamp[32];
	format_utc_time(time(nullptr), stamp, sizeof(stamp), true);
	char name[96];
	snprintf(name, sizeof(name), "crash_%s_%llu.txt", stamp, (unsigned long long)get_process_id());

	snprintf(report_path, sizeof(report_path), "%s/%s", report_dir, name);
	if (r_writer.open(report_path)) {
		return true;
	}
#ifndef WINDOWS_ENABLED
	// The folder may not exist yet, or was removed while the process ran. Create it, level by level.
	{
		static char partial[sizeof(report_dir)];
		memcpy(partial, report_dir, sizeof(partial));
		partial[sizeof(partial) - 1] = 0;
		for (char *c = partial + 1; *c; c++) {
			if (*c == '/') {
				*c = 0;
				mkdir(partial, 0700);
				*c = '/';
			}
		}
		mkdir(partial, 0700);
	}
	if (r_writer.open(report_path)) {
		return true;
	}
	snprintf(report_path, sizeof(report_path), "/tmp/%s", name);
#else
	char temp[512];
	if (crash_report_os_temp_dir(temp, sizeof(temp))) {
		snprintf(report_path, sizeof(report_path), "%s%s", temp, name);
	} else {
		report_path[0] = 0;
		return false;
	}
#endif
	if (r_writer.open(report_path)) {
		return true;
	}
	report_path[0] = 0;
	return false;
}

void CrashReport::write_banner(Writer &r_writer) {
	r_writer.line("GodotN crash report");
	r_writer.text("Report format: ");
	r_writer.dec(REPORT_FORMAT_VERSION);
	r_writer.newline();
	r_writer.line("This file was written on this computer and was not sent anywhere. Home folder and user name are replaced by ~ .");
	r_writer.line("================================================================");

	char stamp[32];
	format_utc_time(time(nullptr), stamp, sizeof(stamp), false);
	r_writer.text("Time (UTC): ");
	r_writer.line(stamp);
	r_writer.text("Process id: ");
	r_writer.dec((int64_t)get_process_id());
	r_writer.newline();
	r_writer.text("Uptime: ");
	r_writer.dec((int64_t)(time(nullptr) - start_time));
	r_writer.text(" s, phase: ");
	r_writer.text(get_phase_name(phase.load()));
	Engine *engine = Engine::get_singleton();
	if (engine) {
		r_writer.text(", frames drawn: ");
		r_writer.dec((int64_t)engine->get_frames_drawn());
	}
	r_writer.newline();
}

void CrashReport::write_environment(Writer &r_writer) {
	r_writer.line("----------------------------------------------------------------");
	r_writer.field("Engine", info.engine);
	r_writer.field("Build", info.build);
	r_writer.field("Mode", info.mode);
	r_writer.field("Project", info.project);
	r_writer.field("Executable", info.exe);
	r_writer.field("Arguments", info.cmdline);
	r_writer.field("System", info.os_name);
	r_writer.field("CPU", info.cpu);
	r_writer.field("Memory", info.memory);
	r_writer.field("Display driver", info.display);
	r_writer.field("GPU", info.gpu_adapter);
	r_writer.field("GPU vendor", info.gpu_vendor);
	r_writer.field("Rendering driver", info.gpu_driver);
	r_writer.field("Graphics API", info.gpu_api);
	r_writer.field("Renderer", info.gpu_method);
	r_writer.field("Message from the developer", info.message);

	// Events noted before the crash, oldest first.
	const uint32_t head = event_head.load();
	const uint32_t count = head < (uint32_t)EVENT_SLOTS ? head : (uint32_t)EVENT_SLOTS;
	if (count > 0) {
		r_writer.line("----------------------------------------------------------------");
		r_writer.line("Events before the crash:");
		for (uint32_t i = 0; i < count; i++) {
			const uint32_t slot = (head - count + i) % EVENT_SLOTS;
			r_writer.text("  ");
			r_writer.line(events[slot]);
		}
	}
}

void CrashReport::write_log_tail(Writer &r_writer) {
	r_writer.line("================================================================");
	r_writer.line("Last log lines (lines starting with ! went to the error output):");
	const uint64_t total = log_head.load();
	uint64_t start = total > LOG_RING_SIZE ? total - LOG_RING_SIZE : 0;
	if (start > 0) {
		// The oldest line is probably cut off. Begin at the next full line.
		while (start < total && log_ring[start % LOG_RING_SIZE] != '\n') {
			start++;
		}
		start++;
	}
	char chunk[512];
	size_t used = 0;
	for (uint64_t i = start; i < total; i++) {
		chunk[used++] = log_ring[i % LOG_RING_SIZE];
		if (used == sizeof(chunk)) {
			r_writer.write(chunk, used);
			used = 0;
		}
	}
	r_writer.write(chunk, used);
}

void CrashReport::write_footer(Writer &r_writer) {
	r_writer.line("================================================================");
	r_writer.line("-- END OF REPORT --");
	r_writer.flush();
}

void CrashReport::set_mirror(intptr_t p_handle) {
	mirror_handle.store(p_handle);
}

const char *CrashReport::get_report_path() {
	return report_path;
}

const char *CrashReport::get_user_message() {
	return info.message;
}

const char *CrashReport::get_executable_path() {
	return info.exe;
}
