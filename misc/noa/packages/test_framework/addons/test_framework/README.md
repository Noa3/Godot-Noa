# Test Framework

Unit and integration tests for GDScript projects.

1. Enable the plugin (Project Settings > Plugins). The **Test Runner** panel appears at the bottom.
2. Write tests in a folder, for example `res://tests/test_player.gd`:

```gdscript
extends TestCase

func before_each():
	pass # runs before every test (also: before_all, after_each, after_all)

func test_health_drops():
	var p = autofree(Player.new())
	p.hit(3)
	assert_eq(p.health, 7)

func test_waits_a_frame():
	await get_tree().process_frame   # tests may await
	assert_true(true)
```

Files named `test_*.gd` or `*_test.gd` are found in the folder and its subfolders; methods named `test_*` are the tests. The test is a node in the scene tree while it runs.

Assertions: `assert_true`, `assert_false`, `assert_eq`, `assert_ne`, `assert_almost_eq`, `assert_null`, `assert_not_null`, `assert_gt`, `assert_lt`, `assert_between`, `assert_has`, `assert_signal_emitted` (after `watch_signal`), `fail`. Every assertion takes an optional message as the last argument. A failed assertion does not stop the test. `skip("reason")` skips, `autofree(obj)` and `add_child_autofree(node)` clean up after the test.

## Build servers

```
godot --headless --path <project> -s res://addons/test_framework/cli.gd -- --dir=res://tests --junit=user://results.xml --filter=player
```

Searches subfolders too. Prints one line per test and a summary. Exit code 1 if a test failed, 2 if no test was found. Own code, written from the documented behavior of unit test frameworks in general.

## Play tests (scripted runs of a real scene)

`Playtest` runs a scene like a player would and records what happened, in a window or with `--headless`:

```gdscript
# res://tests/play_jump.gd
extends RefCounted

func run(p) -> void:                       # p is a Playtest, run may await
	await p.step(30)                        # frames
	await p.action("jump")                  # also: key(KEY_SPACE), click(pos), touch(pos), mouse_move, gamepad_button, gamepad_axis
	await p.wait_until(func(): return p.find("Player").global_position.y > 2.0, 120, "player in the air")
	await p.screenshot("jump")              # out/jump.png and out/jump.json (every node: class, path, position, screen position, on_screen, text, groups)
	p.check_screenshot("jump", "res://tests/baselines/jump.png")
	p.check_eq(p.find("Score").text, "1")
```

```
godot --path <project> -s res://addons/test_framework/playtest_cli.gd -- --play=res://tests/play_jump.gd [--scene=res://main.tscn] [--out=dir] [--seed=1] [--update-baselines] [--json]
```

- The scene defaults to the project's main scene. Add `--fixed-fps 60` (before `-s`) so a frame is always 1/60 s of game time.
- Exit code: 0 passed, 1 a check failed or the engine printed an error (script, shader or engine error, not warnings), 2 wrong usage or the script did not load, 3 whole-run timeout (`--timeout`, default 300 s).
- **Hang watchdog**: when no frame is drawn for `--stall` seconds (default 30; for example a covered window that the desktop suspended, or a hung driver) the process prints `PLAYTEST HANG` and kills itself (shell status 137), so a script never waits forever. Run window tests in a visible window or use `--headless`.
- Pictures: `screenshot` needs a display; with `--headless` it writes only the node dump. `check_screenshot` shrinks both pictures to 256 px and fails above a mean difference of 0.01 or when more than 0.5 % of the pixels differ by more than 0.1. A missing baseline fails unless `--update-baselines` is given (then it is written). `contact_sheet(name, paths, columns)` puts many pictures in one PNG.
- `seed_random(n)` makes random numbers repeatable; `dump()` returns the node data without taking a picture; `check`, `check_eq`, `check_near` record failures without stopping.
- Inside a `TestCase`, `var p := add_child_autofree(Playtest.new())` gives the same helper to a normal test.

The sample in `tests/play/` is checked by `tools/godot-noa/test_playtest.sh <godot binary>`. Nothing in this addon is part of an exported game unless the project includes the addon folder in the export.
