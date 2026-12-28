extends SceneTree
# Tests ExtensionCatalog.install_tool_archive with .tar.gz files: good archives unpack (long names, links become
# copies, folder strip, executable bit) and every unsafe archive is refused without leaving files outside the stage.
#
#   python3 -I make_archives.py /tmp/tar_install/archives
#   godot --headless --path tools/godot-noa/tests/tar_install -s run.gd -- /tmp/tar_install
# The editor build is needed (ExtensionCatalog is an editor class). Prints PASS/FAIL per case and exits 1 on a failure.

var base := "/tmp/tar_install"
var failures := 0

func _entry(strip: String, sha: String) -> Dictionary:
	return {"id": "tartest", "kind": "tool", "name": "tartest", "version": "1.0", "downloads": {"linuxbsd.x86_64": {"sha256": sha, "strip": strip, "executables": ["bin/tool"]}}}

func _run(name: String, strip: String, expect_ok: bool, check := Callable()) -> void:
	var path := "%s/archives/%s.tar.gz" % [base, name]
	var tools := "%s/tools_%s" % [base, name]
	DirAccess.make_dir_recursive_absolute(tools)
	var r: Dictionary = ExtensionCatalog.install_tool_archive(_entry(strip, FileAccess.get_sha256(path)), path, true, "linuxbsd.x86_64", tools)
	var ok := int(r["error"]) == OK
	var pass_ := ok == expect_ok
	if pass_ and ok and check.is_valid():
		pass_ = check.call(tools + "/tartest/1.0")
	if not pass_:
		failures += 1
	print("PASS " if pass_ else "FAIL ", name, ": ", r["message"])

func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() > 0:
		base = args[0]
	var long_dir := "d".repeat(60) + "/" + "e".repeat(60)
	_run("good", "pkg/", true, func(d):
		var good := true
		for f in ["bin/tool", "lib/libx.so.1.2", "lib/libx.so.1", "lib/libx.so", long_dir + "/long.txt"]:
			if not FileAccess.file_exists(d + "/" + f):
				print("  missing ", f)
				good = false
		if FileAccess.file_exists(d + "/ignored.txt") or FileAccess.file_exists(d + "/other/ignored.txt"):
			print("  a file outside the strip folder was unpacked")
			good = false
		if FileAccess.get_file_as_bytes(d + "/lib/libx.so") != FileAccess.get_file_as_bytes(d + "/lib/libx.so.1.2"):
			print("  the link was not unpacked as a copy")
			good = false
		if OS.get_name() != "Windows" and (FileAccess.get_unix_permissions(d + "/bin/tool") & 0100) == 0:
			print("  the program is not executable")
			good = false
		return good)
	_run("goodgnu", "pkg/", true, func(d): return FileAccess.file_exists(d + "/" + long_dir + "/long.txt"))
	for n in ["dotdot", "dotdot2", "abs", "symout", "symabs", "symdir", "hard", "fifo", "trunc", "badsum"]:
		_run(n, "pkg/", false)
	for f in [base + "/evil.txt", "/tmp/evil_abs.txt", base + "/tools_dotdot/evil.txt"]:
		if FileAccess.file_exists(f):
			failures += 1
			print("FAIL file outside the install folder: ", f)
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(1 if failures > 0 else 0)
