# AI tools for GodotN (Blazium skills, subagents, CLI)

Status: 2026-12-25. All three projects are MIT-licensed (copyright Blazium Games). We take **none** of their files into this repository. Developers install them themselves when needed, which keeps the engine small and free of third-party updates. The adapter in `godot-noa-adapter/` is our own text.

| Project | What it provides | Integration |
|---|---|---|
| [blazium-skills](https://github.com/blazium-games/blazium-skills) | 114 Markdown guides that an AI assistant reads before working (GDScript, scenes, physics, UI, export, Steam, Autowork, JustAMCP ...). | Install as a Claude Code plugin (see below). The adapter tells the assistant what is different in GodotN. |
| [blazium-subagents](https://github.com/blazium-games/blazium-subagents) | 51 roles (producer, designer, programmer, QA ...) with an orchestrator that use the skills. | Optional, after the skills. Needs the same adaptation. |
| [blazium-cli](https://github.com/blazium-games/blazium-cli) | Go program (editor management, `remote`, `mcp`/`proxy`, `doctor`, `deploy`). | **Not needed.** The useful part is in C++ in the editor: `--mcp-stdio-proxy` (bridge for AI clients) and `tools/godot-noa/mcp_call.py`. Table: [`../CLI_COMMANDS.md`](../CLI_COMMANDS.md). There is no `deploy`. |

## What works in GodotN

Taken over from Blazium: JustAMCP (MCP server in the editor), Autowork (tests), Remote Control, HTTP server, Asset Tags, Semantic Search, GOAP, DotEnv/INI/CSV/YAML, JWT, SQLite, Tiled import, JSON module, ClickerTools, Socket.IO, RCON, DragonBones, TrenchBroom, NavMesh export. Matching skills: `blazium-mcp`, `blazium-autowork`, `blazium-asset-tags`, `blazium-semantic-search`, `blazium-goap`, `blazium-httpserver`, `blazium-config`, `blazium-csv`, `blazium-jwt`, plus all engine basics (`blazium-gdscript`, scenes, 2D/3D, physics, UI, animation, shaders, input) and the genre guides as far as they use only Godot APIs.

Not present (skills for them lead nowhere): Steam, Discord, Luau, Xbox, Hub, Blazium Games, Crash Reporter, ColdStorage, Town SDK, AI modules (llama.cpp, sherpa-onnx, AI Context/Controller), GIF, multiuser editor, Twitch/Kick/OBS/IRC. They come only when the respective modules are ported.

## Security

- The JustAMCP server is off, binds only to 127.0.0.1 and has eval off. Turn it on deliberately in the settings (`blazium/justamcp/server_enabled`). Some skills advise using eval or write access; in GodotN that applies only if the developer allows it.
- The content of the three repositories was read (skills, agent prompts, scripts, plugin manifests): no hidden commands, no hooks, no `curl | sh` patterns found. Only the Go build of the CLI was run (builds without errors). The skills are still third-party text that steers the assistant: look at them briefly before each update.

## Installation (Claude Code)

```text
/plugin marketplace add blazium-games/blazium-skills
/plugin install blazium-engine@blazium-skills
/plugin install blazium-infra@blazium-skills
```

Then copy `godot-noa-adapter/SKILL.md` to `.claude/skills/godot-noa-adapter/` in the game project. The subagents are available as the npm package `@blazium-engine/subagents` (see their README).

## Using the MCP server

The editor starts the server only with `--enable-mcp` (127.0.0.1, token required). Set the token yourself (`BLAZIUM_MCP_TOKEN`, at least 16 characters) or let it be written with `--mcp-token-file <file>`. For agent clients that want to start a command over stdio:

```text
command: godot-noa-editor
args:    --headless --quiet --mcp-stdio-proxy --mcp-port 6506
env:     BLAZIUM_MCP_TOKEN=<token of the running editor>
```

From the shell: `tools/godot-noa/mcp_call.py call <tool> '{"param": 1}' [--write] [--out image.png]`. Input and runtime tools act in the running game (`--enable-mcp-game-control` on the editor), dedicated `editor_ui_*` tools operate the editor window, and `wait_for_idle` waits for import. Details and the check script: [`../MCP_TESTING.md`](../MCP_TESTING.md).

## Open

- The skills recognise projects by `project.blazium`. The adapter replaces that with `project.godot`; the editor's MCP server itself does not need `project.blazium`.
- A dedicated set of skills for GodotN (BBMesh, path tracing and so on) follows once those features are in place.
