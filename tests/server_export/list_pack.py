#!/usr/bin/env python3
"""Prints the file names inside a .pck (format 2 to 4, not encrypted), one per line. Used by run_test.sh."""

import struct
import sys

d = open(sys.argv[1], "rb").read()
magic, ver, major, minor, patch, flags = struct.unpack_from("<IIIIII", d, 0)
assert magic == 0x43504447, "not a pck"
base, dir_offset = struct.unpack_from("<QQ", d, 24)
(count,) = struct.unpack_from("<I", d, dir_offset)
o = dir_offset + 4
for _ in range(count):
    (length,) = struct.unpack_from("<I", d, o)
    o += 4
    print(d[o : o + length].rstrip(b"\0").decode())
    o += length + 16 + 16 + 4
