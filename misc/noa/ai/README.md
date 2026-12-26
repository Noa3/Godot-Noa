# KI-Werkzeuge für Godot-Noa (Blazium Skills, Subagents, CLI)

Stand: 2026-12-25. Alle drei Projekte stehen unter der MIT-Lizenz (Copyright Blazium Games).
Wir übernehmen **keinen** ihrer Dateien in dieses Repository. Sie werden von den
Entwicklern bei Bedarf selbst installiert. Dadurch bleibt die Engine klein und ohne
fremde Updates im Repo. Der Adapter in `godot-noa-adapter/` ist unser eigener Text.

| Projekt | Was es bringt | Einbindung |
|---|---|---|
| [blazium-skills](https://github.com/blazium-games/blazium-skills) | 114 Markdown-Anleitungen, die ein KI-Assistent vor der Arbeit liest (GDScript, Szenen, Physik, UI, Export, Steam, Autowork, JustAMCP ...). | Per Claude-Code-Plugin installieren (siehe unten). Der Adapter sagt dem Assistenten, was in Godot-Noa anders ist. |
| [blazium-subagents](https://github.com/blazium-games/blazium-subagents) | 51 Rollen (Producer, Designer, Programmierer, QA ...) mit einem Orchestrator, die die Skills nutzen. | Optional, nach den Skills. Gleiche Anpassung nötig. |
| [blazium-cli](https://github.com/blazium-games/blazium-cli) | Go-Programm (Editor-Verwaltung, `remote`, `mcp`/`proxy`, `doctor`, `deploy`). | **Wird nicht gebraucht.** Das Nützliche steckt in C++ im Editor: `--mcp-stdio-proxy` (Brücke für KI-Clients) und `tools/godot-noa/mcp_call.py`. Tabelle: [`../CLI_COMMANDS.md`](../CLI_COMMANDS.md). `deploy` gibt es nicht. |

## Was in Godot-Noa funktioniert

Aus Blazium ist übernommen: JustAMCP (MCP-Server im Editor), Autowork (Tests), Remote Control,
HTTP-Server, Asset Tags, Semantic Search, GOAP, DotEnv/INI/CSV/YAML, JWT, SQLite, Tiled-Import, JSON-Modul,
ClickerTools, Socket.IO, RCON, DragonBones, TrenchBroom, NavMesh-Export.
Passende Skills: `blazium-mcp`, `blazium-autowork`, `blazium-asset-tags`, `blazium-semantic-search`,
`blazium-goap`, `blazium-httpserver`, `blazium-config`, `blazium-csv`, `blazium-jwt`, dazu alle
Engine-Grundlagen (`blazium-gdscript`, Szenen, 2D/3D, Physik, UI, Animation, Shader, Input) und die
Genre-Leitfäden, soweit sie nur Godot-APIs nutzen.

Nicht vorhanden (Skills dazu laufen ins Leere): Steam, Discord, Luau, Xbox, Hub, Blazium Games,
Crash Reporter, ColdStorage, Town SDK, KI-Module (llama.cpp, sherpa-onnx, AI Context/Controller),
GIF, Multiuser-Editor, Twitch/Kick/OBS/IRC. Diese kommen erst, wenn die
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

## MCP-Server benutzen

Der Editor startet den Server nur mit `--enable-mcp` (127.0.0.1, Token Pflicht). Das Token setzt man selbst
(`BLAZIUM_MCP_TOKEN`, mindestens 16 Zeichen) oder lässt es mit `--mcp-token-file <Datei>` schreiben.
Für Agent-Clients, die einen Befehl per stdio starten wollen:

```text
command: godot-noa-editor
args:    --headless --quiet --mcp-stdio-proxy --mcp-port 6506
env:     BLAZIUM_MCP_TOKEN=<Token des laufenden Editors>
```

Von der Shell aus: `tools/godot-noa/mcp_call.py call <werkzeug> '{"param": 1}' [--write] [--out bild.png]`.
Eingaben und Laufzeit-Werkzeuge wirken im laufenden Spiel (`--enable-mcp-game-control` am Editor), eigene
`editor_ui_*`-Werkzeuge bedienen das Editorfenster, `wait_for_idle` wartet auf Import. Einzelheiten und
Prüfskript: [`../MCP_TESTING.md`](../MCP_TESTING.md).

## Offen

- Die Skills erkennen Projekte an `project.blazium`. Der Adapter ersetzt das durch `project.godot`;
  der Editor-MCP-Server selbst braucht kein `project.blazium`.
- Ein eigener Satz Skills für Godot-Noa (Unity-ähnliche Bedienung, BBMesh, Pfadverfolgung) folgt, wenn
  die Funktionen stehen.
