extends SceneTree
## Checks of the test framework itself (run "--import" once first so the class names are known):  godot --headless --path misc/noa/packages/test_framework -s tests/run.gd

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _init() -> void:
	_run.call_deferred()


func _run() -> void:
	var scripts := TestRunner.find_scripts("res://tests/samples")
	check(scripts.size() == 1 and scripts[0].ends_with("test_math.gd"), "found scripts: %s" % [scripts])
	var from_top := TestRunner.find_scripts("res://tests")
	check(from_top.size() == 1 and from_top[0].ends_with("samples/test_math.gd"), "subfolders are searched: %s" % [from_top])
	var runner := TestRunner.new()
	var results := await runner.run_script("res://tests/samples/test_math.gd", root)
	var by := {}
	for r in results:
		by[r["name"]] = r
	check(results.size() == 5, "five tests (not_a_test is ignored), got %d" % results.size())
	check(by["test_add"]["status"] == "passed", "add passes")
	check(by["test_failing"]["status"] == "failed" and by["test_failing"]["messages"].size() == 3, "failing has 3 messages")
	check(by["test_failing"]["messages"][0].begins_with("one is not two"), "custom message first")
	check(by["test_skipped"]["status"] == "skipped" and by["test_skipped"]["messages"][0] == "not now", "skip")
	check(by["test_async"]["status"] == "passed", "await works")
	check(by["test_signal"]["status"] == "passed", "signal helpers + autofree")
	var s := TestRunner.summary(results)
	check(s["passed"] == 3 and s["failed"] == 1 and s["skipped"] == 1, "summary")
	# Filter.
	var r2 := TestRunner.new()
	r2.name_filter = "async"
	var only := await r2.run_script("res://tests/samples/test_math.gd", root)
	check(only.size() == 1 and only[0]["name"] == "test_async", "filter")
	# JUnit.
	var xml := TestRunner.to_junit(results)
	check('tests="5"' in xml and 'failures="1"' in xml and 'skipped="1"' in xml and "<failure" in xml and "<skipped" in xml, "junit")
	# A script with a parse error is a failure, not a crash is not testable here; a missing folder gives nothing.
	check(TestRunner.find_scripts("res://nope").is_empty(), "missing folder")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(1 if failures else 0)
