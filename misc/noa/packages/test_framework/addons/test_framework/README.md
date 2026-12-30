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
