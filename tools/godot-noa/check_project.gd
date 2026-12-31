extends SceneTree
## Checks a whole project and prints every problem with file and line. Built into the engine as
##   godotn --path <project> --check-project [--check-json] [--check-no-shaders] [--check-no-csharp] [--check-include-addons-off]
## and kept here as a normal script too (godotn --path <project> -s tools/godot-noa/check_project.gd).
## The engine copy is main/check_project_script.h, made from this file by tools/godot-noa/gen_check_project_header.py.
##
## What it loads and checks: every .gd (parse and analysis errors), every .gdshader (compile errors; needs a renderer, so not
## with --headless), every scene and resource (.tscn .scn .tres .res: missing files, broken references), project.godot (main
## scene, main script, autoload paths), C# (dotnet build of the .csproj in the project folder, if dotnet is installed).
## Exit code: 0 no errors, 1 at least one error, 2 the check itself failed. JSON: one line with ok, errors[], checked{}, skipped[].
## Errors that only follow from another error ("Failed to compile depended scripts") are marked cascade and hidden in the text.

## The logger is compiled from a string: an inner class of a script without a file (how the engine runs this check) does not
## get its virtual functions called.
const COLLECTOR_SOURCE := """extends Logger
var mutex := Mutex.new()
var items: Array[Dictionary] = []

func _log_error(function: String, file: String, line: int, code: String, rationale: String, _editor_notify: bool, error_type: int, _backtraces: Array[ScriptBacktrace]) -> void:
	mutex.lock()
	items.append({"function": function, "file": file, "line": line, "code": code, "rationale": rationale, "type": error_type})
	mutex.unlock()

func take() -> Array[Dictionary]:
	mutex.lock()
	var out: Array[Dictionary] = items.duplicate()
	items.clear()
	mutex.unlock()
	return out
"""

const HINTS := [
	["Unknown identifier in expression: '(INV_VIEW_MATRIX|VIEW_MATRIX|PROJECTION_MATRIX|MODEL_MATRIX|TIME|VERTEX|NORMAL|UV|COLOR|FRAGCOORD|SCREEN_UV|NODE_POSITION_WORLD)'",
		"Built-in shader variables are not visible inside your own functions: pass the value in as an argument."],
	["Cannot infer the type of",
		"The value has no known type here (untyped loop variable, Dictionary or Array element). Write the type: var x: float = ..."],
	["Identifier \"(\\w+)\" not declared in the current scope",
		"Not declared. If it is a class_name from another script, the class list may be old: run the check again; otherwise check the spelling and the scope."],
	["Could not find type \"(\\w+)\" in the current scope",
		"Unknown type. A class_name needs its script to be in the project and the class list (.godot/global_script_class_cache.cfg) to be current; this check refreshes it."],
	["Redefinition of '(\\w+)'", "The name is declared twice (an include file and the shader, or two uniforms)."],
	["Invalid call. Nonexistent function 'new' in base 'GDScript'", "Follows from a script that did not compile: fix the first error of the other script."],
]

var json_out := false
var do_shaders := true
var do_csharp := true
var include_addons := true
var collector: Logger
var errors: Array[Dictionary] = []
var skipped: Array[String] = []
var notes: Array[String] = []
var checked := {"scripts": 0, "shaders": 0, "scenes": 0, "resources": 0, "csharp_projects": 0}
var _seen := {}
var _current := ""


func _init() -> void:
	var args := OS.get_cmdline_args() + OS.get_cmdline_user_args()
	json_out = args.has("--check-json")
	do_shaders = not args.has("--check-no-shaders")
	do_csharp = not args.has("--check-no-csharp")
	include_addons = not args.has("--check-include-addons-off")
	_run.call_deferred()


func _run() -> void:
	if _refresh_class_cache():
		return
	var collector_script := GDScript.new()
	collector_script.source_code = COLLECTOR_SOURCE
	collector_script.reload()
	collector = collector_script.new()
	OS.add_logger(collector)
	var files := _list_files("res://")
	_check_project_settings()
	for f in files:
		var ext := f.get_extension().to_lower()
		if ext == "gd":
			_check_script(f)
	for f in files:
		var ext := f.get_extension().to_lower()
		if ext == "gdshader":
			_check_shader(f)
		elif ext == "tscn" or ext == "scn":
			_check_resource(f, "scenes")
		elif ext == "tres" or ext == "res":
			_check_resource(f, "resources")
	if do_csharp:
		_check_csharp()
	OS.remove_logger(collector)
	_finish()


# ---------------------------------------------------------------- files

func _list_files(dir_path: String) -> Array[String]:
	var out: Array[String] = []
	var da := DirAccess.open(dir_path)
	if da == null:
		return out
	var names: Array[String] = []
	for n in da.get_directories():
		names.append(n)
	names.sort()
	for n in names:
		if n.begins_with(".") or (not include_addons and n == "addons"):
			continue
		out.append_array(_list_files(dir_path.path_join(n)))
	var fnames: Array[String] = []
	for n in da.get_files():
		fnames.append(n)
	fnames.sort()
	for n in fnames:
		out.append(dir_path.path_join(n))
	return out


# ---------------------------------------------------------------- reporting

func _add(file: String, line: int, message: String, kind: String, severity := "error", cascade := false) -> void:
	var key := "%s:%d:%s" % [file, line, message]
	if _seen.has(key):
		return
	_seen[key] = true
	var e := {"file": file, "line": line, "severity": severity, "kind": kind, "message": message}
	if cascade:
		e["cascade"] = true
	for h in HINTS:
		var re := RegEx.create_from_string(h[0])
		if re != null and re.search(message) != null:
			e["hint"] = h[1]
			break
	errors.append(e)


## Moves what the engine logged since the last call into errors, filed under the file being checked.
func _drain(kind: String) -> int:
	var n := 0
	for it in collector.call("take"):
		var msg: String = it["rationale"] if not String(it["rationale"]).is_empty() else it["code"]
		var t: int = it["type"]
		var file: String = it["file"]
		var line: int = it["line"]
		var severity := "warning" if t == Logger.ERROR_TYPE_WARNING else "error"
		if not OS.has_feature("editor") and (msg.contains("Could not find base class \"Editor") or msg.contains("Could not find type \"Editor")):
			severity = "warning"
			msg += " (editor-only class: this engine build has no editor; check with an editor build)"
		if not file.begins_with("res://"):
			# an engine source location: report it against the file that was being loaded
			msg = "%s (engine: %s:%d)" % [msg, file, line]
			file = _current
			line = 0
		var cascade := msg.contains("Failed to compile depended scripts") or msg.contains("Compilation failed") or msg.begins_with("Failed to load script") or msg.begins_with("Shader compilation failed") or msg.begins_with("Failed loading resource") or msg.contains("Nonexistent function 'new' in base 'GDScript'")
		var k := kind
		if t == Logger.ERROR_TYPE_SHADER:
			k = "shader"
		elif t == Logger.ERROR_TYPE_SCRIPT:
			k = "script"
		_add(file, line, msg, k, severity, cascade)
		if severity == "error":
			n += 1
	return n


# ---------------------------------------------------------------- checks

func _check_script(path: String) -> void:
	_current = path
	checked["scripts"] += 1
	var res := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	var n := _drain("script")
	if res == null and n == 0:
		_add(path, 0, "could not load the script", "script")


func _check_shader(path: String) -> void:
	if not do_shaders:
		return
	if DisplayServer.get_name() == "headless":
		if not skipped.has("shaders: no renderer with --headless (start with a display or xvfb-run to compile them)"):
			skipped.append("shaders: no renderer with --headless (start with a display or xvfb-run to compile them)")
		return
	_current = path
	checked["shaders"] += 1
	var sh := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE) as Shader
	var n := _drain("shader")
	if sh == null:
		if n == 0:
			_add(path, 0, "could not load the shader", "shader")
		return
	var m := ShaderMaterial.new()
	m.shader = sh # the compile happens here
	_drain("shader")
	m = null


func _check_resource(path: String, bucket: String) -> void:
	_current = path
	checked[bucket] += 1
	var res := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_REUSE)
	var n := _drain("resource")
	if res == null and n == 0:
		_add(path, 0, "could not load", "resource")


func _check_project_settings() -> void:
	_current = "res://project.godot"
	var main_scene := String(ProjectSettings.get_setting("application/run/main_scene", ""))
	if not main_scene.is_empty() and not ResourceLoader.exists(main_scene):
		_add("res://project.godot", 0, "application/run/main_scene points to a file that does not exist: " + main_scene, "project")
	var main_script := String(ProjectSettings.get_setting("application/run/main_script", ""))
	if not main_script.is_empty() and not ResourceLoader.exists(main_script):
		_add("res://project.godot", 0, "application/run/main_script points to a file that does not exist: " + main_script, "project")
	for prop in ProjectSettings.get_property_list():
		var pname: String = prop["name"]
		if pname.begins_with("autoload/"):
			var p := String(ProjectSettings.get_setting(pname)).trim_prefix("*")
			if not ResourceLoader.exists(p):
				_add("res://project.godot", 0, "autoload '%s' points to a file that does not exist: %s" % [pname.trim_prefix("autoload/"), p], "project")


func _check_csharp() -> void:
	var projects: Array[String] = []
	for f in DirAccess.get_files_at("res://"):
		if f.ends_with(".csproj"):
			projects.append(f)
	if projects.is_empty():
		return
	var out: Array = []
	var code := OS.execute("dotnet", ["--version"], out, true)
	if code != 0:
		skipped.append("C#: dotnet was not found (install the .NET SDK to build the project)")
		return
	var root := ProjectSettings.globalize_path("res://")
	var line_re := RegEx.create_from_string("^(.+?)\\((\\d+),(\\d+)\\): (error|warning) ([A-Za-z]+\\d+): (.*?)(?: \\[.*\\])?$")
	var plain_re := RegEx.create_from_string("^(.+?): (error|warning) ([A-Za-z]+\\d+): (.*?)(?: \\[.*\\])?$")
	for proj in projects:
		checked["csharp_projects"] += 1
		var o: Array = []
		var c := OS.execute("dotnet", ["build", root.path_join(proj), "-nologo", "-v:q", "-consoleloggerparameters:NoSummary", "-p:GenerateFullPaths=true"], o, true)
		var parsed := 0
		for chunk in o:
			for ln in String(chunk).split("\n"):
				var l := ln.strip_edges()
				var m := line_re.search(l)
				if m != null:
					var f := m.get_string(1)
					f = "res://" + f.trim_prefix(root) if f.begins_with(root) else f
					_add(f, int(m.get_string(2)), "%s: %s" % [m.get_string(5), m.get_string(6)], "csharp", m.get_string(4))
					parsed += 1
					continue
				m = plain_re.search(l)
				if m != null:
					_add(proj, 0, "%s: %s" % [m.get_string(3), m.get_string(4)], "csharp", m.get_string(2))
					parsed += 1
		if c != 0 and parsed == 0:
			_add(proj, 0, "dotnet build failed (exit %d), no error line could be read" % c, "csharp")


# ---------------------------------------------------------------- global class list

## A project that was never opened in the editor has no class list, so every class_name is unknown. Writes the list from
## the scripts and runs the check again once. Returns true when it did (the outcome is then the child's).
func _refresh_class_cache() -> bool:
	if OS.get_environment("GODOTN_CHECK_REEXEC") == "1":
		return false
	var known := {}
	for c in ProjectSettings.get_global_class_list():
		known[String(c["class"])] = true
	var found: Array[Dictionary] = []
	var re_class := RegEx.create_from_string("(?m)^(?:@abstract\\s+)?class_name\\s+(\\w+)")
	var re_extends := RegEx.create_from_string("(?m)^extends\\s+(\\S+)")
	var missing := false
	for f in _list_files("res://"):
		if f.get_extension() != "gd":
			continue
		var text := FileAccess.get_file_as_string(f)
		var m := re_class.search(text)
		if m == null:
			continue
		var base := "RefCounted"
		var e := re_extends.search(text)
		if e != null:
			base = e.get_string(1).trim_prefix("\"").trim_suffix("\"")
		found.append({"base": StringName(base), "class": StringName(m.get_string(1)), "icon": "", "is_abstract": false,
			"is_tool": text.contains("@tool"), "language": &"GDScript", "path": f})
		if not known.has(m.get_string(1)):
			missing = true
	if not missing:
		return false
	var cfg := ConfigFile.new()
	var typed: Array[Dictionary] = []
	typed.assign(found)
	cfg.set_value("", "list", typed)
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://.godot"))
	if cfg.save("res://.godot/global_script_class_cache.cfg") != OK:
		notes.append("the class list is missing or old and could not be written")
		return false
	OS.set_environment("GODOTN_CHECK_REEXEC", "1")
	var out: Array = []
	var code := OS.execute(OS.get_executable_path(), OS.get_cmdline_args(), out, true)
	for chunk in out:
		print(String(chunk).trim_suffix("\n"))
	quit(code)
	return true


# ---------------------------------------------------------------- result

func _finish() -> void:
	var n_err := 0
	var n_warn := 0
	var n_cascade := 0
	for e in errors:
		if e["severity"] == "warning":
			n_warn += 1
		elif e.get("cascade", false):
			n_cascade += 1
		else:
			n_err += 1
	var ok := n_err + n_cascade == 0
	if json_out:
		print(JSON.stringify({"ok": ok, "errors": errors, "checked": checked, "skipped": skipped, "notes": notes}, "", false))
	else:
		for e in errors:
			if e.get("cascade", false):
				continue
			var where: String = e["file"] if int(e["line"]) <= 0 else "%s:%d" % [e["file"], e["line"]]
			print("%s: %s: %s" % [where, e["severity"], e["message"]])
			if e.has("hint"):
				print("    hint: " + e["hint"])
		for s in skipped:
			print("skipped: " + s)
		for s in notes:
			print("note: " + s)
		print("Checked %d scripts, %d shaders, %d scenes, %d resources, %d C# projects: %d errors%s, %d warnings." % [
			checked["scripts"], checked["shaders"], checked["scenes"], checked["resources"], checked["csharp_projects"], n_err,
			"" if n_cascade == 0 else " (+%d that follow from them, hidden)" % n_cascade, n_warn])
	quit(0 if ok else 1)
