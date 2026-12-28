"""Makes the test archives for the .tar.gz install of tool packages (see run.gd).

Usage: python3 -I make_archives.py <output folder>
"""

import gzip
import io
import sys
import tarfile
from pathlib import Path
from typing import Any


def make(out: Path, name: str, entries: list[dict[str, Any]], fmt: int = tarfile.PAX_FORMAT) -> None:
    with tarfile.open(out / f"{name}.tar.gz", "w:gz", format=fmt) as t:
        for e in entries:
            ti = tarfile.TarInfo(e["name"])
            ti.type = e.get("type", tarfile.REGTYPE)
            ti.mode = e.get("mode", 0o644)
            if ti.type == tarfile.REGTYPE:
                data = e.get("data", b"hello\n")
                ti.size = len(data)
                t.addfile(ti, io.BytesIO(data))
            else:
                ti.linkname = e.get("link", "")
                t.addfile(ti)


def main() -> None:
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    long_dir = "d" * 60 + "/" + "e" * 60
    make(
        out,
        "good",
        [
            {"name": "pkg/", "type": tarfile.DIRTYPE, "mode": 0o755},
            {"name": "pkg/bin/tool", "data": b"#!/bin/sh\necho hi\n", "mode": 0o755},
            {"name": "pkg/lib/libx.so.1.2", "data": b"LIB" * 1000},
            {"name": "pkg/lib/libx.so.1", "type": tarfile.SYMTYPE, "link": "libx.so.1.2"},
            {"name": "pkg/lib/libx.so", "type": tarfile.SYMTYPE, "link": "libx.so.1"},
            {"name": f"pkg/{long_dir}/long.txt", "data": b"long"},
            {"name": "other/ignored.txt"},
        ],
    )
    make(
        out,
        "goodgnu",
        [{"name": "pkg/bin/tool", "data": b"x", "mode": 0o755}, {"name": f"pkg/{long_dir}/long.txt", "data": b"long"}],
        fmt=tarfile.GNU_FORMAT,
    )
    make(out, "dotdot", [{"name": "pkg/../evil.txt"}])
    make(out, "dotdot2", [{"name": "pkg/a/../../../evil.txt"}])
    make(out, "abs", [{"name": "/tmp/evil_abs.txt"}])
    make(
        out,
        "symout",
        [
            {"name": "pkg/bin/tool", "data": b"x"},
            {"name": "pkg/lib/l", "type": tarfile.SYMTYPE, "link": "../../outside"},
        ],
    )
    make(out, "symabs", [{"name": "pkg/lib/l", "type": tarfile.SYMTYPE, "link": "/etc/passwd"}])
    make(out, "symdir", [{"name": "pkg/lib/l", "type": tarfile.SYMTYPE, "link": "sub/x"}])
    make(out, "hard", [{"name": "pkg/a", "data": b"x"}, {"name": "pkg/b", "type": tarfile.LNKTYPE, "link": "pkg/a"}])
    make(out, "fifo", [{"name": "pkg/f", "type": tarfile.FIFOTYPE}])
    good = (out / "good.tar.gz").read_bytes()
    (out / "trunc.tar.gz").write_bytes(good[: len(good) // 2])
    raw = bytearray(gzip.decompress(good))
    raw[0] ^= 1
    (out / "badsum.tar.gz").write_bytes(gzip.compress(bytes(raw)))


if __name__ == "__main__":
    main()
