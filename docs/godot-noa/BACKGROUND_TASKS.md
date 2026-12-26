# Background tasks in the editor

Goal: the editor stays usable while it works, like Unity's Background Tasks. What Godot already does in threads stays as it is: the first file system scan, the scan for changed files, thumbnails, audio previews, shader baking at export, and the import of textures, audio and other importers that allow threads (worker thread pool). What was missing:

- Progress of work that runs on its own thread (EditorProgress / EditorProgressBG, for example "ScanFS") went into a container that was never part of the UI, so nobody saw it.
- There was no common place to queue work on a worker thread, let it report progress, cancel it, and get the result back on the main thread.

## What you see
A button in the title bar (right side) shows the running work ("3 background tasks", or the name and percent of a single task). It disappears when nothing runs. Click it, or use **Window > Background Tasks**, to get the list: one row per task with a progress bar, a status text, "(waiting)" for queued ones and a Cancel button where the task allows it.

## API for other features (C++)
`editor/gui/editor_background_tasks.h`, singleton `EditorBackgroundTasks::get_singleton()`.

```cpp
Ref<EditorBackgroundTask> task = EditorBackgroundTasks::get_singleton()->add_task(
        TTR("Upscaling textures"),
        callable_mp(this, &MyClass::_work),    // worker thread: void/Error _work(Ref<EditorBackgroundTask>)
        callable_mp(this, &MyClass::_done),    // main thread: void _done(Ref<EditorBackgroundTask>)
        "upscale",                              // lane: same lane = one after the other, in order
        100);                                   // steps, 0 = unknown
```

Rules for the work function:
- No scene tree, no editor UI, no `EditorNode` calls. Compute, then apply the result in the done callable (main thread).
- Call `task->set_progress(step, "text")` now and then and stop early when `task->is_cancel_requested()`.
- Return an `Error` (or call `set_error`); the done callable reads `task->get_error()`.
- Tasks run in parallel on at most half of the processor cores (`set_max_parallel` changes it), so the editor and the import keep their share of the worker pool. Tasks of one lane never overlap.
- A task canceled before it started still calls done (error `ERR_SKIP`), its work never runs.

Progress of work that already has its own thread: keep using `EditorProgress` / `EditorProgressBG`, they appear in the list automatically.

## Not changed on purpose
Import results are untouched. The modal "(Re)Importing Assets" dialog stays: the editor needs the imported files before scenes can use them. Moving single steps of the import to the background is done in separate PRs, each measured first (see the stall log, `EDITOR_STALL_SCOPE`).

## Scene groups
After an import or a file change the editor refreshes the group list of the changed scenes (`scene_groups_cache.cfg`, used by the group dialogs). That loads every scene file. It now runs as the task "Updating Scene Groups" (lane `scene_groups`): the scenes are read on all cores in a worker group, and the cache is written on the main thread when the task is done. The cache content is identical to the old code (same file, checked by checksum). Until the task is done the group dialogs may show the previous list; nothing else depends on it.

## Importing in the background (project setting `editor/import/background_import`, on by default)
The import after a file change (window focus, `scan_sources`) can run without the modal "(Re)Importing Assets" dialog. The import is an `ImportJob` that is stepped once per frame (at most about 6 ms of main thread work per frame, one worker group poll, one file or one group file per step). Threaded importers still run in their worker groups; files that need the main thread (scenes with a post-import script, FBX, ...) import one per step and still block the window for that long. The progress shows in the Background Tasks list.

The blocking `reimport_files()` uses the same steps with the modal dialog, so both ways run the same code. Called while a background import runs (for example from the Import dock), it first finishes the background import with the dialog.

It is only used when the editor is not in its first scan, not in command line mode, and no open scene is, instances or inherits one of the files (those scenes are reloaded after the import with the changes made before it started, so they keep the blocking import).

### Scene thumbnails after the import
Scenes that are imported in workers get a thumbnail, which the main thread renders (two frames each). The first one compiles shaders, which took more than a second with an empty shader cache and stalled the import. The thumbnails are now made after the import, when the editor is idle: one at a time, at least 150 ms apart, not while a scan, an import or a progress dialog (for example a save) runs. Play and export do not wait for them. Only when more than 16 scenes wait, the import makes some in between, because each one holds its nodes and meshes. Thumbnails that are still waiting when the editor closes are not made; they come with the next import of the file.

### Play and export wait for the import
While a background import runs, Play (main, current, custom scene, native deploy) and the export buttons (single export, PCK/ZIP, Export All) are not refused: the action is remembered, a note says "starts when the import is finished. Press Stop to cancel.", and it is carried out right after the import (signal `background_import_finished`). The action also waits while the scan for the changed files still runs (right after the editor window gets the focus), because the scan has not found the new files yet and the game would start without them. The Stop button is active while an action waits and cancels it. Only one action waits, a new one replaces it. Plugins can ask `EditorFileSystem.is_background_importing()`.

### Saving, opening and closing during a background import
- Saving a scene that uses a file the import has not finished (`EditorFileSystem.is_import_pending()`; checked on the saved dependencies and the instanced scenes in the open scene) is remembered, a note says "is saved when the import is finished", and the save is done right after the import. Scenes whose files are all there save at once.
- Opening a scene that uses such a file finishes the import first (with the progress dialog), so it loads with all its files.
- Quitting, reloading the project or going to the project manager drops a waiting Play/export, finishes the import and saves the scenes that waited before it asks about unsaved changes.

### Crash during an import
Every imported file is complete before its `.import` file and md5 are written, so a crash or kill during a background import leaves finished files finished and the rest as not imported. The next start imports what is missing before the editor opens its scenes (first scan, blocking). Checked: the editor was killed (`kill -9`) in the middle of a background import of 12 GLB files, restarted, and all imported scenes hash identical to an uninterrupted import. Scene recovery (unsaved scene copies) is not affected: a scene that waits for a file is not open with missing references, because opening it finishes the import first.

To switch back to the blocking import, set `editor/import/background_import` to false in the project settings.

### Many changed scripts at once (git checkout)
Measured with 500 scripts that all change (4 cores, cloud): the focus scan blocked the main thread for 9.7 s. Two parts:
- The documentation of the changed scripts loads every script (parse and compile, about 15 ms each). After the first scan this now runs in slices of at most 8 ms per frame (`EditorFileSystem::_update_script_documentation`), so the block is gone. Loading them in the worker pool does not help: the compiler's cache is locked while a script is compiled (`GDScriptCache::mutex`), so the scripts are compiled one after the other whatever is done.
- `update_files` read the dependencies of each file one by one (parsing the script). With 8 files or more they are read in the worker pool first, and the list of late updated files is written once instead of once per file. 2.1 s to 1.1 s on 4 cores.

### No modal dialogs at the start of a background import
The scan after a window focus change used to open two modal progress dialogs for a moment ("Scanning actions..." and "Preparing scenes for reload"). Opening a modal dialog runs the main loop once (a whole frame), so this cost 150 to 250 ms right at the start. Both use the background progress now (the first scan keeps its modal "Scanning actions..."). Measured in the cloud (software renderer): `_update_scan_actions` 299 ms to 75 ms.
