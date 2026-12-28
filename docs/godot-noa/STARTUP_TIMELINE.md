# Start-up timeline

A small tool that records when the start-up steps of the editor or a game happen and where the time goes.
It is the measuring stick for the work on faster starts (lazy docks and dialogs, lazy engine parts).

It is off by default. When it is off, every hook is one flag test, so it is also safe in exported games.

## Switching it on

- Command line: `--startup-timeline <file.json>`; add `--startup-timeline-quit` to quit when the program is idle.
- Environment: `GODOT_NOA_STARTUP_TIMELINE=<file.json>` (and `GODOT_NOA_STARTUP_TIMELINE_QUIT=1`). This works in exported
  games where the command line is not convenient.
- Scripts can add their own moments: `Engine.mark_startup_event("playable")`.

The file is written when the program has been idle (see below) and again when it quits.

## What is in the file

- `events`: instant events and spans (`duration_ms`), with the time in ms since the engine clock started.
  - Engine marks: `process_main_begin`, `Startup: Main::Setup`, `Servers: Display`, `Servers: Rendering`, `boot_splash_begin`,
    `boot_splash_shown` (the first picture the player sees), `Startup: Main::Setup2`, `Startup: Main::Start`, `first_frame_drawn`,
    `start_done`, `idle`.
  - Editor marks: `editor_node_constructing`, `editor_ctor: ...` (steps of the EditorNode constructor), `editor_ctor dialog: ...`,
    `editor_ctor dock: ...`, `editor_first_scan_done`, `editor_scene_opened`.
  - Every `EDITOR_STALL_SCOPE` of at least 1 ms, every `OS::benchmark_begin_measure` pair, slow deferred calls and slow node
    `_process` calls (names of the class).
- `counters`: `count`, `self_ms` (without nested scopes on the same thread), `total_ms`, `max_ms`, `bytes` per category:
  `load.<ext>` (resource loads by file type), `script.parse/analyze/compile`, `texture.read/decode/upload` (the bytes are the
  data size), `editor.plugin.<Class>` (construction of each editor plugin), `frame.deferred_calls`, `frame.process_nodes`,
  `deferred.<Class>::<method>`, `process.<Class>`.
- `slow_frames`: frames of 25 ms or more as `[start_ms, duration_ms, simulation_ms]`; `simulation_ms` is the part before the
  rendering server's sync and draw.
- `epoch_at_ticks0_usec`: Unix time at engine tick 0, so a wrapper can add the time before the engine started.

"Idle" means 30 frames in a row shorter than 25 ms while the editor is not scanning or importing. For a game it is only a
guess; use `Engine.mark_startup_event` for "playable".

## The wrapper

`tools/godot-noa/bench/startup/run.py` starts the program N times, adds the time before the engine clock (loading libraries,
static initialisation) and prints the median of every milestone in ms since the spawn, the biggest counters, slow frames and
the longest spans.

```
run.py --godot bin/godot.linuxbsd.editor.x86_64 --project /path/to/project --mode editor --runs 5 --cold
run.py --godot game.x86_64 --mode game --runs 5 -- --main-pack game.pck
run.py ... --timeline 40      # list every event and every span of at least 40 ms in time order
```

- `--cold` gives every run a fresh HOME (editor settings, shader cache) and, for the editor, deletes `.godot` first.
  Without it the runs share state: the first one is cold for the OS file cache, the later ones are warm.
- Files in the operating system's file cache cannot be dropped from a script without root; for a truly cold start restart
  the PC or use `echo 3 > /proc/sys/vm/drop_caches` as root before the run.
- `make_project.py` in the same folder writes an empty and a large (300 scenes, 400 scripts, 200 textures) test project.
- In the cloud (software rendering, 4 cores) only the proportions mean something. Absolute numbers need a real GPU.

## What it found, and what was changed

Editor, empty project, warm, cloud (4 cores, software rendering; the proportions matter, not the seconds):

| Step | Before | After |
|---|---|---|
| `EditorNode` constructor | 5.3 s | 0.7 s |
| `SceneTree::initialize` (all editor nodes enter the tree) | 1.9 s | 1.2 s |
| First picture of the editor | 9.5 s | 4.0 s |
| Idle (scan done, scene open, frames quiet) | 11.5 s | 5.9 s |

- **Drive list** (`drivers/unix/dir_access_unix.cpp`): every `get_drive(i)` rebuilt the whole list (mount table, GTK bookmarks,
  and an `xdg-user-dir` process for the desktop folder), and every file dialog asks for all drives one by one. The editor makes
  about 20 file dialogs at start (3 s). The list is now kept for one second. Same result.
- **File dialog widgets** (`FileDialog::_detach_ui`): the editor makes about 70 file dialogs and each has about 160 nodes. An
  `EditorFileDialog` now builds them but only puts them in the scene tree when it is shown. The editor has 13,000 nodes instead of
  23,500 at start. `tools/godot-noa/tests/lazy_file_dialog` checks the widgets and that the shown dialog looks the same.
- **First scan** (`EditorNode::first_scan_delay_frames`): the scan runs on the main thread behind a modal progress dialog. It now
  starts two frames later, so the editor is drawn once first. The scan itself is unchanged: saving, playing and opening scenes
  wait for it exactly as before (`waiting_for_first_scan`).

Still open: the first scan itself, opening the last scene before the scan has finished, and the big dialogs
(Project Settings 1,800 nodes, Export 800, Scene Import 480, Profiles 800) that could enter the tree on first use.
The timeline notes (`nodes.*` in the file) list how many nodes each kind of dialog has.
