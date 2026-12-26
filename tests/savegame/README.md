# Savegame: script test

Runs the save system from GDScript (headless, no window). Needs an editor build with the `savegame` module.

    bin/godot.<platform>.editor.<...> --headless --path tests/savegame --script test.gd        # prints RESULT PASS
    bin/godot.<platform>.editor.<...> --headless --path tests/savegame --script quit_test.gd   # timing; onquit.save must exist afterwards

`test.gd`: save, load, migration (version 1 to 2), refused object and bad slot id, background save and load with signals, a fake cloud provider, `SaveMarker`, `PlayerPrefs` (delayed write), the pause notification (`autosave_requested`).
`quit_test.gd`: a large save in the background (time of the call on the main thread, wait, load) and a save that is still queued when the game quits: the file must be there afterwards. The files are written to the `user://` folder of the project (`gdtest_saves`, `quit_saves`).

The unit tests run with `bin/... --test --test-case="*SaveGame*"` (build with `tests=yes`).
