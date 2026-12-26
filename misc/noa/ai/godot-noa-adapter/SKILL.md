---
name: godot-noa-adapter
description: Use first in a Godot-Noa project (project.godot, Godot 4.9 based) when the Blazium skills are installed. Says what differs from Blazium so the blazium-* skills are applied correctly.
---

# Godot-Noa Adapter

Godot-Noa is a Godot 4.9-dev fork that carries a subset of the Blazium modules. The `blazium-*`
skills were written for Blazium (Godot 4.8). Apply them with these corrections.

## Project detection

- A Godot-Noa project has `project.godot`, not `project.blazium`. Treat it as a Blazium-style
  project for skill purposes when the editor reports the JustAMCP module (check the Engine singleton
  list or `ClassDB.class_exists("JustAMCPServer")`).
- ProjectSettings keys keep the `blazium/` prefix (for example `blazium/justamcp/server_enabled`).

## Available modules

JustAMCP, Autowork, Remote Control, HTTPServer, Asset Tags, Semantic Search, GOAP, DotEnv, DotINI,
DotCSV, YAML, JWT. Everything else the skills mention (Steam, Discord, Luau, Xbox, Hub, Blazium Games,
Crash Reporter, AI modules, GIF, SQLite, Socket.IO) is not in Godot-Noa yet. Do not call it; say so.

## Safety defaults (do not change without the developer's ask)

- The JustAMCP server, Autowork E2E server and Remote Control server are off and bind to 127.0.0.1 only.
- `blazium/justamcp/allow_eval` is false in Godot-Noa. Do not turn it on yourself.
- These servers exist only in editor builds. Exported games do not contain them, so do not plan
  runtime features on them.

## Tools

- Editor menu: Project > Tools > Modules.
- `blazium-cli` is optional and external. Its `install` and `editors` commands download Blazium
  editors, not Godot-Noa; do not use them for this engine.
- Do not read or copy Unity, Unreal or Blazium source into the project beyond what the licence allows.
