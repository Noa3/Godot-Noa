# Extension catalogue test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/extension_catalog` prints `RESULT: PASS`.
Builds zip files in the cache directory and installs them through `ExtensionCatalog`: hash check, consent, unsafe paths, links, root folder stripping, update over an existing folder (backup of local changes), removal. No network. Writes addons/steam_ext, packages.json (git-ignored).
