# Den Editor per MCP testen (JustAMCP)

Der MCP-Server steckt im Modul `justamcp` (nur im Editor, nie im exportierten Spiel). Er ist **aus**, hört **nur auf 127.0.0.1**,
`allow_eval` ist aus, und jede Anfrage braucht einen Token (Bearer).

## Starten

```sh
export BLAZIUM_MCP_TOKEN=ein-langer-zufaelliger-wert-0123456789   # mindestens 16 Zeichen aus A-Z a-z 0-9 . _ -
godot --editor --path MEIN_PROJEKT --enable-mcp --mcp-port 6506 --mcp-token-file /tmp/mcp.token
```

- `--enable-mcp` schaltet den Server ein (oder in den Projekteinstellungen `blazium/justamcp/server_enabled`).
- `--enable-mcp-game-control` zusätzlich, wenn Eingaben (Klicks, Tasten) in das laufende Spiel gesendet werden sollen.
- Token: Ohne `BLAZIUM_MCP_TOKEN` erzeugt der Editor bei jedem Start einen zufälligen und zeigt ihn nur im Editor. Für Skripte
  und den PC-Test: Token selbst setzen (Umgebungsvariable) oder `--mcp-token-file` angeben, dann schreibt der Editor ihn in die Datei
  (nur für den Besitzer lesbar).
- Ohne Bildschirm (`--headless`) laufen Szenen, Knoten, Eingaben und Logs, aber **keine Bildschirmfotos** (kein Renderer). Für
  Fotos den Editor mit Bildschirm starten (oder unter Xvfb).

## Benutzen

Der Server bietet sechs Meta-Werkzeuge an (`blazium_search_tools`, `blazium_execute_tool`, `blazium_get_guide`,
`blazium_list_toolsets`, `blazium_describe_toolset`, `blazium_call_toolset`). Die eigentlichen Werkzeuge ruft man über
`blazium_execute_tool` mit `tool_name` auf. Das Skript `tools/godot-noa/mcp_call.py` macht das von der Kommandozeile:

```sh
tools/godot-noa/mcp_call.py search screenshot            # Werkzeuge nach einem Wort suchen
tools/godot-noa/mcp_call.py call editor_state            # lesen
tools/godot-noa/mcp_call.py call editor_play_scene --write
tools/godot-noa/mcp_call.py call simulate_mouse_click '{"x": 20, "y": 10}'
tools/godot-noa/mcp_call.py call take_game_screenshot
```

Regeln des Servers, die man kennen muss:
1. Eine Sitzung beginnt **nur lesend**. `--write` stellt sie auf schreibend und liest vorher den Editorzustand, weil der Server ein
   Schreiben vor dem ersten Lesen ablehnt.
2. Spiel und Editor sind getrennt. Eingaben (`simulate_*`) und Laufzeit-Werkzeuge (`take_game_screenshot`, `runtime_get_tree`,
   `runtime_click_button_by_text` ...) gehen über die Debugger-Verbindung **in den Spielprozess**; das Spiel muss laufen und der Editor
   mit `--enable-mcp-game-control` gestartet sein. Erfolg (`delivered:true`) wird erst gemeldet, wenn das Spiel den Befehl bestätigt hat;
   sonst kommt ein Fehler. Nicht unterstützt (ehrlicher Fehler): `simulate_touch`, `input_record`, `input_replay`.
   Fürs Editorfenster selbst gibt es eigene Werkzeuge: `editor_ui_screenshot`, `editor_ui_click`, `editor_ui_key` (Editor mit Fenster).
3. Werkzeuge zum Auswerten von Code (`eval`, `execute_gdscript_snippet`) sind gesperrt, solange `blazium/justamcp/allow_eval` aus ist.
   Dazu zählt auch `remote_control_run_headless_script` (startet einen Kindprozess mit voller Engine, kein Sandkasten): es braucht `allow_eval`
   **und** ist standardmäßig ausgeschaltet (Editor-Einstellung bzw. Projekteinstellung `blazium/justamcp/tools/remote_control_tools/blazium_remote_control_run_headless_script` auf `true`).
   Der MCP-Client kann diese Schalter nicht selbst umlegen: `set_project_setting` und `editor_set_settings` lehnen `blazium/justamcp/allow_*`, `bind_*`, `oauth_*`,
   `runtime_token`, `override_editor_settings`, `client_id`/`client_secret`, `*local_bearer*`, `streamable_http_*`, `mcp_clients`, `session_starts_read_only`,
   `tools/remote_control_tools*` und alles unter `blazium/remote_control/` mit `denied:` ab. Diese Werte müssen vor dem Start in `project.godot`
   bzw. in den Editor-Einstellungen stehen (siehe `docs/godot-noa/MCP_REMOTE_CONTROL.md`).
4. Werkzeugnamen mit `search` suchen; ein Wort findet am meisten (zum Beispiel `screenshot`, `scene`, `node`, `input`).

Nützlich zum Testen: `editor_state`, `editor_get_errors`, `editor_play_scene`, `editor_run_scene` (mit `duration_ms` und `inputs`,
macht am Ende ein Foto), `simulate_mouse_click`, `simulate_key`, `take_game_screenshot` (Spiel), `editor_ui_screenshot` (Editorfenster), `node_add`,
`node_get_properties`, `run_tests`.

## Prüfen, dass es wirkt (nicht nur `sent:true`)

Ein Testprojekt mit einem Button, der beim Drücken eine Datei in `user://` schreibt: Spiel mit `editor_play_scene --write` starten,
`simulate_mouse_click` auf den Button, dann die Datei prüfen. Im Container (ohne Bildschirm) so geprüft: Mausklick, Taste und
`runtime_click_button_by_text` kamen im Spiel an; Bildschirmfotos brauchen ein Fenster und müssen auf dem PC geprüft werden.

Automatisch: `tools/godot-noa/mcp_effect_test.sh <editor-programm> [--headless]` startet einen Editor mit einem Wegwerf-Projekt, spielt es,
klickt/drückt Tasten über MCP und prüft, dass das Spiel die Wirkung zeigt (Dateien in `user://`). Mit Fenster prüft es zusätzlich das
Spielfoto. Ergebnis `PASS`/`FAIL` je Zeile, Rückgabewert 0 nur bei lauter PASS.

## Text tippen und Popup-Menüs

- `editor_ui_text` / `simulate_text` tippen einen ganzen Text in das Feld mit dem Fokus (Editor beziehungsweise Spiel). Erst mit einem Klick
  das Feld fokussieren. `editor_ui_key` / `simulate_key` senden bei druckbaren Tasten jetzt auch das Zeichen (`unicode`, `shift`, `ctrl`, `alt`).
- Popup-Menüs sind eigene Fenster. `editor_ui_windows` listet alle sichtbaren Fenster mit `id`; mit `window` (id) lassen sich
  `editor_ui_screenshot`, `editor_ui_click`, `editor_ui_key` und `editor_ui_text` auf ein bestimmtes Fenster richten.
- `editor_ui_menu_item` löst einen Menüeintrag über seinen Text aus (offene Popup-Menüs zuerst, sonst jedes Menü), ohne Koordinaten.

## Warten und Bildschirmfotos klein halten

- `editor_state` zeigt `state` (`idle`, `importing`, `scanning`) und `busy`. `wait_for_idle` (Parameter `timeout_ms`, Standard 60000) wartet,
  bis der Editor mindestens 0,4 s lang ruhig ist, und liefert `idle`, `state`, `waited_ms`. Statt fester `sleep`-Zeiten benutzen.
- `take_game_screenshot` und `editor_ui_screenshot` nehmen `crop_x`, `crop_y`, `crop_w`, `crop_h` (Ausschnitt in Pixeln), `scale` (0 bis 1)
  und `as_file: true` (PNG in den Temp-Ordner, Antwort enthält nur `path`).
- `mcp_call.py --out bild.png call take_game_screenshot` speichert das Bild selbst (aus base64 oder aus der Temp-Datei).

## Welche Werkzeuge wirklich funktionieren (Stand: Prüfung im Container, ohne Fenster)

Ein gelistetes Werkzeug ist nicht automatisch ein funktionierendes. Geprüft mit `mcp_call.py` gegen einen Editor ohne Fenster:

| Werkzeug | Ergebnis |
|---|---|
| `editor_state`, `wait_for_idle`, `get_export_info`, `list_export_presets`, `export_audit_log` | funktioniert |
| `get_performance_monitors`, `get_editor_performance`, `profiling_monitor`, `profiling_detect_bottlenecks` | funktioniert; `measured_process` sagt, ob Editor oder Spiel gemessen wurde (ohne laufendes Spiel: Editor) |
| `runtime_perf_capture`, `profiler_capture`, `runtime_perf_compare` | **war kaputt** (immer 0 Bilder, weil der Aufruf pro Bild aus Blazium fehlte), jetzt behoben: Aufnahme zählt Bilder über `process_frame`. Mit Fenster (echtes Rendern) noch auf dem PC prüfen; im Container nur Zeiten ohne GPU. |
| `diff_images` | **war kaputt** (verglich ohne Pfade zwei Platzhalter und meldete "match"), jetzt behoben: zwei Bilder Pflicht (`image_a`, `image_b`), Pixel für Pixel, `threshold`, `output` (Differenzbild) |
| `runtime_compare_screenshots` | funktioniert (Parameter `image_a`, `image_b`) |
| `create_export_preset` | **war unvollständig** (Export brach mit Konfigurationsfehlern ab), schreibt jetzt alle Pflichtschlüssel und `export_path` |
| `export_project` | funktioniert, wenn die Vorlagen installiert sind; Parameter `preset_name`/`preset_index` (auch `preset`), `output_path`. Der Fehlertext enthält jetzt das Ende der Ausgabe ohne Farbcodes; ohne Vorlagen steht dort "No export template found". |
| `export_smoke` | nur für Dateien in den Export-Ordnern des Projekts; nicht mit einem fremden Programm prüfbar |
| `take_game_screenshot`, `editor_ui_screenshot` | braucht ein Fenster (im Container "get_image() failed", das ist ehrlich) |
| `runtime_monitor_properties` | Parameter ist `node` (nicht `nodes`) |

Außerdem behoben: Antworten mit Steuerzeichen (zum Beispiel Farbcodes aus Prozessausgaben) waren ungültiges JSON und ließen Clients abstürzen; der Server maskiert sie jetzt.

## Menüs bedienen (sprachunabhängig)

- `editor_ui_menu_open {text}` öffnet ein Hauptmenü (Scene, Project ...) nach Namen. Ohne Treffer kommt die Liste der Menünamen. Die Antwort enthält die Einträge und die Fenster-ID des Menüs.
- `editor_ui_menu_item {text}` löst einen Eintrag aus: Groß-/Kleinschreibung, Punkte am Ende, `…` und geschützte Leerzeichen zählen nicht; ein eindeutiger Anfang oder Teil des Textes reicht; der englische Text funktioniert auch im deutschen Editor (er wird mit den Editor-Übersetzungen übersetzt). `index` wählt den Eintrag im offenen Popup-Menü. Ohne Treffer oder bei Mehrdeutigkeit stehen die verfügbaren Einträge in der Fehlermeldung.
- `editor_ui_click`: Ist ein Popup-Menü offen, schließt der erste Klick daneben nur das Menü. Die Antwort meldet das (`popup_open_before_click`); mit `close_popups: true` werden offene Popups vorher geschlossen.

## Tests, Export-Bericht, Speicher

- `run_engine_tests {test_case}`: startet die Engine-Tests (`--headless --test`) mit demselben Programm in einem Kindprozess und liefert `test_cases`, `passed`, `failed`, `failed_cases`, `assertions`. Das Programm muss mit `tests=yes` gebaut sein, sonst steht `tests_available: false` in der Antwort. Der Filter darf nur Buchstaben, Ziffern und `* ? _ - . ,` enthalten.
- `export_report {preset_name, pack_only, output_path}`: exportiert und liefert die erzeugten Dateien (`outputs` mit `size_bytes`) und den Bericht "Export Size" des Editors (`size_report`: größte Dateien, Größe je Dateityp). Mit `pack_only: true` wird nur die `.pck` geschrieben; das geht ohne Export-Vorlagen.
- `render_snapshot {script|scene, frame|time_sec, width, height, renderer, camera, timeout_ms}`: one-shot picture of a script (`res://x.gd`, a Node script or one that extends SceneTree/MainLoop) or a scene (`res://x.tscn`) of the open project. It starts a separate engine process (no editor, no play mode), waits until `RenderingServer.get_rendering_not_ready_reasons()` has been 0 for `ready_frames` (5) frames in a row so no fallback materials show, and returns `png_base64` and `path` (`as_file: true` skips the data) plus `errors` and `warnings` with `file`, `line`, `function` and `count`. Needs a display and GPU; without one the answer says so. `camera` is `{position:[x,y,z], look_at:[x,y,z], fov}` (3D) or `{position:[x,y], zoom}` (2D). Without `script` and `scene` it runs the main scene, else the main script (`application/run/main_script`) of the project. A SceneTree/MainLoop script runs with `--script` and the engine's `--still` (it waits for the renderer itself; `shaders_ready` tells if it gave up). Only `res://` files of the opened project are accepted. By hand this is `--still out.png [--quit-after N] [--script res://main.gd]`.
- `run_project_script {path}`: runs one `EditorScript` file of the project (`res://x.gd` or `.cs`, a `@tool` script that extends `EditorScript`, like File > Run) in the open editor. It is **off by default**: set the project setting `blazium/justamcp/allow_run_project_script` to true (it does not need `allow_eval`). Only plain `res://` files inside the project are accepted (no `..`, no hidden folders such as `.godot`, no symbolic links, only `.gd`/`.cs`). It is a write tool, so the session needs a prior read. The script's output goes to the editor log and runtime errors of the script are not returned; script load or parse errors are.
- `memory_report {top}`: Speicherzahlen des laufenden Spiels (statischer Speicher, Objekte, Knoten, verwaiste Knoten, Textur-/Puffer-/Videospeicher) und die Ressourcenklassen mit den meisten geladenen Instanzen. Der Memory Profiler und der Frame Debugger (eigene PRs) sind noch nicht in master; sobald sie dort sind, kommen ihre Zahlen dazu.
