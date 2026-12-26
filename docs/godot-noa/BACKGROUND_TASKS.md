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
