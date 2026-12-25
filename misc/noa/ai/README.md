# KI-Werkzeuge für Godot-Noa (Blazium Skills, Subagents, CLI)

Stand: 2026-12-25. Alle drei Projekte stehen unter der MIT-Lizenz (Copyright Blazium Games).
Wir übernehmen **keinen** ihrer Dateien in dieses Repository. Sie werden von den
Entwicklern bei Bedarf selbst installiert. Dadurch bleibt die Engine klein und ohne
fremde Updates im Repo. Der Adapter in `godot-noa-adapter/` ist unser eigener Text.

| Projekt | Was es bringt | Einbindung |
|---|---|---|
| [blazium-skills](https://github.com/blazium-games/blazium-skills) | 114 Markdown-Anleitungen, die ein KI-Assistent vor der Arbeit liest (GDScript, Szenen, Physik, UI, Export, Steam, Autowork, JustAMCP ...). | Per Claude-Code-Plugin installieren (siehe unten). Der Adapter sagt dem Assistenten, was in Godot-Noa anders ist. |
| [blazium-subagents](https://github.com/blazium-games/blazium-subagents) | 51 Rollen (Producer, Designer, Programmierer, QA ...) mit einem Orchestrator, die die Skills nutzen. | Optional, nach den Skills. Gleiche Anpassung nötig. |
| [blazium-cli](https://github.com/blazium-games/blazium-cli) | Go-Programm: `remote` (laufenden Editor steuern), `api` (MCP-Werkzeuge direkt aufrufen), `doctor`, `deploy` (Steam/itch), `acp`. Der JustAMCP-Skill-Dialog im Editor ruft es auf. | Extern: auf den PATH legen oder `BLAZIUM_CLI` setzen. Nicht eingebettet. |

## Was in Godot-Noa funktioniert

Aus Blazium ist übernommen: JustAMCP (MCP-Server im Editor), Autowork (Tests), Remote Control,
HTTP-Server, Asset Tags, Semantic Search, GOAP, DotEnv/INI/CSV/YAML, JWT.
Passende Skills: `blazium-mcp`, `blazium-autowork`, `blazium-asset-tags`, `blazium-semantic-search`,
`blazium-goap`, `blazium-httpserver`, `blazium-config`, `blazium-csv`, `blazium-jwt`, dazu alle
Engine-Grundlagen (`blazium-gdscript`, Szenen, 2D/3D, Physik, UI, Animation, Shader, Input) und die
Genre-Leitfäden, soweit sie nur Godot-APIs nutzen.

Nicht vorhanden (Skills dazu laufen ins Leere): Steam, Discord, Luau, Xbox, Hub, Blazium Games,
Crash Reporter, ColdStorage, Town SDK, KI-Module (llama.cpp, sherpa-onnx, AI Context/Controller),
GIF, Multiuser-Editor, Socket.IO, SQLite, Twitch/Kick/OBS/IRC. Diese kommen erst, wenn die
jeweiligen Module portiert sind.

## Sicherheit

- Der JustAMCP-Server ist aus, bindet nur an 127.0.0.1 und hat Eval aus. Einschalten bewusst
  in den Einstellungen (`blazium/justamcp/server_enabled`). Die Skills raten teils, Eval oder
  Schreibrechte zu nutzen; das gilt in Godot-Noa nur, wenn der Entwickler es freigibt.
- Der Inhalt der drei Repositories wurde gelesen (Skills, Agent-Prompts, Skripte, Plugin-Manifeste):
  keine versteckten Befehle, keine Hooks, keine `curl | sh`-Muster gefunden. Ausgeführt wurde nur
  der Go-Build des CLI (baut ohne Fehler). Die Skills sind trotzdem fremder Text, der den Assistenten
  steuert: vor jeder Aktualisierung kurz ansehen.

## Installation (Claude Code)

```text
/plugin marketplace add blazium-games/blazium-skills
/plugin install blazium-engine@blazium-skills
/plugin install blazium-infra@blazium-skills
```

Danach `godot-noa-adapter/SKILL.md` in `.claude/skills/godot-noa-adapter/` des Spielprojekts kopieren.
Die Subagents gibt es als npm-Paket `@blazium-engine/subagents` (siehe deren README).

## Offen

- Die Skills erkennen Projekte an `project.blazium`. Der Adapter ersetzt das durch `project.godot`;
  ob `blazium-cli remote/api` ein reines `project.godot`-Projekt findet, ist noch nicht geprüft.
- Ein eigener Satz Skills für Godot-Noa (Unity-ähnliche Bedienung, BBMesh, Pfadverfolgung) folgt, wenn
  die Funktionen stehen.
