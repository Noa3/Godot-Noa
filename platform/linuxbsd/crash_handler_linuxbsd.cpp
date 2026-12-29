/**************************************************************************/
/*  crash_handler_linuxbsd.cpp                                            */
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

#include "crash_handler_linuxbsd.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/object/script_language.h"
#include "core/os/crash_report.h"
#include "core/os/main_loop.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/version.h"
#include "main/main.h"

// The crash report (see core/os/crash_report.h) is written by every build, also by exported release builds.
// Only the slow second stage (symbols through addr2line, script stacks, the main loop notification)
// is limited to builds with debugging enabled.
#ifdef CRASH_HANDLER_ENABLED
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#ifdef __linux__
#include <sys/prctl.h>
#endif

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifndef ElfW
#if defined(__LP64__)
#define ElfW(type) Elf64_##type
#else
#define ElfW(type) Elf32_##type
#endif
#endif

#ifdef DEBUG_ENABLED

inline String find_addr2line_executable() {
	List<String> args;
	args.push_back("--version");
	String output;
	OS *os = OS::get_singleton();
	int ret = 0;
	Error err = OK;
	// First, check for addr2line in the home directory's cargo bin.
	if (os->has_environment("HOME")) {
		// Faster implementation from gimli-rs/addr2line.
		const String cargo_addr2line = os->get_environment("HOME").path_join(String("/.cargo/bin/addr2line"));
		err = os->execute(cargo_addr2line, args, &output, &ret);
		if (err == OK && ret == 0) {
			return cargo_addr2line;
		}
	}
	// Otherwise, check for llvm-addr2line.
	err = os->execute(String("llvm-addr2line"), args, &output, &ret);
	if (err == OK && ret == 0) {
		return String("llvm-addr2line");
	}
	// Fallback guess if none of the above returned a definitive result.
	return String("addr2line");
}

static String get_gnu_debuglink(const String &p_exec_path) {
	Ref<FileAccess> f = FileAccess::open(p_exec_path, FileAccess::READ);
	if (f.is_null()) {
		return String();
	}

	// Read and check ELF magic number.
	{
		uint32_t magic = f->get_32();
		if (magic != 0x464c457f) { // 0x7F + "ELF"
			return String();
		}
	}

	// Read program architecture bits from class field.
	int bits = f->get_8() * 32;

	// Get info about the section header table.
	int64_t section_table_pos;
	int64_t section_header_size;
	if (bits == 32) {
		section_header_size = 40;
		f->seek(0x20);
		section_table_pos = f->get_32();
		f->seek(0x30);
	} else { // 64
		section_header_size = 64;
		f->seek(0x28);
		section_table_pos = f->get_64();
		f->seek(0x3c);
	}
	int num_sections = f->get_16();

	// Load the strings table.
	uint8_t *strings;
	{
		int string_section_idx = f->get_16();

		// Jump to the strings section header.
		f->seek(section_table_pos + string_section_idx * section_header_size);

		// Read strings data size and offset.
		int64_t string_data_pos;
		int64_t string_data_size;
		if (bits == 32) {
			f->seek(f->get_position() + 0x10);
			string_data_pos = f->get_32();
			string_data_size = f->get_32();
		} else { // 64
			f->seek(f->get_position() + 0x18);
			string_data_pos = f->get_64();
			string_data_size = f->get_64();
		}

		// Read strings data.
		f->seek(string_data_pos);
		strings = (uint8_t *)memalloc(string_data_size);
		if (!strings) {
			return String();
		}
		f->get_buffer(strings, string_data_size);
	}

	// Search for the ".gnu_debuglink" section.
	String ret;
	for (int i = 0; i < num_sections; ++i) {
		int64_t section_header_pos = section_table_pos + i * section_header_size;
		f->seek(section_header_pos);

		uint32_t name_offset = f->get_32();
		if (strcmp((char *)strings + name_offset, ".gnu_debuglink") == 0) {
			// ".gnu_debuglink" section found.

			int64_t section_start = 0;
			int64_t section_size = 0;
			if (bits == 32) {
				f->seek(section_header_pos + 0x10);
				section_start = f->get_32();
				section_size = f->get_32();
			} else { // 64
				f->seek(section_header_pos + 0x18);
				section_start = f->get_64();
				section_size = f->get_64();
			}

			f->seek(section_start);

			// Extract the value as a UTF-8 string.
			uint8_t *str = (uint8_t *)memalloc(section_size);

			f->get_buffer(str, section_size);

			ret = String::utf8((const char *)str, section_size);

			memfree(str);

			break;
		}
	}
	memfree(strings);

	return ret;
}

static String find_debugsymbols(const String &p_exec_path) {
	const String base_dir = p_exec_path.get_base_dir() + "/";
	const String exec_file = p_exec_path.get_file() + ".debugsymbols";

	// TODO: Additional paths? e.g. `/usr/lib/debug` and similar.
	// TODO: Integrate directly with debuginfod-find?

	// First try the current executable name plus `.debugsymbols`, possibly in a `.debug` folder.
	if (FileAccess::exists(p_exec_path + ".debugsymbols")) {
		return p_exec_path + ".debugsymbols";
	} else if (FileAccess::exists(base_dir + ".debug/" + exec_file)) {
		return base_dir + ".debug/" + exec_file;
	}

	// Otherwise try using the `.gnu_debuglink` section, and try it in the same places if non-empty.
	const String debuglink_value = get_gnu_debuglink(p_exec_path);
	if (debuglink_value.is_empty()) {
		return p_exec_path;
	}

	if (FileAccess::exists(base_dir + debuglink_value)) {
		return base_dir + debuglink_value;
	} else if (FileAccess::exists(base_dir + ".debug/" + debuglink_value)) {
		return base_dir + ".debug/" + debuglink_value;
	}

	return p_exec_path;
}

// Second stage, debug builds only: resolves symbols with addr2line and prints script stacks. This runs
// external programs and allocates, so it can fail or hang in a crashed process. The report file is complete
// before it starts, and everything printed here is also appended to the file.
static void write_symbolized_details(int sig) {
	if (OS::get_singleton() == nullptr) {
		return;
	}

	void *bt_buffer[256];
	size_t size = backtrace(bt_buffer, 256);
	String exec_path = find_debugsymbols(OS::get_singleton()->get_executable_path());

	String msg;
	if (ProjectSettings::get_singleton()) {
		msg = GLOBAL_GET("debug/settings/crash_handler/message");
	}

	// Tell MainLoop about the crash. This can be handled by users too in Node.
	if (OS::get_singleton()->get_main_loop()) {
		OS::get_singleton()->get_main_loop()->notification(MainLoop::NOTIFICATION_CRASH);
	}

	// Dump the backtrace to stderr with a message to the user
	print_error("\n================================================================");
	print_error(vformat("%s: Program crashed with signal %d", "handle_crash", sig));

	// Print the engine version just before, so that people are reminded to include the version in backtrace reports.
	if (String(GODOT_VERSION_HASH).is_empty()) {
		print_error(vformat("Engine version: %s", GODOT_VERSION_FULL_NAME));
	} else {
		print_error(vformat("Engine version: %s (%s)", GODOT_VERSION_FULL_NAME, GODOT_VERSION_HASH));
	}
	print_error(vformat("Dumping the backtrace. %s", msg));
	char **strings = backtrace_symbols(bt_buffer, size);
	// PIE executable relocation, zero for non-PIE executables
#ifdef __GLIBC__
	// This is a glibc only thing apparently.
	uintptr_t relocation = _r_debug.r_map->l_addr;
#else
	// Non glibc systems apparently don't give PIE relocation info.
	uintptr_t relocation = 0;
#endif //__GLIBC__

	void *load_addr = nullptr;
	{
		Dl_info info;
		if (dladdr(bt_buffer[size - 1], &info)) {
			load_addr = info.dli_fbase;
		}
	}

	print_error(vformat("Load address: %x\n", (uint64_t)load_addr));

	if (strings) {
		int ret;
		const String exe_name = find_addr2line_executable();

		List<String> args;
		for (size_t i = 0; i < size; i++) {
			char str[1024];
			snprintf(str, 1024, "%p", (void *)((uintptr_t)bt_buffer[i] - relocation));
			args.push_back(str);
		}
		args.push_back("-e");
		args.push_back(exec_path);
		args.push_back("-f");
		args.push_back("-p");
		args.push_back("-C");

		// Try to get the file/line number using addr2line
		String addr2line_output;
		Error err = OS::get_singleton()->execute(exe_name, args, &addr2line_output, &ret);
		if (err == OK) {
			Vector<String> addr2line_results = addr2line_output.substr(0, addr2line_output.length() - 1).split("\n", false);

			for (size_t i = 1; i < size; i++) {
				String output = addr2line_results[i].replace("/./", "/");
				String mod_name = "main";
				uint64_t mod_off = (uint64_t)load_addr;
				bool addr2line_fail = output.strip_edges().ends_with("??:0");
				if (addr2line_fail) {
					output = String(strings[i]);
				}

				Dl_info info;
				if (dladdr(bt_buffer[i], &info)) {
					mod_off = (uint64_t)info.dli_fbase;
					if (mod_off != (uint64_t)load_addr) {
						mod_name = String(info.dli_fname).get_file();
					}
					if (addr2line_fail && info.dli_sname && info.dli_sname[0] == '_') {
						int status = 0;
						char *demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);

						if (status == 0 && demangled) {
							output = String(demangled);
						}

						if (demangled) {
							free(demangled);
						}
					}
				} else {
					mod_name = "<unknown module>";
				}

				// Simplify printed file paths to remove redundant `/./` sections (e.g. `/opt/godot/./core` -> `/opt/godot/core`).
				print_error(vformat("[%d] %x (%s+%x) - %s", (int64_t)i, (uint64_t)bt_buffer[i], mod_name, (uint64_t)bt_buffer[i] - mod_off, output));
			}
		} else {
			// Otherwise fall back to trace symbols.
			for (size_t i = 1; i < size; i++) {
				String output = String(strings[i]);
				String mod_name = "main";
				uint64_t mod_off = (uint64_t)load_addr;

				Dl_info info;
				// Try to demangle the function name to provide a more readable one.
				if (dladdr(bt_buffer[i], &info)) {
					mod_off = (uint64_t)info.dli_fbase;
					if (mod_off != (uint64_t)load_addr) {
						mod_name = String(info.dli_fname).get_file();
					}
					if (info.dli_sname && info.dli_sname[0] == '_') {
						int status = 0;
						char *demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);

						if (status == 0 && demangled) {
							output = String(demangled);
						}

						if (demangled) {
							free(demangled);
						}
					}
				} else {
					mod_name = "<unknown module>";
				}

				print_error(vformat("[%d] %x (%s+%x) - %s", (int64_t)i, (uint64_t)bt_buffer[i], mod_name, (uint64_t)bt_buffer[i] - mod_off, output));
			}
		}

		free(strings);
	}
	print_error("-- END OF C++ BACKTRACE --");
	print_error("================================================================");

	for (const Ref<ScriptBacktrace> &backtrace : ScriptServer::capture_script_backtraces(false)) {
		if (!backtrace->is_empty()) {
			print_error(backtrace->format());
			print_error(vformat("-- END OF %s BACKTRACE --", backtrace->get_language_name().to_upper()));
			print_error("================================================================");
		}
	}
}

#endif // DEBUG_ENABLED

static CrashReport::Writer crash_writer;

#ifndef DEBUG_ENABLED
// Release builds: only the script stacks (which script and function was running) are added to the report.
// Capturing them allocates, so this can fail in a crashed process. The report is complete before it runs.
static void write_script_backtraces_to_report() {
	if (OS::get_singleton() == nullptr) {
		return;
	}
	bool any = false;
	for (const Ref<ScriptBacktrace> &backtrace : ScriptServer::capture_script_backtraces(false)) {
		if (!backtrace->is_empty()) {
			any = true;
			const CharString text = CrashReport::anonymize(backtrace->format()).utf8();
			crash_writer.text(text.get_data());
			crash_writer.newline();
			crash_writer.text("-- END OF ");
			crash_writer.text(backtrace->get_language_name().to_upper().utf8().get_data());
			crash_writer.line(" BACKTRACE --");
			crash_writer.flush();
		}
	}
	if (!any) {
		crash_writer.line("No script stack. GDScript call stacks are only tracked in release builds when the project setting");
		crash_writer.line("debug/settings/gdscript/always_track_call_stacks is on.");
	}
}
#endif

struct CrashModule {
	uintptr_t bias = 0;
	uintptr_t low = 0;
	uintptr_t high = 0;
	const char *name = nullptr;
	uint8_t build_id[40];
	int build_id_size = 0;
};

static constexpr int MAX_CRASH_MODULES = 192;
static CrashModule crash_modules[MAX_CRASH_MODULES];
static int crash_module_count = 0;

static void read_build_id(const ElfW(Phdr) & p_note, uintptr_t p_bias, CrashModule &r_module) {
	// A note segment is a list of: name size, data size, type, then the name and the data, each padded to 4 bytes.
	const uint8_t *ptr = (const uint8_t *)(p_bias + p_note.p_vaddr);
	const uint8_t *end = ptr + p_note.p_memsz;
	while (ptr + 12 <= end) {
		uint32_t namesz, descsz, type;
		memcpy(&namesz, ptr, 4);
		memcpy(&descsz, ptr + 4, 4);
		memcpy(&type, ptr + 8, 4);
		const uint8_t *name = ptr + 12;
		const uint8_t *desc = name + ((namesz + 3) & ~3u);
		const uint8_t *next = desc + ((descsz + 3) & ~3u);
		if (next > end || next < ptr) {
			return;
		}
		if (type == 3 && namesz == 4 && memcmp(name, "GNU", 4) == 0 && descsz <= sizeof(r_module.build_id)) {
			memcpy(r_module.build_id, desc, descsz);
			r_module.build_id_size = (int)descsz;
			return;
		}
		ptr = next;
	}
}

static int collect_crash_module(struct dl_phdr_info *p_info, size_t, void *) {
	if (crash_module_count >= MAX_CRASH_MODULES) {
		return 1;
	}
	CrashModule &m = crash_modules[crash_module_count];
	m.bias = p_info->dlpi_addr;
	m.name = p_info->dlpi_name;
	m.low = UINTPTR_MAX;
	m.high = 0;
	for (int i = 0; i < p_info->dlpi_phnum; i++) {
		const ElfW(Phdr) &ph = p_info->dlpi_phdr[i];
		if (ph.p_type == PT_LOAD) {
			const uintptr_t lo = p_info->dlpi_addr + ph.p_vaddr;
			const uintptr_t hi = lo + ph.p_memsz;
			if (lo < m.low) {
				m.low = lo;
			}
			if (hi > m.high) {
				m.high = hi;
			}
		} else if (ph.p_type == PT_NOTE && m.build_id_size == 0) {
			read_build_id(ph, p_info->dlpi_addr, m);
		}
	}
	if (m.high > m.low) {
		crash_module_count++;
	}
	return 0;
}

static const char *get_signal_name(int p_sig) {
	switch (p_sig) {
		case SIGSEGV:
			return "SIGSEGV (invalid memory access)";
		case SIGBUS:
			return "SIGBUS (bus error)";
		case SIGFPE:
			return "SIGFPE (arithmetic error)";
		case SIGILL:
			return "SIGILL (illegal instruction, also used by CRASH_NOW)";
		case SIGABRT:
			return "SIGABRT (abort, for example a failed assertion or heap corruption)";
		case SIGTRAP:
			return "SIGTRAP (trap)";
	}
	return "unknown signal";
}

static void write_memory_status(CrashReport::Writer &p_writer) {
#ifdef __linux__
	static char status[4096];
	const int fd = open("/proc/self/status", O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		return;
	}
	ssize_t n = read(fd, status, sizeof(status) - 1);
	close(fd);
	if (n <= 0) {
		return;
	}
	status[n] = 0;
	p_writer.line("Process memory (from /proc/self/status):");
	for (char *line = status; line && *line;) {
		char *next = strchr(line, '\n');
		if (next) {
			*next = 0;
		}
		if (strncmp(line, "Vm", 2) == 0 || strncmp(line, "Threads", 7) == 0 || strncmp(line, "Rss", 3) == 0) {
			p_writer.text("  ");
			p_writer.line(line);
		}
		line = next ? next + 1 : nullptr;
	}
#endif
}

// Writes the report file. Only uses fixed buffers and system calls, so that it works in a crashed process.
static uintptr_t get_interrupted_pc(void *p_context) {
	if (!p_context) {
		return 0;
	}
#if defined(__linux__) && defined(__x86_64__)
	return (uintptr_t)((ucontext_t *)p_context)->uc_mcontext.gregs[REG_RIP];
#elif defined(__linux__) && defined(__aarch64__)
	return (uintptr_t)((ucontext_t *)p_context)->uc_mcontext.pc;
#else
	return 0;
#endif
}

// glibc keeps the text of the last fatal error it printed (heap corruption, double free, failed assertion) in
// __abort_msg, a pointer to { unsigned int size; char msg[]; }. It is found once at start-up.
struct LibcAbortMessage {
	unsigned int size;
	char msg[1];
};
static LibcAbortMessage *const *libc_abort_message_ptr = nullptr;
// Set when the C library reported a fatal error or the crash is inside it (abort(), the allocator): the heap may be
// damaged or locked, so nothing that allocates or forks is tried afterwards.
static std::atomic<bool> heap_may_be_unsafe{ false };

static void write_libc_abort_message(CrashReport::Writer &p_writer) {
	if (libc_abort_message_ptr == nullptr || *libc_abort_message_ptr == nullptr) {
		return;
	}
	const LibcAbortMessage *message = *libc_abort_message_ptr;
	if (message->size < 2 || message->size > 65536) {
		return;
	}
	heap_may_be_unsafe.store(true);
	p_writer.text("Message from the C library: ");
	char text[512];
	size_t length = 0;
	for (unsigned int i = 0; i < message->size && message->msg[i] && length < sizeof(text) - 1; i++) {
		const char c = message->msg[i];
		text[length++] = (c == '\n' || c == '\r') ? ' ' : c;
	}
	text[length] = 0;
	p_writer.line(text);
}

static bool write_crash_report(CrashReport::Writer &p_writer, int p_sig, siginfo_t *p_info, void *p_context) {
	if (!CrashReport::should_write_report() || !CrashReport::open_report(p_writer)) {
		return false;
	}

	CrashReport::write_banner(p_writer);

	p_writer.text("Reason: signal ");
	p_writer.dec(p_sig);
	p_writer.text(", ");
	p_writer.line(get_signal_name(p_sig));
	if (p_info) {
		p_writer.text("Signal code: ");
		p_writer.dec(p_info->si_code);
		if (p_info->si_code > 0) {
			// Raised by the CPU or the kernel: the address involved is meaningful.
			p_writer.text(", fault address: ");
			p_writer.hex((uint64_t)(uintptr_t)p_info->si_addr);
		} else {
			p_writer.text(" (sent by a program, for example kill or abort)");
		}
		p_writer.newline();
	}
	write_libc_abort_message(p_writer);
#ifdef __linux__
	const uint64_t tid = (uint64_t)syscall(SYS_gettid);
	const bool is_main = tid == (uint64_t)getpid();
	char thread_name[32] = {};
	prctl(PR_GET_NAME, thread_name);
#else
	const uint64_t tid = (uint64_t)(uintptr_t)pthread_self();
	const bool is_main = false;
	const char *thread_name = "";
#endif
	p_writer.text("Crashing thread: ");
	p_writer.dec((int64_t)tid);
	if (is_main) {
		p_writer.text(" (main thread)");
	}
	if (thread_name[0]) {
		p_writer.text(" named ");
		p_writer.text(thread_name);
	}
	p_writer.newline();

	// Each part is flushed when it is done: if a later part hangs, what is written so far stays in the file.
	p_writer.flush();
	CrashReport::write_environment(p_writer);
	write_memory_status(p_writer);
	p_writer.flush();

	// Modules first, then the backtrace in terms of them.
	crash_module_count = 0;
	dl_iterate_phdr(collect_crash_module, nullptr);

	void *frames[128];
	const int frame_count = backtrace(frames, 128);

	p_writer.line("================================================================");
	p_writer.line("C++ backtrace. Each entry is module+offset, where the offset is the address inside the module's file.");
	p_writer.line("To get function names and lines, use tools/godot-noa/resolve_crash_report.py with the matching symbol file.");
	// Start at the instruction that was running when the signal came, which drops the handler's own frames.
	// Where that is not known, drop the two frames of the handler.
	int first_frame = 2;
	const uintptr_t interrupted_pc = get_interrupted_pc(p_context);
	if (interrupted_pc) {
		p_writer.text("Instruction at the time of the signal: ");
		p_writer.hex(interrupted_pc);
		p_writer.newline();
		for (int i = 0; i < frame_count; i++) {
			if ((uintptr_t)frames[i] == interrupted_pc) {
				first_frame = i;
				break;
			}
		}
	}
	for (int i = first_frame; i < frame_count; i++) {
		const uintptr_t addr = (uintptr_t)frames[i];
		const CrashModule *module = nullptr;
		for (int j = 0; j < crash_module_count; j++) {
			if (addr >= crash_modules[j].low && addr < crash_modules[j].high) {
				module = &crash_modules[j];
				break;
			}
		}
		p_writer.text("  [");
		p_writer.dec(i - first_frame);
		p_writer.text("] ");
		p_writer.hex(addr, 12);
		p_writer.text("  ");
		if (module) {
			if (!module->name || !module->name[0]) {
				p_writer.text(CrashReport::get_executable_path());
			} else {
				p_writer.path(module->name);
			}
			p_writer.text("+");
			p_writer.hex(addr - module->bias);
		} else {
			p_writer.text("<unknown module>");
		}
		Dl_info dli;
		if (dladdr(frames[i], &dli) && dli.dli_sname) {
			p_writer.text("  (");
			p_writer.text(dli.dli_sname);
			p_writer.text("+");
			p_writer.hex(addr - (uintptr_t)dli.dli_saddr);
			p_writer.text(")");
		}
		p_writer.newline();
	}

	p_writer.flush();
	// Where the program was says something about the crash only for a real fault or an abort(), not for a signal that
	// another program sent while this one was waiting inside some libc function.
	if (interrupted_pc && (p_sig == SIGABRT || (p_info && p_info->si_code > 0))) {
		for (int j = 0; j < crash_module_count; j++) {
			const CrashModule &m = crash_modules[j];
			if (interrupted_pc >= m.low && interrupted_pc < m.high && m.name && strstr(m.name, "/libc.")) {
				heap_may_be_unsafe.store(true);
			}
		}
	}
	p_writer.line("----------------------------------------------------------------");
	p_writer.line("Loaded modules (load base is the address the file was mapped at):");
	for (int j = 0; j < crash_module_count; j++) {
		const CrashModule &m = crash_modules[j];
		p_writer.text("  ");
		if (!m.name || !m.name[0]) {
			p_writer.text(CrashReport::get_executable_path());
			p_writer.text(" (main program)");
		} else {
			p_writer.path(m.name);
		}
		p_writer.text("  load base ");
		p_writer.hex(m.bias);
		p_writer.text("  range ");
		p_writer.hex(m.low);
		p_writer.text("-");
		p_writer.hex(m.high);
		if (m.build_id_size > 0) {
			p_writer.text("  build id ");
			for (int k = 0; k < m.build_id_size; k++) {
				char two[3] = { "0123456789abcdef"[m.build_id[k] >> 4], "0123456789abcdef"[m.build_id[k] & 15], 0 };
				p_writer.text(two);
			}
		}
		p_writer.newline();
	}

	p_writer.flush();
	CrashReport::write_log_tail(p_writer);
	CrashReport::write_footer(p_writer);
	return true;
}

static std::atomic<bool> crash_in_progress{ false };
static std::atomic<uintptr_t> crash_thread{ 0 };
static std::atomic<int> crash_signal{ 0 };

static const int HANDLED_SIGNALS[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT, SIGTRAP };

// How long the handler may run. A crashed process can hold locks that the handler needs (the malloc lock after heap
// corruption, the loader lock), and then it would wait for ever. The report is written with plain system calls first,
// so what the limit cuts off is only the second stage.
static constexpr unsigned int STAGE1_SECONDS = 10;
#ifdef DEBUG_ENABLED
static constexpr unsigned int STAGE2_SECONDS = 15; // Symbols come from addr2line, which needs time with big files.
#else
static constexpr unsigned int STAGE2_SECONDS = 5;
#endif

static void reset_crash_signals() {
	for (int sig : HANDLED_SIGNALS) {
		signal(sig, SIG_DFL);
	}
}

// Runs when the time limit is over. Only system calls: it may run on a thread that is stuck in a lock.
static void crash_timeout_handler(int p_alarm_sig) {
	const int sig = crash_signal.load();
	if (!crash_in_progress.load() || sig == 0) {
		// An alarm nobody here asked for: behave as without this handler.
		signal(p_alarm_sig, SIG_DFL);
		raise(p_alarm_sig);
		return;
	}
	static const char note[] = "\n-- STOPPED: writing the rest of the report took too long (the process was waiting for a lock). --\n";
	const int fd = crash_writer.get_handle();
	if (fd >= 0) {
		if (write(fd, note, sizeof(note) - 1) < 0) {
			// Nothing to do.
		}
	}
	static const char message[] = "\nThe crash report is incomplete: the program was stuck while writing it and was ended.\n";
	if (write(STDERR_FILENO, message, sizeof(message) - 1) < 0) {
		// Nothing to do.
	}
	// End the process with the signal that crashed it, so that the exit status and a core dump are the real ones.
	signal(sig, SIG_DFL);
	sigset_t unblock;
	sigemptyset(&unblock);
	sigaddset(&unblock, sig);
	sigprocmask(SIG_UNBLOCK, &unblock, nullptr);
	kill(getpid(), sig);
	_exit(128 + sig);
}

// The part that can hang: it allocates memory and (debug builds) starts addr2line.
static void write_second_stage(int p_sig, bool p_written) {
	if (p_written && heap_may_be_unsafe.load()) {
		// Symbols and script stacks allocate memory, which is not safe after the C library reported an error.
		crash_writer.line("");
		crash_writer.line("Symbols and script stacks were skipped because the crash is inside the C library (abort or the memory");
		crash_writer.line("allocator): the heap may be damaged or locked, and trying could hang the program.");
		crash_writer.line("Use tools/godot-noa/resolve_crash_report.py with the symbol file for function names.");
		return;
	}
	alarm(STAGE2_SECONDS);
#ifdef DEBUG_ENABLED
	if (p_written) {
		crash_writer.line("");
		crash_writer.line("Extra details, written after the report above was complete (symbols need a build with debug info):");
		crash_writer.flush();
		CrashReport::set_mirror(crash_writer.get_handle());
	}
	write_symbolized_details(p_sig);
	CrashReport::set_mirror(-1);
#else
	if (p_written) {
		crash_writer.line("");
		crash_writer.line("Script stacks, written after the report above was complete:");
		crash_writer.flush();
		write_script_backtraces_to_report();
	}
#endif
}

static void handle_crash(int p_sig, siginfo_t *p_info, void *p_context) {
	if (crash_in_progress.exchange(true)) {
		if (crash_thread.load() == (uintptr_t)pthread_self()) {
			// The handler itself crashed. The report written so far stays as it is.
			_exit(128 + p_sig);
		}
		// Another thread is already writing the report and will end the process.
		for (;;) {
			pause();
		}
	}
	crash_thread.store((uintptr_t)pthread_self());
	crash_signal.store(p_sig);

	// Nothing in here may keep the process alive for long. SIGALRM ends it, with this signal, if the handler hangs.
	alarm(STAGE1_SECONDS);

	OS *os = OS::get_singleton();
	if (os && os->is_crash_handler_silent()) {
		std::_Exit(0);
	}

	const bool written = write_crash_report(crash_writer, p_sig, p_info, p_context);
	if (written) {
		static const char prefix[] = "\nThe program crashed. A crash report was saved to: ";
		static const char suffix[] = "\n";
		if (write(STDERR_FILENO, prefix, sizeof(prefix) - 1) >= 0) {
			const char *path = CrashReport::get_report_path();
			if (write(STDERR_FILENO, path, strlen(path)) >= 0) {
				if (write(STDERR_FILENO, suffix, sizeof(suffix) - 1) < 0) {
					// Nothing to do, the terminal is gone.
				}
			}
		}
	}

	// Second stage: symbols (debug builds) and script stacks. Everything printed is appended to the report.
	if (os) {
		write_second_stage(p_sig, written);
	}

	if (written) {
		crash_writer.close();
	}
	alarm(0);

	// Hand the crash on to the system, so that core dumps and crash reporters still see the real signal.
	signal(p_sig, SIG_DFL);
	if (p_info == nullptr || p_info->si_code <= 0) {
		raise(p_sig);
	}
}
#endif

CrashHandler::CrashHandler() {
	disabled = false;
}

CrashHandler::~CrashHandler() {
	disable();
}

void CrashHandler::disable() {
	if (disabled) {
		return;
	}

#ifdef CRASH_HANDLER_ENABLED
	reset_crash_signals();
#endif

	disabled = true;
}

void CrashHandler::initialize() {
#ifdef CRASH_HANDLER_ENABLED
	CrashReport::initialize();

	// Load the backtrace code now, it cannot be loaded inside a crashed process.
	void *warmup[4];
	backtrace(warmup, 4);

	// A stack overflow needs its own stack to run the handler on. Only the calling (main) thread gets one.
	static uint8_t alt_stack[128 * 1024];
	stack_t ss = {};
	ss.ss_sp = alt_stack;
	ss.ss_size = sizeof(alt_stack);
	sigaltstack(&ss, nullptr);

	struct sigaction sa = {};
	sa.sa_sigaction = handle_crash;
	sigemptyset(&sa.sa_mask);
	// No SA_RESETHAND: a second thread crashing while the report is written must find this handler (and wait), not the
	// default action that would end the process in the middle of the report. SA_NODEFER lets a crash inside the handler
	// reach it too, so it can end the process at once.
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
	for (int sig : HANDLED_SIGNALS) {
		sigaction(sig, &sa, nullptr);
	}

	// Ends a crash handler that hangs, with the signal that caused the crash.
	struct sigaction alarm_action = {};
	alarm_action.sa_handler = crash_timeout_handler;
	sigemptyset(&alarm_action.sa_mask);
	alarm_action.sa_flags = SA_ONSTACK;
	sigaction(SIGALRM, &alarm_action, nullptr);

#ifdef __GLIBC__
	libc_abort_message_ptr = (LibcAbortMessage *const *)dlvsym(RTLD_DEFAULT, "__abort_msg", "GLIBC_PRIVATE");
#endif
#endif
}
