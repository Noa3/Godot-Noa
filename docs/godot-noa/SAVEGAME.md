# Save games (module `savegame`)

A ready-made save system for all platforms. It consists of four parts that can be used individually:

| Class | Purpose |
|---|---|
| `SaveSystem` (singleton) | Slots with name, time, play time and preview image; versions with upgrade steps; background saving; recovery from damaged files |
| `SaveMarker` (node) | Marks in the editor what is saved from a node |
| `PlayerPrefs` (singleton) | Simple key-value store for settings and flags, in the style of Unity's PlayerPrefs (for imported Unity projects) |
| `SaveCloudProvider` | Interface that packages (Steam etc.) fill later. The engine itself talks to no service |

## Quick use

```gdscript
# Save (blocks briefly) or in the background (no stutter):
SaveSystem.save_slot("slot1", {"gold": 120, "level": "forest"}, {
    "display_name": "Chapter 2",
    "play_time": 3600.0,
    "thumbnail": get_viewport().get_texture().get_image(),
})
SaveSystem.save_slot_async("auto", state)           # result: signal save_finished

# Load:
var result := SaveSystem.load_slot("slot1")
if result.is_ok():
    var data: Dictionary = result.data
else:
    print(result.message)                           # readable reason

# List for a menu:
for info in SaveSystem.list_slots():
    print(info.slot, info.display_name, info.saved_at, info.play_time)
    var image: Image = info.get_thumbnail()
```

Slot IDs are file names: 1 to 64 characters from `a-z`, `0-9`, `_`, `-`. The player-facing name goes in `display_name`. The restriction avoids path tricks, case collisions (Windows, macOS) and reserved Windows names.

### Marking what is saved

Add `SaveMarker` as a child of a node and enter the parent's properties in the inspector (`position`, `health`, also `scale:x`). Then:

```gdscript
var state := SaveSystem.collect_state()     # all markers of the running scene
SaveSystem.save_slot("slot1", state)
...
var report := SaveSystem.apply_state(result.data)   # which markers were applied, skipped or not found
```

Additional values are supplied by a parent node with the methods `_get_save_data() -> Dictionary` and `_apply_save_data(data)`. `save_id` on the marker makes the ID stable; empty = path of the parent. **Which properties are set is decided by the scene, never by the file:** a modified save file cannot change other properties, and values of the wrong type are skipped. Objects (scenes, nodes) are not saved; the game creates them itself from the data.

## Safety when loading

Loading never runs code from the file. Objects, scripts, Callables and RIDs are rejected when saving (with the path to the spot, e.g. `[inventory][0]`) and checked again when loading; even a deliberately crafted file with a valid checksum is rejected if it contains an object. Before the data is decoded, the SHA-256 checksum is checked, and the size from the file header is limited by the platform limit (no memory bomb from a small file).

## Damaged files and crashes

Writing never leaves a half-written save in the place of the old one:

1. The new file is written as `<slot>.sav.tmp` and read back (checksum).
2. The existing file, if itself valid, becomes `<slot>.sav.bak` (older ones `.bak2` etc.; the count is set by `savegame/backup_count`, default 2). A damaged file becomes `.corrupt` and never overwrites a good backup.
3. `.tmp` becomes `<slot>.sav`.

At every moment at least one complete file exists. When loading, the newest file that passes the checksum is taken (main file, otherwise `.tmp`, otherwise the backups). `SaveLoadResult.source` says where the state came from (`main`, `temporary`, `backup`), `damaged_files` how many files were unusable; in the slot menu there is `SaveSlotInfo.recovered`. Loading never writes anything. Writing builds on `FileAccess`; the project setting `application/config/safe_file_writes` additionally protects all other files the game writes itself. The save system does not depend on it.

## Versions and upgrades

```gdscript
# Project setting savegame/version = 3  (or SaveSystem.current_version = 3)
SaveSystem.add_migration(1, func(d): d["gold"] = d.get("coins", 0); d.erase("coins"); return d)
SaveSystem.add_migration(2, func(d): d["inventory"] = []; return d)
```

A step `n` converts data from version `n` to `n+1` and returns the dictionary. On load, all missing steps run in sequence (`SaveLoadResult.migrated_from` says from which version). If a step is missing, loading fails with `ERR_UNAVAILABLE` and a message saying which step is missing. A state from a **newer** game version is not loaded (`ERR_FILE_UNRECOGNIZED`); the file stays untouched. Loading never writes: only the next save stores the new version, until then the old state lies unchanged (and after saving in the backup). With the option `{"migrate": false}` you get the raw data.

For Unity projects: saves that exist there as JSON can be read with `JSON.parse_string` and brought into this format with `save_slot` and `version`; custom binary formats must be read by the game itself.

## Saving in the background

`save_slot_async` encodes the data at once on the calling thread (that is the snapshot; afterwards the game may change the data); compression, checksum, writing, checking and moving run on a separate low-priority thread. Jobs run in order; a new job for the same slot replaces one that has not started yet (its signal reports `ERR_SKIP`), so frequent autosaves do not pile up. `load_slot`, `list_slots` etc. wait for open jobs, so they always see the latest state. When the game quits, the queue is worked off. `flush(timeout_msec)` waits by itself. Platforms without threads (web without thread support) write immediately and report the result in the next frame.

The snapshot costs time on the calling thread that grows with the amount of data. Measured in a debug build (unoptimised, cloud VM): 30 MB of binary data plus 20 000 entries in a dictionary: 76 ms for the call to `save_slot_async`, then about 70 ms more in the background, loading 135 ms. A release build is considerably faster; for huge worlds it is advisable to save only what changed in separate slots or parts. The preview image is scaled down on the background thread (longest side `savegame/thumbnail_max_size`, default 256 pixels) and stored as PNG. Fetching the image from the viewport (`get_image()`) waits for the graphics card and can itself cost a hitch: best take it shortly after loading a scene or from a small viewport of its own.

## Platforms and their limits

`SaveSystem.get_platform_info()` returns the values for the running platform.

| Platform | Location (`user://`) | Note |
|---|---|---|
| Windows, Linux, macOS | The app's user folder | On Windows, rename does not replace atomically (the target is deleted first); the system therefore moves the old file away first, so that never only a half file is left. Default limit per save 256 MB. |
| Android | Internal app storage | The app can be ended at any time. Signal `autosave_requested("pause")` on pause, after which the system waits up to 2 s for open write jobs. Uninstalling deletes the data (for backup: a cloud provider). Default limit 64 MB. |
| iOS | App folder | As Android; the operating system gives only a few seconds in the background. Default limit 64 MB. |
| Web | IndexedDB | The browser keeps the files in memory and copies them to the database slightly later; closing the tab immediately can lose the last state. The system triggers the copy after every write and reports `autosave_requested("focus_out")` when the tab loses focus (project setting `savegame/autosave_on_focus_out`, on by default on web). Storage is small and can be cleared by the browser (`request_persistent_storage()` asks for protection against that); in private windows `persistent` is false and nothing survives a reload. Default limit 16 MB. |
| Consoles | not supported | Would need platform agreements of its own. |

The limit can be changed with `savegame/max_size_mb` (0 = platform default). Data that is too large is rejected when saving with `ERR_OUT_OF_MEMORY` and a readable message, not only by the file system.

**Autosave on pause/close:** the system does not know the game state. The game connects `SaveSystem.autosave_requested` to its own function that saves the state (`save_slot_async`). The system then waits for the queue.

## PlayerPrefs

```gdscript
PlayerPrefs.set_int("volume", 7)
var v := PlayerPrefs.get_int("volume", 5)    # 5 = default if nothing is stored
PlayerPrefs.set_float / get_float, set_string / get_string, set_bool / get_bool
PlayerPrefs.has_key("x"); delete_key("x"); delete_all(); save()
```

The type matters: a key stored as a string returns the default for `get_int`. Writing happens `savegame/prefs_autosave_delay` seconds (default 2) after the last change, on pause, close and quit, and with `save()`. The file (`savegame/prefs_path`, default `user://player_prefs.sav`) has the same format and safety as slots.

Unlike Unity (registry/plist), the values live in a file in the game's user folder; values of a game played in Unity cannot be taken over automatically.

## Cloud saves

Extend `SaveCloudProvider` (GDScript, GDExtension) and set it with `SaveSystem.set_cloud_provider()`. The system calls `_upload_slot(slot, file, sequence)` after every successful local save (main thread, must not block) and `_delete_slot` on delete. `SaveSystem.cloud_list_slots()` asks `_list_remote_slots()`, `cloud_pull_slot(slot)` loads through `_download_slot()` and stores the file locally (after a full check). The conflict "local and cloud are both newer" is resolved by the game (the sequence numbers are in `SaveSlotInfo.sequence` and in the cloud data). `export_slot_data()` / `import_slot_data()` hand out and take the file as bytes.

## File format

`"GNSV"`, container version (1), flags (bit 0 = zstd-compressed), 3 length fields, header (Variant without objects: name, time, play time, version, sequence, metadata, preview image), payload (Variant without objects), SHA-256. The header can be read without the payload (slot list without loading all saves). The sequence number grows with every write and decides which of several files is the newest (independent of the device clock).

## Project settings

`savegame/directory` (`user://saves`), `version` (1), `backup_count` (2, 1 to 9), `compress` (on), `verify_files` (on: read back after writing and check the main file before moving), `max_size_mb` (0 = platform), `thumbnail_max_size` (256), `autosave_on_focus_out` (web on), `prefs_autosave_delay` (2 s), `prefs_path`.

## Removing the module

`modules/savegame`. With `module_savegame_enabled=no` it is not in the build. Slim export leaves the module out by itself if the project names none of its classes (`SaveSystem`, `PlayerPrefs`, `SaveMarker`, ...).

## Tests

Unit tests: `bin/godot... --test --test-case="*SaveGame*"` (10 cases: format, damaged files, crashes during swap, migration, background, markers, PlayerPrefs, unsafe values). Script test: `tests/savegame/` (see the README there).

## Not included

Encryption of saves (protection against cheating is not achievable with files on the player's device; `FileAccess.open_encrypted` remains for games that want it), consoles, a ready-made cloud provider (comes as a package), merging on conflict.
