#!/usr/bin/env python3
"""Builds the optional packages below misc/noa/packages/ into ZIP files and catalog entries.

Every folder misc/noa/packages/<id>/ with a package.json is one package. The package manager's extension
catalog (docs/godot-noa/PACKAGES.md) installs a ZIP from an https address after checking its SHA-256, so
this script writes, for each package:

    misc/noa/extensions/packages/<id>-<version>.zip    the files of the package's addon folder, plus LICENSE-NOA.md
    misc/noa/extensions/catalog/<id>.json              the catalog entry (address and SHA-256 of that ZIP)
    misc/noa/extensions/catalog/index.json             the list of all entries

Run it after changing anything below misc/noa/packages/ (and raise the version in package.json when
the files changed), then commit the results:

    python3 tools/godot-noa/make_package.py            build all packages
    python3 tools/godot-noa/make_package.py --check    check that the ZIPs and entries match the sources

A published ZIP <id>-<version>.zip is never replaced with different content: people who installed that version
have its SHA-256 in their packages.json and could not restore it. Raise the version in package.json instead.
--force replaces it anyway (only for a version nobody has downloaded yet). A ZIP whose content is already
right is kept as it is, so its hash does not change.

The ZIP is written with fixed times and a fixed order. The check does not compare the ZIP bytes with a new
build (they depend on the zlib version) but its content, file by file, and the catalog's hash with the
committed ZIP.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import zipfile
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[2]
PACKAGES = ROOT / "misc" / "noa" / "packages"
ZIPS = ROOT / "misc" / "noa" / "extensions" / "packages"
CATALOG = ROOT / "misc" / "noa" / "extensions" / "catalog"
LICENSE_FILE = ROOT / "LICENSE-NOA.md"
BASE_URL = "https://raw.githubusercontent.com/Noa3/Godot-Noa/master/misc/noa/extensions/packages/"
FIXED_TIME = (2026, 12, 26, 0, 0, 0)
SKIP_NAMES = {".DS_Store", "Thumbs.db"}


def sha256_of(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def load_meta(package_dir: Path) -> dict[str, Any]:
    with open(package_dir / "package.json", encoding="utf-8") as fh:
        meta: dict[str, Any] = json.load(fh)
    for key in ("id", "name", "version", "description", "install_to", "addon_dir"):
        if not isinstance(meta.get(key), str) or not meta[key]:
            raise SystemExit(f"{package_dir}/package.json: '{key}' is missing")
    if meta["id"] != package_dir.name:
        raise SystemExit(f"{package_dir}/package.json: id must be the folder name")
    return meta


def package_files(package_dir: Path, meta: dict[str, Any]) -> dict[str, bytes]:
    """The files of the ZIP: name inside the ZIP -> content."""
    addon_dir = package_dir / meta["addon_dir"]
    if not addon_dir.is_dir():
        raise SystemExit(f"{addon_dir} does not exist")
    prefix = meta["addon_dir"].strip("/")
    files: dict[str, bytes] = {}
    for path in sorted(addon_dir.rglob("*")):
        relative = path.relative_to(addon_dir)
        if (
            path.is_file()
            and path.name not in SKIP_NAMES
            and path.suffix != ".pyc"
            and not any(part.startswith(".") or part == "__pycache__" for part in relative.parts)
        ):
            files[f"{prefix}/{relative.as_posix()}"] = path.read_bytes()
    files[f"{prefix}/LICENSE-NOA.md"] = LICENSE_FILE.read_bytes()
    return files


def write_zip(target: Path, files: dict[str, bytes]) -> None:
    target.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in sorted(files):
            info = zipfile.ZipInfo(name, FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            info.create_system = 3
            archive.writestr(info, files[name])


def zip_matches(target: Path, expected: dict[str, bytes]) -> bool:
    """True if the ZIP holds exactly these files with this content (compared member by member, not as bytes)."""
    try:
        with zipfile.ZipFile(target) as archive:
            names = sorted(archive.namelist())
            return names == sorted(expected) and all(archive.read(name) == expected[name] for name in names)
    except (zipfile.BadZipFile, OSError):
        return False


def catalog_entry(meta: dict[str, Any], zip_name: str, digest: str) -> dict[str, Any]:
    entry: dict[str, Any] = {
        "id": meta["id"],
        "name": meta["name"],
        "version": meta["version"],
        "description": meta["description"],
        "license": meta.get("license", "LICENSE-NOA.md"),
        "install_to": meta["install_to"],
        "notes": meta.get("notes", []),
        "download_url": BASE_URL + zip_name,
        "sha256": digest,
    }
    # Optional catalog fields for groups and search (docs/godot-noa/PACKAGES.md).
    for key in ("category", "tags", "depends", "renderers"):
        if key in meta:
            entry[key] = meta[key]
    return entry


def package_dirs() -> list[Path]:
    return sorted(p for p in PACKAGES.iterdir() if (p / "package.json").is_file())


def build(only: str | None = None, force: bool = False) -> None:
    selected = [p for p in package_dirs() if only is None or p.name == only]
    # Refuse before anything is written: a published version must not change.
    conflicts: list[str] = []
    for package_dir in selected:
        meta = load_meta(package_dir)
        target = ZIPS / f"{meta['id']}-{meta['version']}.zip"
        if target.exists() and not zip_matches(target, package_files(package_dir, meta)):
            conflicts.append(
                f"{target.name} is already published with different content. Raise the version in {package_dir.name}/package.json (currently {meta['version']}) and run this again."
            )
    if conflicts and not force:
        for conflict in conflicts:
            print("ERROR:", conflict, file=sys.stderr)
        raise SystemExit("Nothing was written. Use --force only for a version nobody has downloaded yet.")
    ids: list[str] = []
    for package_dir in selected:
        meta = load_meta(package_dir)
        zip_name = f"{meta['id']}-{meta['version']}.zip"
        target = ZIPS / zip_name
        files = package_files(package_dir, meta)
        if target.exists() and zip_matches(target, files):
            print(f"{zip_name} is up to date, kept")
        else:
            if target.exists():
                print(f"{zip_name} exists with different content, replaced (--force)")
            write_zip(target, files)
        digest = sha256_of(target.read_bytes())
        CATALOG.mkdir(parents=True, exist_ok=True)
        with open(CATALOG / f"{meta['id']}.json", "w", encoding="utf-8", newline="\n") as fh:
            json.dump(catalog_entry(meta, zip_name, digest), fh, indent="\t", ensure_ascii=False)
            fh.write("\n")
        ids.append(meta["id"])
        print(f"{zip_name}: {target.stat().st_size} bytes, sha256 {digest}")
    # Entries of other kinds (for example the Steam entry) stay in the index.
    index_path = CATALOG / "index.json"
    entries: list[str] = []
    if index_path.is_file():
        with open(index_path, encoding="utf-8") as fh:
            entries = [e for e in json.load(fh).get("entries", []) if isinstance(e, str)]
    for package_id in ids:
        if f"{package_id}.json" not in entries:
            entries.append(f"{package_id}.json")
    with open(index_path, "w", encoding="utf-8", newline="\n") as fh:
        json.dump({"entries": entries}, fh)
        fh.write("\n")


def check() -> int:
    problems: list[str] = []
    for package_dir in package_dirs():
        meta = load_meta(package_dir)
        zip_name = f"{meta['id']}-{meta['version']}.zip"
        target = ZIPS / zip_name
        entry_path = CATALOG / f"{meta['id']}.json"
        if not target.is_file() or not entry_path.is_file():
            problems.append(f"{meta['id']}: ZIP or catalog entry is missing (run make_package.py)")
            continue
        with open(entry_path, encoding="utf-8") as fh:
            entry = json.load(fh)
        if entry.get("sha256") != sha256_of(target.read_bytes()):
            problems.append(f"{meta['id']}: the catalog's sha256 is not the hash of {zip_name}")
        if entry.get("download_url") != BASE_URL + zip_name or entry.get("version") != meta["version"]:
            problems.append(f"{meta['id']}: address or version in the catalog entry is wrong")
        expected = package_files(package_dir, meta)
        with zipfile.ZipFile(target) as archive:
            names = sorted(archive.namelist())
            if names != sorted(expected):
                problems.append(f"{meta['id']}: the ZIP has other files than the source folder")
            else:
                for name in names:
                    if archive.read(name) != expected[name]:
                        problems.append(f"{meta['id']}: {name} differs from the source (raise the version and rebuild)")
    for problem in problems:
        print("PROBLEM:", problem)
    print("RESULT:", "FAIL" if problems else "PASS")
    return 1 if problems else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=(__doc__ or "").split("\n")[0])
    parser.add_argument("--check", action="store_true", help="check that ZIPs and catalog entries match the sources")
    parser.add_argument("--only", metavar="ID", help="build only this package (the other ZIPs stay untouched)")
    parser.add_argument(
        "--force", action="store_true", help="replace a ZIP of the same version even if its content differs"
    )
    args = parser.parse_args()
    if args.check:
        return check()
    build(args.only, args.force)
    return 0


if __name__ == "__main__":
    sys.exit(main())
