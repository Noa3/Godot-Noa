# Packages and extensions

The package manager (Project > Tools > Package Manager...) manages `res://packages.json`.

## Packages

- Sources: a Git address (https, ssh, local folder) or a folder. Packages are installed to `res://packages/<name>`.
- Safety: names may contain only `A-Z a-z 0-9 . _ -`; no hooks or submodules, `.git` is removed, no symlinks.

## Extensions from a catalog

The **Extensions...** button in the package manager. A catalog is a folder on the network (`https://` only) with

- `index.json`: `{"entries": ["steam.json", ...]}`
- one JSON file per extension:

```json
{
  "id": "steam_ext",
  "name": "Steam",
  "version": "1.0",
  "description": "Steam integration",
  "install_to": "res://addons/steam_ext",
  "download_url": "https://example.org/steam_ext.zip",
  "sha256": "<64 hex characters of the zip file>",
  "requires_user_consent": { "title": "Steam", "text": "Text the developer must agree to." }
}
```

Rules:

- **Nothing is installed without a valid `sha256`.** If the hash of the download does not match, nothing is unpacked.
- `requires_user_consent`: the text is shown before the download; installation starts only after clicking "I agree".
- `install_to` is exactly one folder under `res://addons/` or `res://packages/`. Paths with `..`, absolute paths, `\`, `:` and symlinks in the zip are rejected.
- A single top-level folder in the zip (as in GitHub releases) is removed.
- If the zip is laid out like a project (`addons/<folder>/...`, as most addon zips are), the content of `addons/<folder>/` goes directly into `install_to` (the folder name must match the last part of `install_to`; other folders in the zip are rejected).
- Plugins are **never enabled automatically**; the developer does that in the project settings.
- State is kept in the `extensions` section of `packages.json`.
- Default catalog: `https://raw.githubusercontent.com/Noa3/Godot-Noa/master/misc/noa/extensions/catalog/` (changeable in the dialog).

Offline test: `godot --headless --editor --path tools/godot-noa/tests/extension_catalog` prints `RESULT: PASS`.

## Tools in the catalog (`"kind": "tool"`)

An entry with `"kind": "tool"` is a program used by the **editor** (for example the compiler `zig`, with which the export translates `@native` functions to machine code, see `NATIVE_FUNCTIONS.md`), not part of the project. Entries without `kind` (all earlier ones, for example `steam.json`) work unchanged.

```json
{
  "id": "zig",
  "kind": "tool",
  "name": "zig (C compiler for @native)",
  "version": "0.17.1",
  "downloads": {
    "linuxbsd.x86_64": { "url": "https://...", "sha256": "<64 hex>", "strip": "ziglang/", "executables": ["zig"] },
    "windows.x86_64":  { "url": "https://...", "sha256": "<64 hex>", "strip": "ziglang/", "executables": ["zig.exe"] }
  },
  "requires_user_consent": { "title": "...", "text": "..." }
}
```

- Instead of `install_to`, `download_url` and `sha256` there is `downloads`: one file per machine type (`<system>.<processor>`, for example `linuxbsd.x86_64`, `windows.x86_64`, `macos.arm64`). The editor takes the file that matches its own machine. If there is none, the dialog says so and downloads nothing.
- Per file: `url` (https only), `sha256` (required; nothing is installed without a valid hash), `strip` (folder in the zip whose content is unpacked; everything else in the zip is ignored) and `executables` (files in it that get the execute permission).
- Only zip files are supported, with the same checks as for extensions (no `..` paths, no symlinks, size limit).
- Tools are installed **once for the editor** into `<editor data folder>/tools/<id>/<version>/` (on Linux `~/.local/share/godot/tools/...`), apply to all projects, are never in the project and are never exported with the game. A file `.installed.json` in the folder shows that the installation is complete; incomplete folders do not count.
- Download starts only after clicking "Install" (with the text from `requires_user_consent`, if the entry has one). Nothing downloads on its own, not even at export.
- Removing in the same dialog deletes the tool's folder.

The `zig.json` entry names the official `ziglang` files (wheels, which are zip files) of the zig project on PyPI, version 0.17.1, with the hashes PyPI gives for them. The hashes of the Linux and Windows x86_64 files were recomputed after downloading. Size: about 100 MB download, about 360 MB unpacked.

## Sharing a project with a team or as a ZIP

`res://packages.json` is the project's lock file (sorted, one line per entry, merges well in Git). For each package it names the exact source: for Git packages address, ref and commit; for extensions `download_url`, `sha256`, `size_bytes` and `license`. It belongs in Git and in every ZIP. The packages themselves (`res://packages/`, `res://addons/<folder>/`) are normal project files and are **not** ignored automatically, so that changes and offline work are safe.

- **Opening:** if something is missing, the editor asks once ("This project needs N package(s) ... Load all"), with count, size, source and licence. Until you answer, nothing is loaded or run and the project opens normally. "Not now" leaves everything as it is; later it can be done via Package Manager > Restore Missing.
- **Checks:** every line of the file is checked like a catalog entry (https only, valid SHA-256, target folder directly under `res://addons/` or `res://packages/`); invalid lines never appear in the list. A download with a wrong hash is not unpacked.
- **Build server:** `godot --headless --editor --path <project> -- --restore-packages` loads everything without asking (whoever runs the command agrees), prints the result and exits with 0 (ok) or 1 (error). If there is nothing to load, it exits at once with 0.
- Plugins are never enabled automatically.

Test: `godot --headless --editor --path tools/godot-noa/tests/package_lock` prints `RESULT: PASS`.

## Git, package store and your own changes

- **Git sees only the list.** Every folder the package manager creates (`res://packages/<name>`, `res://addons/<folder>`) gets a `.gitignore` with `*`. Unmodified packages therefore do not end up in the repository (not even a public one), with or without the editor's Git package; `packages.json` brings them back. Existing folders stay unchanged, also on updates.
- **Project setting `godot_noa/packages/keep_in_git`** (default off): when on, *new* packages get no `.gitignore` (some teams want everything in the repository). Packages with `"no_redistribute": true` in the catalog entry (the licence does not allow redistribution, for example NVIDIA's DLSS) are always ignored and cannot be taken over.
- **Changes to packages:** the package manager remembers a hash of the installed files. If a package was changed afterwards, the list shows "Modified" with a warning, because Git does not see the change. **Take Over** deletes the `.gitignore`; the package is then committed like your own code (and no longer reported as modified).
- **Per-machine package store:** every verified archive is also kept in `<editor data folder>/package_store/<sha256>.zip`. When restoring, this is searched first (the hash is checked again, damaged files are deleted), so it works offline and without a second download. A folder that exists in the project is never overwritten on restore.
- **Updates:** If the catalog has a different version than the installed one, the dialog shows "Update available" and the question with "Update" runs the update. The new files are first created next to the folder and checked, then the folders are swapped; if copying fails, the old folder stays unchanged. If the old folder has local changes (or the package manager did not create it), it is moved to `.godot/package_backups/<id>-<version>/` instead of being deleted.

## Sharing a project (Tools > Share Project...)

Packs a clean ZIP for team members or as a backup (the folder in the ZIP carries the project name). Left out: `.godot` (caches, imported files, export credentials), `.git`, `.hg`, `.svn`, signing keys and certificates (`*.keystore`, `*.jks`, `*.p12`, `*.pfx`, `*.pem`, `*.key`, `*.p8`, `*.mobileprovision`), `.env` files and `export_credentials.cfg`. In `export_presets.cfg`, the values of keys with password, encryption key, token or keystore are blanked (the original file stays unchanged). `packages.json` is always included. With "Include packages", the packages installed by the package manager are packed too (so it works offline), except those with `no_redistribute` (for example DLSS). The ZIP must not be inside the project folder.

## Warning for an older editor version

The project records in `godot_noa/project/editor_version` (major.minor.patch) which editor saved it last (written at the next normal save; nothing is written on open). If an *older* editor opens a project that a newer one saved, it asks: "Open anyway" or "Close editor". The check before opening in the project manager (compatibility with other Godot versions) is unchanged.

Test: `godot --headless --editor --path tools/godot-noa/tests/project_share` prints `RESULT: PASS`.

## Groups, search and bundles in the catalog

New, all optional fields of a catalog entry (old entries without them work unchanged and appear under "Other"):

```json
{
  "id": "cloth",
  "category": "Physics",
  "tags": ["fabric", "soft body"],
  "depends": ["common"],
  "renderers": ["forward_plus", "mobile", "gl_compatibility"],
  "size_bytes": 1048576,
  "license": "MIT"
}
```

- `category`: `Graphics`, `Physics`, `World`, `Services` or `Tools` (case does not matter); anything else or missing = `Other`.
- `tags`: up to 10 search words (at most 30 characters each). `renderers`: display only (empty = all). `size_bytes`: for the size shown before download. `depends`: ids that are installed with it (first, without duplicates; cycles do no harm).
- **Bundles** (`"kind": "bundle"`) have no files, only `"includes": ["cloth", "destruction"]` (ids). "Install" installs all members with their dependencies that the project does not have yet, with **one** question (sources, size, all consent texts). Tools (`"kind": "tool"`) in a bundle are skipped and installed individually; unknown ids are named.
- In the dialog (Package Manager > Extensions...): entries by group, search (all words must appear in name, id, description, group or tags), filter All / Installed / Not installed / Updates. Every package can still be chosen individually.

Test: `godot --headless --editor --path tools/godot-noa/tests/catalog_groups` prints `RESULT: PASS`.

## A project's wish list (`packages.wanted.json`)

The Unity import writes `res://packages.wanted.json` with `{"wanted": ["spline_kit", "level_kit"]}`: catalog ids of packages that fit the Unity project (`catalog_id` in `misc/noa/unity_package_map.json`). When the project opens (if nothing else is missing), the package manager loads the catalog, resolves the ids with their dependencies and asks **one** question (sources, size, consent texts). Nothing is downloaded beforehand; "Cancel" leaves everything unchanged (the file stays, and the question comes again at the next open). After installation, or if everything is already in the project, the file is deleted. Invalid ids, duplicates and more than 50 entries are discarded; ids the catalog does not know are named in the question and skipped.
