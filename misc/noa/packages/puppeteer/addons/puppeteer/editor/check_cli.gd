extends SceneTree
## Command line deformation check of a figure, for scripts and AI agents:
##   godot --headless --path <project> -s res://addons/puppeteer/editor/check_cli.gd -- res://figures/hero.puppet [--json report.json] [--quick] [--no-motions]
## Prints the report as text (one line per finding) and exits with 0 when there are no errors, 1 when the figure has errors, 2 when
## the file cannot be read. The project must have been opened once (`godot --headless --editor --quit --path <project>`) so the
## classes of the addon are known.
##
## Editor code: it is not part of an exported game.


func _initialize() -> void:
	await process_frame
	var path := ""
	var json_path := ""
	var options := {}
	var args := OS.get_cmdline_user_args()
	var i := 0
	while i < args.size():
		match args[i]:
			"--json":
				i += 1
				json_path = args[i] if i < args.size() else ""
			"--quick":
				options["quick"] = true
			"--no-motions":
				options["motions"] = false
			_:
				path = args[i]
		i += 1
	if path == "":
		print("Usage: godot --headless --path <project> -s res://addons/puppeteer/editor/check_cli.gd -- <figure.puppet> [--json report.json] [--quick] [--no-motions]")
		quit(2)
		return
	var report := PuppeteerRigCheck.check_file(path, root, options)
	print(PuppeteerRigCheck.describe(report))
	if json_path != "":
		var f := FileAccess.open(json_path, FileAccess.WRITE)
		if f == null:
			print("Cannot write ", json_path)
			quit(2)
			return
		f.store_string(JSON.stringify(report, "\t"))
	var unreadable := false
	for finding: Dictionary in report["findings"]:
		unreadable = unreadable or finding["kind"] == "load"
	quit(2 if unreadable else (0 if report["ok"] else 1))
