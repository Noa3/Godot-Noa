# Blazium-Integration (Godot-Noa)

Stand: 2026-12-25. Basis: Godot master (4.9-dev).

## Quellen und Lizenzen

Alle vier Repositories stehen unter MIT. Copyright-Hinweise müssen erhalten bleiben
(`modules/*` behalten ihre Header, Lizenztexte siehe `COPYRIGHT.txt`).

| Repo | Inhalt | Basis |
|---|---|---|
| blazium-games/blazium | Engine-Fork mit ~55 Zusatzmodulen. Branch `blazium_4.8` = Godot 4.8 (Release 0.9.x), Default-Branch `blazium-dev` = Godot 4.3 (0.6.x) | 4.8 / 4.3 |
| blazium-games/blazium-skills | 114 Agent-Skills (Markdown, `project.blazium`-Router, nutzt JustAMCP/Autowork/blazium-cli) | Blazium 0.8/0.9 |
| blazium-games/blazium-subagents | 51 Agenten (Claude Code/Cursor/Codex/Grok), aus `mapping.yaml` generiert | Blazium 0.8/0.9 |
| blazium-games/blazium-cli | Go-CLI: Editor installieren, Starter laden, Projekte öffnen, Editor fernsteuern | Releases von Blazium |

## Was übernommen wurde (Stufe 1)

Eigenständige Module von `blazium_4.8`, die ohne Core-Änderungen gebaut werden:
`dotenv`, `dotini`, `dotcsv`, `yaml`, `jwttool`.

Bauprobe: Linux-Editor (4.9-dev, ohne Mono) baut; ENV, DotIniFile, CSV, YAML, JWT sind per ClassDB registriert.

## Was Core-Patches braucht (Stufe 2)

Beim Bauversuch gegen Godot 4.9-dev fehlten Core-Hooks:
- `gif`: `Image::_gif_mem_loader_func`, `save_gif_func`, `save_gif_buffer_func`
- `goap` (Editor-Teil): `add_blazium_window`, `remove_blazium_item` (Blazium-Editor-Menü)

Fast alle übrigen Module (autowork, justamcp, steam, discord, ai_*, llama_cpp ...) hängen
vermutlich ebenfalls an Blazium-Core-Änderungen. Vorgehen: Blazium-Diff gegen die
Godot-4.8-Basis bilden, die Core-Hooks als kleine separate Patches auf 4.9-dev portieren,
dann Modul für Modul aktivieren und auf Noas PC testen.

## Skills, Subagents, CLI (siehe misc/noa/ai/README.md)

- Skills und Subagents verweisen auf `project.blazium`, JustAMCP und `blazium-cli`. Sie
  sind erst nützlich, wenn JustAMCP und Autowork im Fork laufen (Stufe 2). Danach:
  Namen/Pfade auf Godot-Noa umstellen (`project.godot` zusätzlich zu `project.blazium`),
  per Plugin-Marketplace oder als Ordner `.claude/` mitliefern.
- `blazium-cli` ist unabhängig lauffähig (Go), installiert aber Blazium-Editoren. Für
  Godot-Noa müsste der Release-/Download-Teil auf unsere Release-Namen
  (`Godot-Noa_4.8-1`) umgebogen werden. Vorerst als Fremdwerkzeug empfohlen, nicht eingebettet.
- Inhalte aus diesen Repos wurden gelesen, aber nicht ausgeführt.

## Hinweis Lizenzwunsch

Code aus Godot und Blazium ist MIT und lässt sich nicht nachträglich mit einem
KI-Trainingsverbot belegen. Eine solche Klausel kann nur für eigene, neue Dateien in
Godot-Noa gelten. Das ist Thema der Lizenz-Aufgabe.
