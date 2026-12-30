# GodotN: fork workflow

GodotN is based on [godotengine/godot](https://github.com/godotengine/godot) and keeps taking its fixes. Own changes and community fixes sit on top as separate branches/commits.

## Branches

| Branch | Purpose |
|---|---|
| `master` | GodotN main line: upstream `master` plus integrated GodotN changes |
| `claude/...`, `feature/...` | Individual changes (community fix, feature), merged into `master` through pull requests |

Upstream is never changed directly; `master` receives upstream changes only by merge (no rebases, so the history stays stable).

## Taking over upstream updates

```bash
tools/godot-noa/sync_upstream.sh          # fetch + merge of upstream/master
# resolve conflicts, build and test locally, then:
git push origin master
```

Tip: keep own changes in new files/folders where possible (e.g. `modules/`, `docs/godot-noa/`); this reduces merge conflicts.

## Community fixes (also AI-written or rejected ones)

Fetch an upstream PR as a branch and integrate it:

```bash
git fetch upstream pull/<NUMBER>/head:community/<NUMBER>
git merge community/<NUMBER>      # or: git cherry-pick <commit>
```

Every adopted fix goes in with a reference to the original PR in the commit message.

## Releases

Naming scheme: `GodotN_<Godot version>-<counter>`, e.g. `GodotN_4.9-1`, then `GodotN_4.9-2` and so on. With a new Godot version the counter starts again at 1 (e.g. `GodotN_4.10-1`).

ARM64 (Linux, Android, Windows): what builds and what is tested is in `docs/godot-noa/ARM.md`.

```bash
git tag -a GodotN_4.9-1 -m "GodotN 4.9-1"
git push origin GodotN_4.9-1
```

### Editor shader cache (one extra step per release build)

Without a cache, the first start of every project compiles the editor's shaders (about 0.5 to 1 s of the start,
measured cold in the cloud: Servers: Rendering 1.3 s -> 0.8 s, start 0.8 s sooner). After building the editor, run

```bash
python3 tools/godot-noa/shader_cache/bake_editor_shader_cache.py --godot <editor binary>
# per extra driver you ship, e.g. on Windows:
python3 tools/godot-noa/shader_cache/bake_editor_shader_cache.py --godot <editor.exe> --driver d3d12
```

and ship the resulting `editor_shader_cache/` folder (about 4 MiB per driver) next to the editor binary. The editor
reads it after the project's own cache. A cache from another commit or driver is never found (the file name holds the
hash of the shader source) and a damaged file is recompiled, so a stale folder is harmless; it only stops helping.

## Tests / CI

The GitHub Actions workflows inherited from Godot no longer run automatically on `push`, `pull_request` or `merge_group` (`.github/workflows/runner.yml` reacts only to `workflow_dispatch`, i.e. a manual start). Building and testing happen locally on a PC, e.g.:

```bash
scons platform=linuxbsd tests=yes target=editor dev_build=yes
bin/godot.linuxbsd.editor.dev.x86_64 --test
```

## New fork modules need no CODEOWNERS entry

`.github/CODEOWNERS` has a fallback block near the top (`/modules/`, `/drivers/`, `/packages/`, owned by `@Noa3` and the build system, documentation, tests and editor teams). Every upstream entry below it overrides it, so a new fork module, driver or package is owned without a new line. Do not append lines for new directories there: every such line was a merge conflict with every other open PR. `tests/**/*.sh` and `*.bat` have the build system team like `*.py`; `validate_codeowners.py` must still exit 0.
