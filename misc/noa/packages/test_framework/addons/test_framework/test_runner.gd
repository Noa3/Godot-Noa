class_name TestRunner
extends RefCounted
## Finds test scripts, runs their test_ methods and collects the results.
##
## var runner := TestRunner.new()
## var results := await runner.run_directory("res://tests", host_node)
## Each result: {"script", "class", "name", "status": "passed" | "failed" | "skipped", "messages": PackedStringArray, "ms", "asserts"}.

signal test_finished(result: Dictionary)

var name_filter := ""
var _stop := false


## Test scripts below a folder: files named test_*.gd or *_test.gd, sorted.
static func find_scripts(dir_path: String) -> PackedStringArray:
	var found := PackedStringArray()
	var da := DirAccess.open(dir_path)
	if da == null:
		return found
	da.list_dir_begin()
	var names: Array[String] = []
	var n := da.get_next()
	while n != "":
		names.append(n)
		n = da.get_next()
	da.list_dir_end()
	names.sort()
	for entry in names:
		if entry.begins_with("."):
			continue
		var path := dir_path.path_join(entry)
		if da.current_is_dir() and DirAccess.dir_exists_absolute(path):
			found.append_array(find_scripts(path))
		elif entry.ends_with(".gd") and (entry.begins_with("test_") or entry.ends_with("_test.gd")):
			found.append(path)
	return found


## The test_ methods of a script, in the order of the file.
static func test_methods(script: Script) -> PackedStringArray:
	var out := PackedStringArray()
	for m in script.get_script_method_list():
		if String(m["name"]).begins_with("test_"):
			out.append(m["name"])
	return out


func stop() -> void:
	_stop = true


func run_directory(dir_path: String, host: Node) -> Array[Dictionary]:
	var results: Array[Dictionary] = []
	for path in find_scripts(dir_path):
		results.append_array(await run_script(path, host))
		if _stop:
			break
	return results


func run_script(path: String, host: Node) -> Array[Dictionary]:
	var results: Array[Dictionary] = []
	var script := load(path) as GDScript
	if script == null or not script.can_instantiate():
		results.append(_result(path, "", "(load)", "failed", ["The script could not be loaded (a parse error?)."], 0, 0))
		test_finished.emit(results[-1])
		return results
	var methods := test_methods(script)
	if methods.is_empty():
		return results
	var test := script.new() as TestCase
	if test == null:
		results.append(_result(path, "", "(class)", "failed", ["The script does not extend TestCase."], 0, 0))
		test_finished.emit(results[-1])
		return results
	var class_label := path.get_file().get_basename()
	host.add_child(test)
	await test.before_all()
	for m in methods:
		if _stop:
			break
		if not name_filter.is_empty() and not (name_filter.to_lower() in (class_label + "." + m).to_lower()):
			continue
		test._failures = PackedStringArray()
		test._skipped = false
		test._skip_reason = ""
		test._asserts = 0
		var started := Time.get_ticks_usec()
		await test.before_each()
		if not test._skipped:
			await test.call(m)
		await test.after_each()
		for o in test._autofree:
			if is_instance_valid(o):
				if o is Node and o.get_parent() != null:
					o.get_parent().remove_child(o)
				o.free()
		test._autofree.clear()
		var ms := (Time.get_ticks_usec() - started) / 1000.0
		var status := "skipped" if test._skipped else ("failed" if not test._failures.is_empty() else "passed")
		var messages: Array = [test._skip_reason] if test._skipped and not test._skip_reason.is_empty() else Array(test._failures)
		results.append(_result(path, class_label, m, status, messages, ms, test._asserts))
		test_finished.emit(results[-1])
	await test.after_all()
	host.remove_child(test)
	test.free()
	return results


static func _result(path: String, class_label: String, test_name: String, status: String, messages: Array, ms: float, asserts: int) -> Dictionary:
	return {"script": path, "class": class_label, "name": test_name, "status": status, "messages": PackedStringArray(messages), "ms": ms, "asserts": asserts}


static func summary(results: Array[Dictionary]) -> Dictionary:
	var s := {"total": results.size(), "passed": 0, "failed": 0, "skipped": 0}
	for r in results:
		s[r["status"]] += 1
	return s


## JUnit XML for build servers (one testsuite per script).
static func to_junit(results: Array[Dictionary]) -> String:
	var by_script := {}
	for r in results:
		if not by_script.has(r["script"]):
			by_script[r["script"]] = []
		by_script[r["script"]].append(r)
	var xml := '<?xml version="1.0" encoding="UTF-8"?>\n<testsuites>\n'
	for script in by_script:
		var list: Array = by_script[script]
		var failed := 0
		var skipped := 0
		var time := 0.0
		for r in list:
			failed += 1 if r["status"] == "failed" else 0
			skipped += 1 if r["status"] == "skipped" else 0
			time += r["ms"] / 1000.0
		xml += '  <testsuite name="%s" tests="%d" failures="%d" skipped="%d" time="%.3f">\n' % [String(script).xml_escape(true), list.size(), failed, skipped, time]
		for r in list:
			xml += '    <testcase classname="%s" name="%s" time="%.3f"' % [String(r["class"]).xml_escape(true), String(r["name"]).xml_escape(true), r["ms"] / 1000.0]
			if r["status"] == "passed":
				xml += "/>\n"
			elif r["status"] == "skipped":
				xml += '><skipped message="%s"/></testcase>\n' % String("; ".join(r["messages"])).xml_escape(true)
			else:
				xml += '><failure message="%s"/></testcase>\n' % String("; ".join(r["messages"])).xml_escape(true)
		xml += "  </testsuite>\n"
	return xml + "</testsuites>\n"
