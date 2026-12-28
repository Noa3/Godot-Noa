# GodotN: Fork-Workflow

GodotN basiert auf [godotengine/godot](https://github.com/godotengine/godot) und übernimmt dessen Fixes laufend.
Eigene Änderungen und Community-Fixes liegen als separate Branches/Commits oben drauf.

## Branches

| Branch | Zweck |
|---|---|
| `master` | GodotN-Hauptlinie: Upstream-`master` plus integrierte Noa-Änderungen |
| `claude/...`, `feature/...` | Einzelne Änderungen (Community-Fix, Feature), werden per Pull Request in `master` gemerged |

Upstream wird nie direkt verändert; `master` bekommt Upstream-Änderungen nur per Merge (keine Rebases, damit die Historie stabil bleibt).

## Upstream-Updates übernehmen

```bash
tools/godot-noa/sync_upstream.sh          # fetch + merge von upstream/master
# Konflikte lösen, lokal bauen und testen, dann:
git push origin master
```

Tipp: Eigene Änderungen möglichst in neuen Dateien/Ordnern halten (z. B. `modules/`, `docs/godot-noa/`), das verringert Merge-Konflikte.

## Community-Fixes (auch KI-geschrieben oder abgelehnte)

Einen Upstream-PR als Branch holen und integrieren:

```bash
git fetch upstream pull/<NUMMER>/head:community/<NUMMER>
git merge community/<NUMMER>      # oder: git cherry-pick <commit>
```

Jeder übernommene Fix kommt mit Hinweis auf den Original-PR in die Commit-Nachricht.

## Releases

Namensschema: `GodotN_<Godot-Version>-<Zähler>`, z. B. `GodotN_4.9-1`, danach `GodotN_4.9-2` usw.
Bei einer neuen Godot-Version beginnt der Zähler wieder bei 1 (z. B. `GodotN_4.10-1`).

ARM64 (Linux, Android, Windows): was baut und was getestet ist, steht in `docs/godot-noa/ARM.md`.

```bash
git tag -a GodotN_4.9-1 -m "GodotN 4.9-1"
git push origin GodotN_4.9-1
```

## Tests / CI

Die von Godot geerbten GitHub-Actions-Workflows laufen **nicht** mehr automatisch bei `push`, `pull_request` oder `merge_group`
(`.github/workflows/runner.yml` reagiert nur noch auf `workflow_dispatch`, also manuellen Start).
Gebaut und getestet wird lokal auf dem PC, z. B.:

```bash
scons platform=linuxbsd tests=yes target=editor dev_build=yes
bin/godot.linuxbsd.editor.dev.x86_64 --test
```

## New fork modules need no CODEOWNERS entry

`.github/CODEOWNERS` has a fallback block near the top (`/modules/`, `/drivers/`, `/packages/`, owned by `@Noa3` and the build system, documentation, tests and editor teams). Every upstream entry below it overrides it, so a new fork module, driver or package is owned without a new line. Do not append lines for new directories there: every such line was a merge conflict with every other open PR. `tests/**/*.sh` and `*.bat` have the build system team like `*.py`; `validate_codeowners.py` must still exit 0.
