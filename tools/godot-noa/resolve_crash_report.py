#!/usr/bin/env python3
"""Adds function names and source lines to a GodotN crash report.

A crash report only holds `module+offset` for each backtrace entry, because an exported game has no
symbols. If you still have the symbol file of the build that crashed, this script resolves them later:

    resolve_crash_report.py crash_20261229-063000_1234.txt --symbols godot.linuxbsd.template_release.x86_64.debug
    resolve_crash_report.py crash_20261229-063000_1234.txt --symbols build/symbols/      (a folder is searched)

Linux: the symbol file is the unstripped program or the separate `.debug` file (build with
`debug_symbols=yes separate_debug_symbols=yes`). The build id in the report must match the file's.
Needs `llvm-addr2line` (fast: under a second for a 1.6 GB symbol file) or GNU `addr2line` (binutils; it reads all the
DWARF first, 40 s for the same file). The LLVM one is used if it is installed; --tool chooses.

Windows: pass the .exe or .dll with its .pdb next to it. Needs `llvm-symbolizer` (use --tool llvm-symbolizer).

The report itself is not changed; the resolved text is printed.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys

SYSTEM_PREFIXES = ("/lib/", "/lib64/", "/usr/lib/", "/usr/lib64/", "linux-vdso")
FRAME_RE = re.compile(r"^\s*\[(\d+)\]\s+(0x[0-9a-fA-F]+)\s+(.*?)\+(0x[0-9a-fA-F]+)(.*)$")
MODULE_RE = re.compile(
    r"^\s+(.*?)(?: \(main program\))?\s+load base (0x[0-9a-fA-F]+)\s+range .*?(?:\s+build id ([0-9a-f]+))?\s*$"
)


def read_build_id(path):
    try:
        out = subprocess.run(["readelf", "-n", path], capture_output=True, text=True, check=False).stdout
    except FileNotFoundError:
        return None
    m = re.search(r"Build ID:\s*([0-9a-f]+)", out)
    return m.group(1) if m else None


_build_id_cache = {}


def cached_build_id(path):
    if path not in _build_id_cache:
        _build_id_cache[path] = read_build_id(path)
    return _build_id_cache[path]


def candidate_files(symbols):
    """Every file that could hold the symbols: the given files, and in folders the usual symbol file names."""
    for entry in symbols:
        if os.path.isdir(entry):
            for root, _dirs, files in os.walk(entry):
                for name in files:
                    if name.endswith((".debug", ".debugsymbols", ".dbg", ".pdb")) or ".so" in name:
                        yield os.path.join(root, name)
        else:
            yield entry


def find_symbol_file(module, build_id, symbols):
    """The file for a module: the one with the same build id (Linux, the name does not matter, an exported game is
    usually renamed), otherwise the one with a matching name (Windows)."""
    base = os.path.basename(module.replace("\\", "/"))
    stem = re.sub(r"\.(exe|dll)$", "", base, flags=re.I)
    by_name = None
    for path in candidate_files(symbols):
        if build_id and cached_build_id(path) == build_id:
            return path
        if os.path.basename(path) in (base, base + ".debug", base + ".debugsymbols", stem + ".pdb") and by_name is None:
            by_name = path
    return by_name if not build_id else None


def describe_symbol_file(path):
    """What a symbol file can give: (has_line_info, has_symbol_table). Unknown (no readelf, a PDB) counts as both."""
    try:
        out = subprocess.run(["readelf", "-S", "-W", path], capture_output=True, text=True, check=False).stdout
    except FileNotFoundError:
        return True, True
    if "Section Headers" not in out:
        return True, True
    # A .debug_info section can exist without content (NOBITS) when the file only points to a separate file.
    has_lines = bool(re.search(r"\.debug_(info|line)\s+(PROGBITS|MIPS_DWARF)", out))
    has_symtab = ".symtab" in out
    return has_lines, has_symtab


def pair_symbolizer_lines(lines):
    """llvm-symbolizer prints the function and the 'file:line:column' of each (inlined) frame on separate lines."""
    if len(lines) % 2:
        return lines
    out = []
    for i in range(0, len(lines), 2):
        func, where = lines[i].strip(), lines[i + 1].strip()
        where = re.sub(r"(:\d+):\d+$", r"\1", where)  # drop the column
        prefix = "(inlined by) " if i else ""
        out.append(f"{prefix}{func}" if func.startswith("??") else f"{prefix}{func} at {where}")
    return out


def find_fast_tool():
    """GNU addr2line reads all the DWARF of a big symbol file first (40 s for 1.6 GB), LLVM's tools only what they
    need (under a second), so LLVM's is the default where it is installed."""
    for name in ["llvm-addr2line"] + [f"llvm-addr2line-{v}" for v in range(25, 9, -1)]:
        if shutil.which(name):
            return name
    return None


def run_tool(tool, symbol_file, offsets, windows):
    """Resolve all offsets of one module in one process: loading a big symbol file is the slow part, not the lookups.
    Returns one list of text lines per offset, in the same order."""
    try:
        if windows or "symbolizer" in tool:
            cmd = [tool, "--obj=" + symbol_file, "--relative-address", "--demangle", "--inlining"] + [
                hex(o) for o in offsets
            ]
            out = subprocess.run(cmd, capture_output=True, text=True, check=False).stdout
            groups = (
                [pair_symbolizer_lines(g.split("\n")) for g in out.strip("\n").split("\n\n")] if out.strip() else []
            )
            groups += [[] for _ in range(len(offsets) - len(groups))]
            return groups[: len(offsets)]
        # -a puts "0x...:" in front of each address' result, which is how the results are told apart (an address can
        # give several lines when functions are inlined).
        cmd = [tool, "-e", symbol_file, "-a", "-f", "-C", "-i", "-p"] + [hex(o) for o in offsets]
        out = subprocess.run(cmd, capture_output=True, text=True, check=False).stdout
    except FileNotFoundError:
        sys.exit(f"Could not run {tool}. Install binutils (addr2line) or LLVM (llvm-symbolizer).")
    results = []
    for line in out.split("\n"):
        m = re.match(r"^0x[0-9a-fA-F]+:\s*(.*)$", line)
        if m:
            results.append([m.group(1)])
        elif results and line.strip():
            results[-1].append(line)
    results += [[] for _ in range(len(offsets) - len(results))]
    return results[: len(offsets)]


def clean(line, has_lines):
    """The text to show for one result line, or None when it says nothing. Without debug info addr2line still gives the
    function name from the symbol table, as 'name at ??:0'."""
    line = line.strip()
    if not line or line.startswith("??"):
        return None
    line = re.sub(r"\s+at \?\?:(0|\?)$", "" if has_lines else "  (no line information)", line)
    return None if line.startswith("?? ") else line


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("report")
    ap.add_argument("--symbols", action="append", default=[], help="symbol file or folder to search (repeatable)")
    ap.add_argument(
        "--tool", default=None, help="llvm-addr2line if installed, else addr2line (default); or llvm-symbolizer"
    )
    args = ap.parse_args()

    with open(args.report, encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    build_ids = {}
    for line in lines:
        m = MODULE_RE.match(line)
        if m and m.group(3):
            build_ids[os.path.basename(m.group(1).replace("\\", "/"))] = m.group(3)

    windows = any(".dll" in line.lower() or ".exe" in line.lower() for line in lines[:60])
    fast_tool = None if (args.tool or windows) else find_fast_tool()
    tool = args.tool or ("llvm-symbolizer" if windows else (fast_tool or "addr2line"))

    # Pass 1: which frame goes to which symbol file, and at which address.
    frames = {}  # line index -> (module, symbol file, address)
    previous_was_trampoline = False
    first = True
    module_files = {}
    for i, line in enumerate(lines):
        m = FRAME_RE.match(line)
        if not m:
            continue
        module, offset, rest = m.group(3).strip(), int(m.group(4), 16), m.group(5)
        if module not in module_files:
            want = build_ids.get(os.path.basename(module.replace("\\", "/")))
            module_files[module] = find_symbol_file(module, want, args.symbols)
        # Entries are return addresses (the instruction after the call), except the one where the crash happened.
        exact = first or previous_was_trampoline
        first = False
        previous_was_trampoline = "restore_rt" in rest or "sigreturn" in rest
        if module_files[module]:
            frames[i] = (module, module_files[module], offset if (exact or windows) else offset - 1)

    # Pass 2: one tool run per symbol file.
    resolved = {}
    notes = []
    for module, path in module_files.items():
        if not path and not module.startswith(SYSTEM_PREFIXES):
            notes.append(f"No symbol file found for {module}: pass the file of the build that crashed with --symbols.")
    for path in sorted({f[1] for f in frames.values()}):
        mine = sorted(i for i, f in frames.items() if f[1] == path)
        unique = sorted({frames[i][2] for i in mine})
        results = run_tool(tool, path, unique, windows)
        if fast_tool and not any(clean(line, True) for r in results for line in r):
            # The LLVM tool found nothing (an unusual file): ask GNU addr2line, which is slow but reads everything.
            results = run_tool("addr2line", path, unique, windows)
        by_addr = dict(zip(unique, results))
        for i in mine:
            resolved[i] = by_addr.get(frames[i][2], [])
        if windows or "symbolizer" in tool:
            continue
        has_lines, has_symtab = describe_symbol_file(path)
        if not has_symtab and not has_lines:
            notes.append(
                f"{path} has no symbols at all (it is stripped); use the .debug file or the unstripped program."
            )
        elif not has_lines:
            notes.append(
                f"{path} has no line information (built without debug symbols); only function names from its symbol "
                "table are shown. Build with debug_symbols=yes (and separate_debug_symbols=yes) to get file and line."
            )

    out = []
    if notes:
        out += ["[resolver] " + n for n in notes] + [""]
    has_lines_of = {}
    for i, line in enumerate(lines):
        out.append(line)
        if i not in frames:
            continue
        path = frames[i][1]
        if path not in has_lines_of:
            has_lines_of[path] = windows or "symbolizer" in tool or describe_symbol_file(path)[0]
        for r in resolved.get(i, []):
            text = clean(r, has_lines_of[path])
            if text:
                out.append("      -> " + text)
    print("\n".join(out))


if __name__ == "__main__":
    main()
