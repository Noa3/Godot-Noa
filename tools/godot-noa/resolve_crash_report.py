#!/usr/bin/env python3
"""Adds function names and source lines to a GodotN crash report.

A crash report only holds `module+offset` for each backtrace entry, because an exported game has no
symbols. If you still have the symbol file of the build that crashed, this script resolves them later:

    resolve_crash_report.py crash_20261229-063000_1234.txt --symbols godot.linuxbsd.template_release.x86_64.debug
    resolve_crash_report.py crash_20261229-063000_1234.txt --symbols build/symbols/      (a folder is searched)

Linux: the symbol file is the unstripped program or the separate `.debug` file (build with
`debug_symbols=yes separate_debug_symbols=yes`). The build id in the report must match the file's.
Needs `addr2line` (binutils, or llvm-addr2line with --tool).

Windows: pass the .exe or .dll with its .pdb next to it. Needs `llvm-symbolizer` (use --tool llvm-symbolizer).

The report itself is not changed; the resolved text is printed.
"""

import argparse
import os
import re
import subprocess
import sys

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


def resolve(tool, symbol_file, offsets, windows):
    if windows or "symbolizer" in tool:
        cmd = [tool, "--obj=" + symbol_file, "--relative-address", "--demangle", "--inlining"] + offsets
    else:
        cmd = [tool, "-e", symbol_file, "-f", "-C", "-i", "-p"] + offsets
    out = subprocess.run(cmd, capture_output=True, text=True, check=False).stdout
    return out.strip().split("\n\n" if "symbolizer" in tool else "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("report")
    ap.add_argument("--symbols", action="append", default=[], help="symbol file or folder to search (repeatable)")
    ap.add_argument("--tool", default=None, help="addr2line (default) or llvm-addr2line / llvm-symbolizer")
    args = ap.parse_args()

    lines = open(args.report, encoding="utf-8", errors="replace").read().split("\n")
    build_ids = {}
    for line in lines:
        m = MODULE_RE.match(line)
        if m and m.group(3):
            build_ids[os.path.basename(m.group(1).replace("\\", "/"))] = m.group(3)

    windows = any(".dll" in line.lower() or ".exe" in line.lower() for line in lines[:60])
    tool = args.tool or ("llvm-symbolizer" if windows else "addr2line")

    out = []
    previous_was_trampoline = False
    first = True
    for line in lines:
        out.append(line)
        m = FRAME_RE.match(line)
        if not m:
            continue
        module, offset, rest = m.group(3).strip(), int(m.group(4), 16), m.group(5)
        want = build_ids.get(os.path.basename(module.replace("\\", "/")))
        symbol_file = find_symbol_file(module, want, args.symbols)
        # Entries are return addresses (the instruction after the call), except the one where the crash happened.
        exact = first or previous_was_trampoline
        first = False
        previous_was_trampoline = "restore_rt" in rest or "sigreturn" in rest
        if not symbol_file:
            continue
        addr = offset if (exact or windows) else offset - 1
        try:
            result = resolve(tool, symbol_file, [hex(addr)], windows)
        except FileNotFoundError:
            sys.exit(f"Could not run {tool}. Install binutils (addr2line) or LLVM (llvm-symbolizer).")
        for r in result:
            for part in r.split("\n"):
                if part.strip() and "??" not in part:
                    out.append("      -> " + part.strip())
    print("\n".join(out))


if __name__ == "__main__":
    main()
