extends SceneTree
## Runs the tests without a window, for build servers:
##   godot --headless --path <project> -s res://addons/test_framework/cli.gd -- --dir=res://tests [--junit=user://results.xml] [--filter=text]
## Searches the folder and its subfolders. Prints one line per test and a summary. Exit code: 1 if a test failed (or a script could not be loaded),
## 2 if no test was found, else 0.


func _init() -> void:
	var dir := "res://tests"
	var junit := ""
	var filter := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--dir="):
			dir = arg.trim_prefix("--dir=")
		elif arg.begins_with("--junit="):
			junit = arg.trim_prefix("--junit=")
		elif arg.begins_with("--filter="):
			filter = arg.trim_prefix("--filter=")
	_run.call_deferred(dir, junit, filter)


func _run(dir: String, junit: String, filter: String) -> void:
	var runner := TestRunner.new()
	runner.name_filter = filter
	runner.test_finished.connect(func(r: Dictionary):
		print("%s %s.%s%s" % [String(r["status"]).to_upper(), r["class"], r["name"], "" if r["messages"].is_empty() else "  " + "; ".join(r["messages"])]))
	var results := await runner.run_directory(dir, root)
	var s := TestRunner.summary(results)
	print("Tests: %d, passed: %d, failed: %d, skipped: %d" % [s["total"], s["passed"], s["failed"], s["skipped"]])
	if s["total"] == 0:
		printerr("No tests found in %s (looking for test_*.gd or *_test.gd in the folder and its subfolders, with test_ methods)." % dir)
		quit(2)
		return
	if not junit.is_empty():
		var f := FileAccess.open(junit, FileAccess.WRITE)
		if f:
			f.store_string(TestRunner.to_junit(results))
		else:
			printerr("Could not write ", junit)
	quit(1 if s["failed"] > 0 else 0)
