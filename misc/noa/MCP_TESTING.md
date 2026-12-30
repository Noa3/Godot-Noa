# Testing the editor through MCP (JustAMCP)

The MCP server lives in the `justamcp` module (editor only, never in an exported game). It is **off**, listens **only on 127.0.0.1**, `allow_eval` is off, and every request needs a token (Bearer).

## Starting

```sh
export BLAZIUM_MCP_TOKEN=a-long-random-value-0123456789   # at least 16 characters from A-Z a-z 0-9 . _ -
godot --editor --path MY_PROJECT --enable-mcp --mcp-port 6506 --mcp-token-file /tmp/mcp.token
```

- `--enable-mcp` turns the server on (or use the project setting `blazium/justamcp/server_enabled`).
- Add `--enable-mcp-game-control` to send input (clicks, keys) into the running game.
- Token: without `BLAZIUM_MCP_TOKEN` the editor creates a random one on every start and shows it only in the editor. For scripts and PC tests, set the token yourself (environment variable) or pass `--mcp-token-file`; the editor then writes it to that file (readable only by the owner).
- Without a display (`--headless`) scenes, nodes, input and logs work, but **screenshots do not** (no renderer). For screenshots, start the editor with a display (or under Xvfb).

## Using it

The server offers six meta tools (`blazium_search_tools`, `blazium_execute_tool`, `blazium_get_guide`, `blazium_list_toolsets`, `blazium_describe_toolset`, `blazium_call_toolset`). The actual tools are called through `blazium_execute_tool` with `tool_name`. The script `tools/godot-noa/mcp_call.py` does this from the command line:

```sh
tools/godot-noa/mcp_call.py search screenshot            # search tools by a word
tools/godot-noa/mcp_call.py call editor_state            # read
tools/godot-noa/mcp_call.py call editor_play_scene --write
tools/godot-noa/mcp_call.py call simulate_mouse_click '{"x": 20, "y": 10}'
tools/godot-noa/mcp_call.py call take_game_screenshot
```

Server rules to know:
1. A session starts **read-only**. `--write` switches it to writing and first reads the editor state, because the server rejects a write before the first read.
2. Game and editor are separate. Input (`simulate_*`) and runtime tools (`take_game_screenshot`, `runtime_get_tree`, `runtime_click_button_by_text` ...) go through the debugger connection **into the game process**; the game must be running and the editor started with `--enable-mcp-game-control`. Success (`delivered:true`) is reported only after the game has acknowledged the command; otherwise an error comes back. Not supported (honest error): `simulate_touch`, `input_record`, `input_replay`. For the editor window itself there are dedicated tools: `editor_ui_screenshot`, `editor_ui_click`, `editor_ui_key` (editor with a window).
3. Tools that evaluate code (`eval`, `execute_gdscript_snippet`) are blocked while `blazium/justamcp/allow_eval` is off. This includes `remote_control_run_headless_script` (starts a child process with the full engine, no sandbox): it needs `allow_eval` **and** is off by default (set the editor setting or the project setting `blazium/justamcp/tools/remote_control_tools/blazium_remote_control_run_headless_script` to `true`). The MCP client cannot flip these switches itself: `set_project_setting` and `editor_set_settings` refuse `blazium/justamcp/allow_*`, `bind_*`, `oauth_*`, `runtime_token`, `override_editor_settings`, `client_id`/`client_secret`, `*local_bearer*`, `streamable_http_*`, `mcp_clients`, `session_starts_read_only`, `tools/remote_control_tools*` and everything under `blazium/remote_control/` with `denied:`. These values must be in `project.godot` or the editor settings before the start (see `docs/godot-noa/MCP_REMOTE_CONTROL.md`).
4. Find tool names with `search`; a single word finds the most (for example `screenshot`, `scene`, `node`, `input`).

Useful for testing: `editor_state`, `editor_get_errors`, `editor_play_scene`, `editor_run_scene` (with `duration_ms` and `inputs`, takes a picture at the end), `simulate_mouse_click`, `simulate_key`, `take_game_screenshot` (game), `editor_ui_screenshot` (editor window), `node_add`, `node_get_properties`, `run_tests`.

## Checking that it has an effect (not just `sent:true`)

A test project with a button that writes a file into `user://` when pressed: start the game with `editor_play_scene --write`, `simulate_mouse_click` on the button, then check the file. Checked this way in a container (no display): mouse click, key and `runtime_click_button_by_text` arrived in the game; screenshots need a window and must be checked on a PC.

Automatic: `tools/godot-noa/mcp_effect_test.sh <editor-binary> [--headless]` starts an editor with a throwaway project, plays it, clicks and presses keys over MCP and checks that the game shows the effect (files in `user://`). With a window it also checks the game screenshot. Result `PASS`/`FAIL` per line; exit code 0 only if everything passes.

## Typing text and popup menus

- `editor_ui_text` / `simulate_text` type a whole text into the focused field (editor or game). Focus the field with a click first. `editor_ui_key` / `simulate_key` also send the character for printable keys (`unicode`, `shift`, `ctrl`, `alt`).
- Popup menus are separate windows. `editor_ui_windows` lists all visible windows with an `id`; with `window` (id), `editor_ui_screenshot`, `editor_ui_click`, `editor_ui_key` and `editor_ui_text` can target a specific window.
- `editor_ui_menu_item` triggers a menu entry by its text (open popup menus first, otherwise any menu), without coordinates.

## Waiting and keeping screenshots small

- `editor_state` shows `state` (`idle`, `importing`, `scanning`) and `busy`. `wait_for_idle` (parameter `timeout_ms`, default 60000) waits until the editor has been quiet for at least 0.4 s and returns `idle`, `state`, `waited_ms`. Use it instead of fixed `sleep` times.
- `take_game_screenshot` and `editor_ui_screenshot` accept `crop_x`, `crop_y`, `crop_w`, `crop_h` (a crop in pixels), `scale` (0 to 1) and `as_file: true` (PNG into the temp folder; the answer contains only `path`).
- `mcp_call.py --out image.png call take_game_screenshot` saves the picture itself (from base64 or from the temp file).

## Which tools really work (checked in a container, without a window)

A listed tool is not automatically a working tool. Checked with `mcp_call.py` against an editor without a window:

| Tool | Result |
|---|---|
| `editor_state`, `wait_for_idle`, `get_export_info`, `list_export_presets`, `export_audit_log` | works |
| `get_performance_monitors`, `get_editor_performance`, `profiling_monitor`, `profiling_detect_bottlenecks` | works; `measured_process` says whether the editor or the game was measured (without a running game: the editor) |
| `runtime_perf_capture`, `profiler_capture`, `runtime_perf_compare` | was broken (always 0 frames because the per-frame call from Blazium was missing), now fixed: the capture counts frames through `process_frame`. Check with a window (real rendering) on a PC; in a container only timings without a GPU. |
| `diff_images` | was broken (compared two placeholders without paths and reported "match"), now fixed: two images required (`image_a`, `image_b`), pixel by pixel, `threshold`, `output` (difference image) |
| `runtime_compare_screenshots` | works (parameters `image_a`, `image_b`) |
| `create_export_preset` | was incomplete (export failed with configuration errors), now writes all required keys and `export_path` |
| `export_project` | works if the templates are installed; parameters `preset_name`/`preset_index` (also `preset`), `output_path`. The error text now contains the end of the output without colour codes; without templates it says "No export template found". |
| `export_smoke` | only for files in the project's export folders; cannot be checked with a foreign program |
| `take_game_screenshot`, `editor_ui_screenshot` | need a window (in a container "get_image() failed", which is honest) |
| `runtime_monitor_properties` | the parameter is `node` (not `nodes`) |

Also fixed: answers with control characters (for example colour codes from process output) were invalid JSON and crashed clients; the server now masks them.

## Operating menus (language independent)

- `editor_ui_menu_open {text}` opens a main menu (Scene, Project ...) by name. Without a match the list of menu names comes back. The answer contains the entries and the window id of the menu.
- `editor_ui_menu_item {text}` triggers an entry: case, trailing dots, `…` and non-breaking spaces do not matter; a unique beginning or part of the text is enough; the English text also works in a German editor (it is translated with the editor translations). `index` picks the entry in the open popup menu. Without a match or when ambiguous, the available entries are listed in the error message.
- `editor_ui_click`: if a popup menu is open, the first click outside only closes the menu. The answer reports this (`popup_open_before_click`); with `close_popups: true` open popups are closed first.

## Tests, export report, memory

- `run_engine_tests {test_case}`: starts the engine tests (`--headless --test`) with the same binary in a child process and returns `test_cases`, `passed`, `failed`, `failed_cases`, `assertions`. The binary must be built with `tests=yes`, otherwise the answer says `tests_available: false`. The filter may contain only letters, digits and `* ? _ - . ,`.
- `export_report {preset_name, pack_only, output_path}`: exports and returns the produced files (`outputs` with `size_bytes`) and the editor's "Export Size" report (`size_report`: largest files, size per file type). With `pack_only: true` only the `.pck` is written; this works without export templates.
- `render_snapshot {script|scene, frame|time_sec, width, height, renderer, camera, timeout_ms}`: one-shot picture of a script (`res://x.gd`, a Node script or one that extends SceneTree/MainLoop) or a scene (`res://x.tscn`) of the open project. It starts a separate engine process (no editor, no play mode), waits until `RenderingServer.get_rendering_not_ready_reasons()` has been 0 for `ready_frames` (5) frames in a row so no fallback materials show, and returns `png_base64` and `path` (`as_file: true` skips the data) plus `errors` and `warnings` with `file`, `line`, `function` and `count`. Needs a display and GPU; without one the answer says so. `camera` is `{position:[x,y,z], look_at:[x,y,z], fov}` (3D) or `{position:[x,y], zoom}` (2D). Without `script` and `scene` it runs the main scene, else the main script (`application/run/main_script`) of the project. A SceneTree/MainLoop script runs with `--script` and the engine's `--still` (it waits for the renderer itself; `shaders_ready` tells if it gave up). Only `res://` files of the opened project are accepted. By hand this is `--still out.png [--quit-after N] [--script res://main.gd]`.
- `run_project_script {path}`: runs one `EditorScript` file of the project (`res://x.gd` or `.cs`, a `@tool` script that extends `EditorScript`, like File > Run) in the open editor. It is **off by default**: set the project setting `blazium/justamcp/allow_run_project_script` to true (it does not need `allow_eval`). Only plain `res://` files inside the project are accepted (no `..`, no hidden folders such as `.godot`, no symbolic links, only `.gd`/`.cs`). It is a write tool, so the session needs a prior read. The script's output goes to the editor log and runtime errors of the script are not returned; script load or parse errors are.
- `memory_report {top}`: memory figures of the running game (static memory, objects, nodes, orphan nodes, texture/buffer/video memory) and the resource classes with the most loaded instances. The memory profiler and frame debugger numbers are added once they are in master.
