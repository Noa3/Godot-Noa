#!/usr/bin/env python3
"""Checks that the key names read by the Unity converters exist in Unity files.

known_keys.txt lists the key names Unity writes. Every m_ key a converter reads through get()/has()
must be listed there, so a misspelled or invented name (like m_States for m_ChildStates) fails.
Usage: python3 tools/godot-noa/tests/unity_keys/check.py
"""

import os
import re
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, "..", "..", "..", ".."))
conv = os.path.join(root, "modules", "unity_import")

allowed: set[str] = set()
unverified: set[str] = set()
cur = ""
for line in open(os.path.join(here, "known_keys.txt"), encoding="utf-8"):
    line = line.rstrip("\n")
    if not line or line.startswith("#"):
        continue
    m = re.match(r"\[(.+)\]$", line)
    if m:
        cur = m.group(1)
        continue
    names = line.split(":", 1)[1].split()
    (unverified if cur == "unverified" else allowed).update(names)
allowed |= unverified

bad = 0
for path in sorted(os.listdir(conv)):
    if not path.endswith(".cpp"):
        continue
    src = open(os.path.join(conv, path), encoding="utf-8").read()
    # A key split in two literals to keep spell checkers quiet is joined first.
    src = re.sub(r'"\s*\n\s*"', "", src)
    for key in sorted(set(re.findall(r'\b(?:get|has)\("(m_[A-Za-z0-9_]+)"', src))):
        if key not in allowed:
            print(f"{path}: key '{key}' is not in known_keys.txt: check the spelling against a Unity file")
            bad += 1
print(f"unity_keys: {len(unverified)} keys are only documented, not seen in sample files")
print("unity_keys: ALL OK" if not bad else f"unity_keys: {bad} unknown key(s)")
sys.exit(1 if bad else 0)
