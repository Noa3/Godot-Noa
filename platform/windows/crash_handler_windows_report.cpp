/**************************************************************************/
/*  crash_handler_windows_report.cpp                                      */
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

// Crash report for Windows (see core/os/crash_report.h). It is installed as the process wide
// unhandled exception filter, so it also works in release builds and with MinGW. It only uses
// fixed buffers and Win32 calls, and does not need the debug help library.

#include "crash_handler_windows.h"

#include "core/os/crash_report.h"
#include "core/os/os.h"

#include <windows.h>

#include <psapi.h>

#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// Used by core/os/crash_report.cpp, which does not include <windows.h> itself.

intptr_t crash_report_os_open(const char *p_utf8_path) {
	static wchar_t wide[1536];
	if (MultiByteToWideChar(CP_UTF8, 0, p_utf8_path, -1, wide, 1536) == 0) {
		return -1;
	}
	// Create the folders on the way, if they are missing.
	for (wchar_t *c = wide + 3; *c; c++) {
		if (*c == L'/' || *c == L'\\') {
			const wchar_t saved = *c;
			*c = 0;
			CreateDirectoryW(wide, nullptr);
			*c = saved;
		}
	}
	HANDLE h = CreateFileW(wide, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	return h == INVALID_HANDLE_VALUE ? -1 : (intptr_t)h;
}

void crash_report_os_write(intptr_t p_handle, const void *p_data, size_t p_len) {
	const char *ptr = (const char *)p_data;
	while (p_len > 0) {
		DWORD written = 0;
		if (!WriteFile((HANDLE)p_handle, ptr, (DWORD)p_len, &written, nullptr) || written == 0) {
			return;
		}
		ptr += written;
		p_len -= written;
	}
}

void crash_report_os_close(intptr_t p_handle) {
	CloseHandle((HANDLE)p_handle);
}

bool crash_report_os_temp_dir(char *r_dir, size_t p_size) {
	wchar_t wide[MAX_PATH + 2];
	const DWORD n = GetTempPathW(MAX_PATH, wide);
	if (n == 0 || n > MAX_PATH) {
		return false;
	}
	return WideCharToMultiByte(CP_UTF8, 0, wide, -1, r_dir, (int)p_size, nullptr, nullptr) != 0;
}

uint64_t crash_report_os_process_id() {
	return GetCurrentProcessId();
}

namespace {

struct ModuleInfo {
	uintptr_t base = 0;
	uint32_t size = 0;
	uint32_t timestamp = 0;
	char name[520];
	bool has_pdb = false;
	uint8_t guid[16];
	uint32_t age = 0;
	char pdb_name[120];
};

constexpr int MAX_MODULES = 96;
ModuleInfo modules[MAX_MODULES];
int module_count = 0;

std::atomic<bool> crash_in_progress{ false };
bool report_written = false;
bool report_closed = false;
CrashReport::Writer writer;
LPTOP_LEVEL_EXCEPTION_FILTER previous_filter = nullptr;
bool filter_installed = false;
DWORD main_thread_id = 0;

bool read_memory(const void *p_address, void *r_out, size_t p_size) {
	SIZE_T read = 0;
	return ReadProcessMemory(GetCurrentProcess(), p_address, r_out, p_size, &read) && read == p_size;
}

void wide_to_utf8(const wchar_t *p_wide, char *r_out, size_t p_size) {
	if (WideCharToMultiByte(CP_UTF8, 0, p_wide, -1, r_out, (int)p_size, nullptr, nullptr) == 0) {
		r_out[0] = 0;
	}
}

// Finds (or adds) the module that contains the address, with what is needed to find its symbols later.
ModuleInfo *find_module(uintptr_t p_address) {
	HMODULE handle = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)p_address, &handle) || !handle) {
		return nullptr;
	}
	for (int i = 0; i < module_count; i++) {
		if (modules[i].base == (uintptr_t)handle) {
			return &modules[i];
		}
	}
	if (module_count >= MAX_MODULES) {
		return nullptr;
	}
	ModuleInfo &m = modules[module_count++];
	m = ModuleInfo();
	m.base = (uintptr_t)handle;
	wchar_t wide[520];
	if (GetModuleFileNameW(handle, wide, 520) > 0) {
		wide_to_utf8(wide, m.name, sizeof(m.name));
	} else {
		strcpy(m.name, "<unknown>");
	}

	// Read the PE headers: the time stamp and the size identify the build for a symbol server,
	// and the CodeView record names the matching PDB file.
	IMAGE_DOS_HEADER dos;
	if (read_memory(handle, &dos, sizeof(dos)) && dos.e_magic == IMAGE_DOS_SIGNATURE) {
		IMAGE_NT_HEADERS nt;
		const uint8_t *nt_address = (const uint8_t *)handle + dos.e_lfanew;
		if (read_memory(nt_address, &nt, sizeof(nt)) && nt.Signature == IMAGE_NT_SIGNATURE) {
			m.timestamp = nt.FileHeader.TimeDateStamp;
			m.size = nt.OptionalHeader.SizeOfImage;
			const IMAGE_DATA_DIRECTORY dir = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
			for (DWORD off = 0; dir.VirtualAddress && off + sizeof(IMAGE_DEBUG_DIRECTORY) <= dir.Size; off += sizeof(IMAGE_DEBUG_DIRECTORY)) {
				IMAGE_DEBUG_DIRECTORY dd;
				if (!read_memory((const uint8_t *)handle + dir.VirtualAddress + off, &dd, sizeof(dd))) {
					break;
				}
				if (dd.Type == IMAGE_DEBUG_TYPE_CODEVIEW && dd.AddressOfRawData) {
					uint8_t cv[4 + 16 + 4 + 120] = {};
					const size_t want = dd.SizeOfData < sizeof(cv) ? dd.SizeOfData : sizeof(cv);
					if (want >= 24 && read_memory((const uint8_t *)handle + dd.AddressOfRawData, cv, want) && memcmp(cv, "RSDS", 4) == 0) {
						memcpy(m.guid, cv + 4, 16);
						memcpy(&m.age, cv + 20, 4);
						strncpy(m.pdb_name, (const char *)cv + 24, sizeof(m.pdb_name) - 1);
						m.has_pdb = true;
					}
					break;
				}
			}
		}
	}
	return &m;
}

const char *get_exception_name(DWORD p_code) {
	switch (p_code) {
		case EXCEPTION_ACCESS_VIOLATION:
			return "EXCEPTION_ACCESS_VIOLATION (invalid memory access)";
		case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
			return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
		case EXCEPTION_BREAKPOINT:
			return "EXCEPTION_BREAKPOINT";
		case EXCEPTION_DATATYPE_MISALIGNMENT:
			return "EXCEPTION_DATATYPE_MISALIGNMENT";
		case EXCEPTION_FLT_DENORMAL_OPERAND:
		case EXCEPTION_FLT_DIVIDE_BY_ZERO:
		case EXCEPTION_FLT_INEXACT_RESULT:
		case EXCEPTION_FLT_INVALID_OPERATION:
		case EXCEPTION_FLT_OVERFLOW:
		case EXCEPTION_FLT_STACK_CHECK:
		case EXCEPTION_FLT_UNDERFLOW:
			return "floating point exception";
		case EXCEPTION_ILLEGAL_INSTRUCTION:
			return "EXCEPTION_ILLEGAL_INSTRUCTION (also used by CRASH_NOW)";
		case EXCEPTION_IN_PAGE_ERROR:
			return "EXCEPTION_IN_PAGE_ERROR (memory could not be read from disk)";
		case EXCEPTION_INT_DIVIDE_BY_ZERO:
			return "EXCEPTION_INT_DIVIDE_BY_ZERO";
		case EXCEPTION_INT_OVERFLOW:
			return "EXCEPTION_INT_OVERFLOW";
		case EXCEPTION_PRIV_INSTRUCTION:
			return "EXCEPTION_PRIV_INSTRUCTION";
		case EXCEPTION_STACK_OVERFLOW:
			return "EXCEPTION_STACK_OVERFLOW (stack overflow)";
		case 0xC0000374:
			return "STATUS_HEAP_CORRUPTION (heap corruption)";
		case 0xC0000409:
			return "STATUS_STACK_BUFFER_OVERRUN (fast fail, for example abort or a failed security check)";
	}
	return "exception";
}

void write_frame(int p_index, uintptr_t p_pc) {
	writer.text("  [");
	writer.dec(p_index);
	writer.text("] ");
	writer.hex(p_pc, 12);
	writer.text("  ");
	const ModuleInfo *m = find_module(p_pc);
	if (m) {
		writer.path(m->name);
		writer.text("+");
		writer.hex(p_pc - m->base);
	} else {
		writer.text("<unknown module>");
	}
	writer.newline();
}

void write_backtrace(const CONTEXT *p_context) {
	int index = 0;
	if (p_context) {
#if defined(_M_X64) || defined(__x86_64__)
		CONTEXT ctx = *p_context;
		for (; index < 100; index++) {
			const DWORD64 pc = ctx.Rip;
			if (pc == 0) {
				break;
			}
			write_frame(index, (uintptr_t)pc);
			DWORD64 image_base = 0;
			PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(pc, &image_base, nullptr);
			if (!entry) {
				// Leaf function: the return address is on top of the stack.
				DWORD64 ret = 0;
				if (!read_memory((const void *)ctx.Rsp, &ret, sizeof(ret))) {
					break;
				}
				ctx.Rip = ret;
				ctx.Rsp += 8;
			} else {
				PVOID handler_data = nullptr;
				DWORD64 establisher = 0;
				RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, pc, entry, &ctx, &handler_data, &establisher, nullptr);
			}
		}
		return;
#elif defined(_M_ARM64) || defined(__aarch64__)
		CONTEXT ctx = *p_context;
		for (; index < 100; index++) {
			const DWORD64 pc = ctx.Pc;
			if (pc == 0) {
				break;
			}
			write_frame(index, (uintptr_t)pc);
			DWORD64 image_base = 0;
			PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(pc, &image_base, nullptr);
			if (!entry) {
				if (ctx.Lr == 0 || ctx.Lr == ctx.Pc) {
					break;
				}
				ctx.Pc = ctx.Lr;
			} else {
				PVOID handler_data = nullptr;
				DWORD64 establisher = 0;
				RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, pc, entry, &ctx, &handler_data, &establisher, nullptr);
			}
		}
		return;
#endif
	}
	// 32-bit x86, or no exception record: walk the stack of this thread.
	void *frames[100];
	const USHORT n = CaptureStackBackTrace(0, 100, frames, nullptr);
	for (USHORT i = 0; i < n; i++) {
		write_frame((int)i, (uintptr_t)frames[i]);
	}
}

void write_modules_and_memory() {
	writer.line("----------------------------------------------------------------");
	writer.line("Modules in the backtrace. The symbol key (time stamp + size) finds the PDB on a symbol server; the PDB id is its GUID and age:");
	for (int i = 0; i < module_count; i++) {
		const ModuleInfo &m = modules[i];
		writer.text("  ");
		writer.path(m.name);
		writer.text("  base ");
		writer.hex(m.base);
		writer.text("  symbol key ");
		char key[32];
		snprintf(key, sizeof(key), "%08X%x", (unsigned)m.timestamp, (unsigned)m.size);
		writer.text(key);
		if (m.has_pdb) {
			writer.text("  PDB id ");
			char guid[80];
			snprintf(guid, sizeof(guid), "%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%02X%x",
					m.guid[3], m.guid[2], m.guid[1], m.guid[0], m.guid[5], m.guid[4], m.guid[7], m.guid[6],
					m.guid[8], m.guid[9], m.guid[10], m.guid[11], m.guid[12], m.guid[13], m.guid[14], m.guid[15], (unsigned)m.age);
			writer.text(guid);
			writer.text("  ");
			writer.text(m.pdb_name);
		}
		writer.newline();
	}

	// Process memory, through kernel32 so that the release build needs no extra library.
	typedef BOOL(WINAPI * GetProcessMemoryInfoFn)(HANDLE, PROCESS_MEMORY_COUNTERS *, DWORD);
	typedef BOOL(WINAPI * EnumProcessModulesFn)(HANDLE, HMODULE *, DWORD, LPDWORD);
	HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
	GetProcessMemoryInfoFn get_memory = kernel32 ? (GetProcessMemoryInfoFn)GetProcAddress(kernel32, "K32GetProcessMemoryInfo") : nullptr;
	if (get_memory) {
		PROCESS_MEMORY_COUNTERS pmc = {};
		pmc.cb = sizeof(pmc);
		if (get_memory(GetCurrentProcess(), &pmc, sizeof(pmc))) {
			writer.line("Process memory:");
			writer.text("  working set ");
			writer.dec((int64_t)(pmc.WorkingSetSize / (1024 * 1024)));
			writer.text(" MiB, peak working set ");
			writer.dec((int64_t)(pmc.PeakWorkingSetSize / (1024 * 1024)));
			writer.text(" MiB, committed ");
			writer.dec((int64_t)(pmc.PagefileUsage / (1024 * 1024)));
			writer.line(" MiB");
		}
	}

	// All loaded modules by file name: shows which graphics driver and overlays were in the process.
	EnumProcessModulesFn enum_modules = kernel32 ? (EnumProcessModulesFn)GetProcAddress(kernel32, "K32EnumProcessModules") : nullptr;
	if (enum_modules) {
		static HMODULE handles[256];
		DWORD needed = 0;
		if (enum_modules(GetCurrentProcess(), handles, sizeof(handles), &needed)) {
			writer.line("Loaded modules:");
			const DWORD count = needed / sizeof(HMODULE) < 256 ? needed / sizeof(HMODULE) : 256;
			for (DWORD i = 0; i < count; i++) {
				wchar_t wide[520];
				if (GetModuleFileNameW(handles[i], wide, 520) > 0) {
					static char utf8[1100];
					wide_to_utf8(wide, utf8, sizeof(utf8));
					writer.text("  ");
					writer.path(utf8);
					writer.newline();
				}
			}
		}
	}
}

} // namespace

bool crash_report_windows_write(EXCEPTION_POINTERS *p_exception, const char *p_reason) {
	if (report_written) {
		return true;
	}
	if (!CrashReport::should_write_report() || !CrashReport::open_report(writer)) {
		return false;
	}
	report_written = true;

	CrashReport::write_banner(writer);

	if (p_exception && p_exception->ExceptionRecord) {
		const EXCEPTION_RECORD *rec = p_exception->ExceptionRecord;
		writer.text("Reason: exception ");
		writer.hex(rec->ExceptionCode, 8);
		writer.text(", ");
		writer.line(get_exception_name(rec->ExceptionCode));
		writer.text("Exception address: ");
		writer.hex((uint64_t)(uintptr_t)rec->ExceptionAddress);
		writer.newline();
		if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2) {
			writer.text("Access violation: ");
			writer.text(rec->ExceptionInformation[0] == 0 ? "reading " : (rec->ExceptionInformation[0] == 1 ? "writing " : "executing "));
			writer.hex((uint64_t)rec->ExceptionInformation[1]);
			writer.newline();
		}
	} else if (p_reason) {
		writer.text("Reason: ");
		writer.line(p_reason);
	}
	writer.text("Crashing thread: ");
	writer.dec(GetCurrentThreadId());
	writer.line(GetCurrentThreadId() == main_thread_id ? " (main thread)" : "");

	CrashReport::write_environment(writer);

	writer.line("================================================================");
	writer.line("C++ backtrace. Each entry is module+offset, where the offset is relative to the module's load address.");
	writer.line("To get function names and lines, use tools/godot-noa/resolve_crash_report.py with the matching PDB.");
	write_backtrace(p_exception ? p_exception->ContextRecord : nullptr);

	write_modules_and_memory();
	CrashReport::write_log_tail(writer);
	CrashReport::write_footer(writer);

	const char *prefix = "\nThe program crashed. A crash report was saved to: ";
	DWORD written = 0;
	HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
	if (err && err != INVALID_HANDLE_VALUE) {
		WriteFile(err, prefix, (DWORD)strlen(prefix), &written, nullptr);
		WriteFile(err, CrashReport::get_report_path(), (DWORD)strlen(CrashReport::get_report_path()), &written, nullptr);
		WriteFile(err, "\n", 1, &written, nullptr);
	}
	return true;
}

void crash_report_windows_begin_details() {
	if (report_written && !report_closed) {
		writer.line("");
		writer.line("Extra details, written after the report above was complete (symbols need a build with debug info):");
		writer.flush();
		CrashReport::set_mirror(writer.get_handle());
	}
}

void crash_report_windows_end_details() {
	CrashReport::set_mirror(-1);
	if (report_written && !report_closed) {
		writer.close();
		report_closed = true;
	}
}

static LONG WINAPI crash_report_exception_filter(EXCEPTION_POINTERS *p_exception) {
	OS *os = OS::get_singleton();
	if ((os && os->is_disable_crash_handler()) || IsDebuggerPresent()) {
		return previous_filter ? previous_filter(p_exception) : EXCEPTION_CONTINUE_SEARCH;
	}
	if (os && os->is_crash_handler_silent()) {
		std::_Exit(0);
	}
	if (!crash_in_progress.exchange(true)) {
		crash_report_windows_write(p_exception, nullptr);
	}
	// Let the previous handler (the C runtime, or Windows Error Reporting) run as before.
	return previous_filter ? previous_filter(p_exception) : EXCEPTION_CONTINUE_SEARCH;
}

static void crash_report_abort_handler(int p_signal) {
	if (OS::get_singleton() && (OS::get_singleton()->is_disable_crash_handler() || OS::get_singleton()->is_crash_handler_silent())) {
		return;
	}
	if (!crash_in_progress.exchange(true)) {
		crash_report_windows_write(nullptr, "abort() was called, for example by a failed assertion or a fatal runtime error");
	}
	signal(SIGABRT, SIG_DFL);
	raise(SIGABRT);
}

void crash_report_windows_install() {
	if (filter_installed) {
		return;
	}
	filter_installed = true;
	CrashReport::initialize();
	main_thread_id = GetCurrentThreadId();

	// Leave room to run the handler after a stack overflow.
	ULONG guarantee = 128 * 1024;
	SetThreadStackGuarantee(&guarantee);

	previous_filter = SetUnhandledExceptionFilter(crash_report_exception_filter);
	signal(SIGABRT, crash_report_abort_handler);
}

void crash_report_windows_uninstall() {
	if (!filter_installed) {
		return;
	}
	filter_installed = false;
	SetUnhandledExceptionFilter(previous_filter);
	signal(SIGABRT, SIG_DFL);
}
