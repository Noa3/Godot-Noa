# Crash reports

When the editor or an exported game crashes on **Linux or Windows**, GodotN writes a text file with what a developer needs to find the cause. The file stays on the computer it was written on. **Nothing is sent anywhere.**

Upstream Godot prints a backtrace to the terminal, and only in the editor and in debug exports. A release export (what players run) crashes without a trace. This feature writes the report for all builds.

## Where the file is

| Who crashed | Folder |
|---|---|
| An exported game, or a game run from the editor | `user://crash_reports/` of the project (for example `~/.local/share/godot/app_userdata/<Project>/crash_reports/`) |
| The editor or the project manager | `crash_reports/` in the editor data folder (menu *Editor > Open Crash Reports Folder*) |
| Very early crashes, before the project is known | the editor data folder; if that fails, the system temp folder |

File name: `crash_<date>-<time in UTC>_<process id>.txt`. At most 20 files are kept, the newest ones (`debug/settings/crash_handler/max_reports`); old ones are removed when the game or editor starts.

At the **next editor start**, a notice says that a crash report was saved, with a button that shows the file. It looks in the editor folder and in the open project's folder.

## What is in it

- engine version and commit, build kind (editor, template debug or release), architecture, executable
- the system, CPU, memory, display driver, **GPU name, vendor, graphics API and renderer**, command line, project name
- the signal or exception (for example `SIGSEGV`, `SIGILL` which `OS.crash()` and `CRASH_NOW` produce, `SIGABRT`), the fault address, the crashing thread, process memory, uptime and frames drawn
- **events noted before the crash**, so that GPU problems are told apart from engine bugs. Today: a Vulkan device loss (`VK_ERROR_DEVICE_LOST`, for example after a driver reset or timeout) on queue submit or present, and video memory exhaustion on present.
- the **C++ backtrace as `module+offset`**, and the list of loaded modules with their **build ids** (Linux) or symbol key and PDB id (Windows)
- the **script stack** (GDScript, C#) of the crashing thread. In release builds GDScript only has one if the project setting `debug/settings/gdscript/always_track_call_stacks` is on.
- the **last log lines** (about 64 KB, errors marked with `!`)

In builds with debugging (editor, debug template) the old terminal backtrace with function names is kept, and what it prints is added to the end of the file too.

## What is hidden

The home folder and the user name inside the usual user folders (`/home/<user>`, `/Users/<user>`, `C:\Users\<user>`) are replaced by `~` in paths, the command line and the log lines. Other private text in log lines (for example something the game prints itself) is not touched: read a report before you share it. The project name is in the file.

## Turning it off

- Project setting `debug/settings/crash_handler/write_report` (default on). The developer sets it in the project; there is no switch for players. With it off the game neither creates the `crash_reports` folder nor deletes old reports at start.
- `--disable-crash-handler` on the command line.

## Getting function names later

An exported release build has no symbols, so the file only has `module+offset`. Keep the symbol file of every build you ship:

- Linux: build the template with `debug_symbols=yes separate_debug_symbols=yes` and keep the `.debug` file (the build id in the report must match it).
- Windows: keep the `.pdb` next to the `.exe` you shipped.

Then:

```
tools/godot-noa/resolve_crash_report.py crash_20261229-063000_1234.txt --symbols path/to/godot.linuxbsd.template_release.x86_64.debug
tools/godot-noa/resolve_crash_report.py crash_....txt --symbols path/to/symbols_folder/
```

It prints the report with `-> function at file:line` under each entry. It needs `addr2line` (binutils) on Linux and `llvm-symbolizer` on Windows. The report is not changed.

## Trying it

In a GDScript: `OS.crash("test")`. The game dies and writes a report. Run the same in an exported release build to see what a player's crash looks like.

## How it is built, and limits

- `core/os/crash_report.{h,cpp}`: the report writer and a recorder for the last log lines (a fixed ring, installed as one more logger). Everything that runs *inside* the crashed process uses only fixed buffers and system calls: no allocation, no engine calls.
- Linux: `platform/linuxbsd/crash_handler_linuxbsd.cpp` handles `SIGSEGV`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGABRT` and `SIGTRAP`. It runs on an extra stack, so a stack overflow of the main thread is reported too. Other threads that overflow their stack cannot run the handler. A timer ends the process if the handler hangs: after 10 seconds while the main report is written, after 5 seconds (15 in debug builds) for the second stage. It ends with the signal that caused the crash, not with an alarm, and the report says that it was stopped.
- Windows: `platform/windows/crash_handler_windows_report.cpp` is an unhandled exception filter plus an `abort()` handler. It unwinds with `RtlVirtualUnwind` and does not need the debug help library, so it is in release builds too.
- The script stack and, in debug builds, the symbolized backtrace are written **after** the main report is complete, because they allocate and start programs. If they hang or crash, the report is still there. They are skipped when the crash is inside the C library (`abort()`, the memory allocator): after heap damage the malloc lock can be held by the crashing thread, and anything that allocates or starts a program would wait for it. The report then names the message of the C library, for example `realloc(): invalid next size`. Several threads crashing at the same moment write one report; the others wait.
- Not covered: macOS, Android, web, iOS (their own crash tools stay as they are), and failures that kill the process without a signal (the system out-of-memory killer, `kill -9`).
