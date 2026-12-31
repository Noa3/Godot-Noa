@tool
extends EditorPlugin

# Run: BUTLER_TEST_PATH=<path to butler> godot --headless --editor --path tools/godot-noa/tests/itch_export
# The upload steps use butler's --dry-run, so no itch.io account is needed and nothing is sent.

func _make_file(path: String, text: String = "x") -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_itch_test")
	OS.execute("rm", ["-rf", base])

	# Names.
	for good in ["noa/my-game", "a/b", "user_1/game_2"]:
		ok = ok and ItchExport.is_valid_target(good)
	for bad in ["", "noa", "noa/", "/game", "a/b/c", "Noa/game", "a b/c", "-x/y", "x/-y", "a/b;rm", "a/b:c", "a/b\n"]:
		if ItchExport.is_valid_target(bad):
			print("target accepted: ", bad)
			ok = false
	ok = ok and ItchExport.is_valid_channel("html5") and ItchExport.is_valid_channel("win-beta") and not ItchExport.is_valid_channel("") and not ItchExport.is_valid_channel("-x") and not ItchExport.is_valid_channel("a b") and not ItchExport.is_valid_channel("A") and not ItchExport.is_valid_channel("a:b")
	ok = ok and ItchExport.is_valid_version("") and ItchExport.is_valid_version("1.2.0-beta 3") and not ItchExport.is_valid_version("-1") and not ItchExport.is_valid_version("a\nb") and not ItchExport.is_valid_version(" 1") and not ItchExport.is_valid_version("x".repeat(65))
	ok = ok and ItchExport.get_page_url("noa/my-game") == "https://noa.itch.io/my-game" and ItchExport.get_page_url("bad") == ""
	ok = ok and ItchExport.get_channel("Windows") == "windows" and ItchExport.get_channel("Web") == "html5" and ItchExport.get_channel("macOS") == "osx" and ItchExport.get_channel("Android") == "android" and ItchExport.get_channel("iOS") == ""
	ProjectSettings.set_setting("godot_noa/itch/channel_linux", "linux-beta")
	ok = ok and ItchExport.get_channel("Linux") == "linux-beta"
	ProjectSettings.set_setting("godot_noa/itch/channel_linux", "bad channel")
	ok = ok and ItchExport.get_channel("Linux") == "linux"
	ProjectSettings.set_setting("godot_noa/itch/channel_linux", "linux")
	print("names: ", ok)

	# Arguments: one argument per value, nothing can become an option.
	var args := ItchExport.make_push_args("/b/game", "noa/g", "windows", "", false)
	ok = ok and args == PackedStringArray(["push", "--fix-permissions", "/b/game", "noa/g:windows"])
	args = ItchExport.make_push_args("/b/game", "noa/g", "html5", "1.0 rc", true)
	ok = ok and args == PackedStringArray(["push", "--fix-permissions", "--dry-run", "--userversion", "1.0 rc", "/b/game", "noa/g:html5"])
	ok = ok and ItchExport.make_push_args("-evil", "noa/g", "x", "", false).is_empty()
	ok = ok and ItchExport.make_push_args("/b", "noa/g;x", "x", "", false).is_empty()
	ok = ok and ItchExport.make_push_args("/b", "noa/g", "x y", "", false).is_empty()
	ok = ok and ItchExport.make_push_args("/b", "noa/g", "x", "--x", false).is_empty()
	print("args: ", ok)

	# Export checks.
	var win := base.path_join("win/game.exe")
	_make_file(win, "MZ")
	_make_file(base.path_join("win/game.pck"), "pck")
	var r := ItchExport.check_export(win, "Windows", false)
	ok = ok and r.error == 0 and r.source == base.path_join("win") and r.files == 2 and r.bytes == 5
	ok = ok and ItchExport.check_export(win, "Windows", true).error != 0
	ok = ok and ItchExport.check_export(win, "iOS", false).error != 0
	ok = ok and ItchExport.check_export("res://build/game.exe", "Windows", false).error != 0
	ok = ok and ItchExport.check_export(base.path_join("nope/game.exe"), "Windows", false).error != 0
	_make_file(base.path_join("proj/project.godot"))
	_make_file(base.path_join("proj/game.exe"))
	ok = ok and ItchExport.check_export(base.path_join("proj/game.exe"), "Windows", false).error != 0
	DirAccess.make_dir_recursive_absolute(base.path_join("empty"))
	ok = ok and ItchExport.check_export(base.path_join("empty/game.exe"), "Windows", false).error != 0
	_make_file(base.path_join("web1/game.html"))
	ok = ok and ItchExport.check_export(base.path_join("web1/game.html"), "Web", false).error != 0
	_make_file(base.path_join("web2/index.html"))
	_make_file(base.path_join("web2/index.wasm"))
	r = ItchExport.check_export(base.path_join("web2/index.html"), "Web", false)
	ok = ok and r.error == 0 and r.files == 2
	_make_file(base.path_join("and/game.aab"))
	ok = ok and ItchExport.check_export(base.path_join("and/game.aab"), "Android", false).error != 0
	_make_file(base.path_join("and/game.apk"))
	ok = ok and ItchExport.check_export(base.path_join("and/game.apk"), "Android", false).error == 0
	_make_file(base.path_join("mac/game.zip"), "zipdata")
	r = ItchExport.check_export(base.path_join("mac/game.zip"), "macOS", false)
	ok = ok and r.error == 0 and r.source == base.path_join("mac/game.zip") and r.files == 1
	print("checks: ", ok)

	# Remembered exports (kept outside the project files).
	ItchExport.set_record_file(base.path_join("rec/exports.json"))
	ok = ok and ItchExport.get_recorded_exports().is_empty()
	ItchExport.record_export("Windows", win, false)
	ItchExport.record_export("Web", base.path_join("web2/index.html"), false)
	ItchExport.record_export("Windows", win, true)
	ItchExport.record_export("iOS", "/x/y", false)
	var rec := ItchExport.get_recorded_exports()
	ok = ok and rec.size() == 2 and rec[0].os == "Windows" and rec[0].debug == true and rec[1].os == "Web" and rec[1].debug == false
	print("records: ", ok)

	# Redaction: a key in the environment never shows up in the log text.
	OS.set_environment("BUTLER_API_KEY", "abcdefgh12345678")
	ok = ok and ItchExport.redact("token abcdefgh12345678 end") == "token *** end" and ItchExport.has_butler_login()
	OS.unset_environment("BUTLER_API_KEY")
	ok = ok and ItchExport.redact("token abcdefgh12345678 end") == "token abcdefgh12345678 end"

	# Real butler, dry run only.
	var butler := OS.get_environment("BUTLER_TEST_PATH")
	if butler.is_empty():
		print("BUTLER_TEST_PATH not set: dry run skipped")
	else:
		ok = ok and ItchExport.get_butler_version(butler).begins_with("v") and ItchExport.get_butler_version("/nonexistent/butler") == ""
		var dialog := ItchUploadDialog.new()
		EditorInterface.get_base_control().add_child(dialog)
		var exports := [
			{"os": "Windows", "path": win, "debug": false},
			{"os": "Web", "path": base.path_join("web2/index.html"), "debug": false},
			{"os": "Linux", "path": base.path_join("nope/game"), "debug": false},
		]
		dialog.popup_upload(butler, "someone/somegame", "9.9", exports)
		dialog.set_dry_run(true)
		dialog.start_upload()
		var failed = await dialog.finished
		var text: String = dialog.get_log_text()
		print(text)
		ok = ok and failed == false
		ok = ok and "someone/somegame:windows" in text and "someone/somegame:html5" in text and text.count("Would push") == 2
		ok = ok and not ("someone/somegame:linux" in text) and "Finished." in text
		ok = ok and not dialog.is_running()
		# A butler that does not exist is reported, not hung.
		var dialog2 := ItchUploadDialog.new()
		EditorInterface.get_base_control().add_child(dialog2)
		dialog2.popup_upload("/nonexistent/butler", "someone/somegame", "", [exports[0]])
		dialog2.start_upload()
		failed = await dialog2.finished
		ok = ok and failed == true
		print("dialog: ", ok)

	# The Build Profiles window shows the itch.io section with the remembered exports and the butler status.
	var windows := EditorInterface.get_base_control().find_children("*", "BuildProfilesDialog", true, false)
	ok = ok and windows.size() == 1
	if windows.size() == 1:
		ItchExport.set_record_file(base.path_join("rec2/exports.json"))
		ItchExport.record_export("Windows", win, false)
		ItchExport.record_export("Linux", base.path_join("nope/game"), false)
		ProjectSettings.set_setting("godot_noa/itch/target", "Noa/My-Game")
		windows[0].popup_dialog()
		var texts := []
		for n in windows[0].find_children("*", "", true, false):
			if n is Label or n is Button:
				texts.append(n.text)
		var all := "\n".join(texts)
		print(all)
		ok = ok and "Upload to itch.io..." in all and "Page" in all and "Windows (windows)" in "\n".join(windows[0].find_children("*", "CheckBox", true, false).map(func(c): return c.text))
		if butler.is_empty():
			ok = ok and "was not found" in all
		else:
			ok = ok and "butler found:" in all
		windows[0].hide()
		print("window: ", ok)

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
