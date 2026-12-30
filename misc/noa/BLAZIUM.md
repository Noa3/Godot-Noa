# Blazium integration (GodotN)

Status: 2026-12-25. Base: Godot master (4.9-dev).

## Sources and licences

All four repositories are MIT. Copyright notices must be kept (`modules/*` keep their headers; licence texts are in `COPYRIGHT.txt`).

| Repo | Content | Base |
|---|---|---|
| blazium-games/blazium | Engine fork with about 55 extra modules. Branch `blazium_4.8` = Godot 4.8 (release 0.9.x), default branch `blazium-dev` = Godot 4.3 (0.6.x) | 4.8 / 4.3 |
| blazium-games/blazium-skills | 114 agent skills (Markdown, `project.blazium` router, uses JustAMCP/Autowork/blazium-cli) | Blazium 0.8/0.9 |
| blazium-games/blazium-subagents | 51 agents (Claude Code/Cursor/Codex/Grok), generated from `mapping.yaml` | Blazium 0.8/0.9 |
| blazium-games/blazium-cli | Go CLI: install editors, fetch starters, open projects, remote-control the editor | Blazium releases |

## What was taken over (stage 1)

Self-contained modules from `blazium_4.8` that build without core changes: `dotenv`, `dotini`, `dotcsv`, `yaml`, `jwttool`.

Build check: the Linux editor (4.9-dev, without Mono) builds; ENV, DotIniFile, CSV, YAML and JWT are registered in ClassDB.

## What needs core patches (stage 2)

Building against Godot 4.9-dev showed missing core hooks:
- `gif`: `Image::_gif_mem_loader_func`, `save_gif_func`, `save_gif_buffer_func`
- `goap` (editor part): `add_blazium_window`, `remove_blazium_item` (Blazium editor menu)

Almost all other modules (autowork, justamcp, steam, discord, ai_*, llama_cpp ...) probably depend on Blazium core changes as well. Approach: diff Blazium against its Godot 4.8 base, port the core hooks to 4.9-dev as small separate patches, then enable module by module and test.

## Skills, subagents, CLI (see `misc/noa/ai/README.md`)

- Skills and subagents refer to `project.blazium`, JustAMCP and `blazium-cli`. They are only useful once JustAMCP and Autowork run in the fork (stage 2). After that: switch names and paths to GodotN (`project.godot` in addition to `project.blazium`) and ship them through a plugin marketplace or as a `.claude/` folder.
- `blazium-cli` (Go) is not used; the useful parts are in C++ in the editor (`--mcp-stdio-proxy`, see `misc/noa/CLI_COMMANDS.md`). It also installs only Blazium editors.
- The content of these repos was read but not executed.

## Note on the licence wish

Code from Godot and Blazium is MIT and cannot be retroactively placed under an AI-training ban. Such a clause can only apply to new files of our own in GodotN. This is covered by the licence task.
