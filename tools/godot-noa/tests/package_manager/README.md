# Package manager test

Headless check: `godot --headless --editor --path tools/godot-noa/tests/package_manager` prints `RESULT: PASS`.
It creates a Git repository and a folder package in the cache directory, then adds, updates, restores and removes them through `PackageManager`. Needs `git` in the PATH. Writes packages/ and packages.json (git-ignored).
