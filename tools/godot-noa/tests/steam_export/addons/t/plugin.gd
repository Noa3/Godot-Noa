@tool
extends EditorPlugin

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_steam_test")
	OS.execute("rm", ["-rf", base])
	DirAccess.make_dir_recursive_absolute(base.path_join("My Game Build"))
	var exe := base.path_join("My Game Build").path_join("game.x86_64")
	ProjectSettings.set_setting("godot_noa/steam/app_id", "480")
	ProjectSettings.set_setting("godot_noa/steam/depot_id", "")

	var r = SteamExport.write_files(exe, false)
	print("release: ", r)
	var vdf := base.path_join("steam_build/app_build_480.vdf")
	ok = ok and r.error == 0 and FileAccess.file_exists(vdf) and FileAccess.file_exists(base.path_join("steam_build/README.txt"))
	var text := FileAccess.get_file_as_string(vdf)
	print(text)
	ok = ok and '"AppID" "480"' in text and '"481"' in text and '"ContentRoot" "../My Game Build/"' in text
	ok = ok and not FileAccess.file_exists(base.path_join("My Game Build/steam_appid.txt"))
	# No login data anywhere.
	var all := text + FileAccess.get_file_as_string(base.path_join("steam_build/README.txt"))
	ok = ok and not ("password" in text.to_lower()) and not ("\"username\"" in text.to_lower()) and not ("\"account\"" in text.to_lower())
	ok = ok and "asks for your password" in all and "<your account name>" in all

	r = SteamExport.write_files(exe, true)
	ok = ok and r.error == 0 and FileAccess.get_file_as_string(base.path_join("My Game Build/steam_appid.txt")).strip_edges() == "480"

	ProjectSettings.set_setting("godot_noa/steam/depot_id", "999")
	SteamExport.write_files(exe, false)
	ok = ok and '"999"' in FileAccess.get_file_as_string(vdf)

	# Bad input.
	ok = ok and SteamExport.is_valid_id("480") and not SteamExport.is_valid_id("") and not SteamExport.is_valid_id("0") and not SteamExport.is_valid_id("12a") and not SteamExport.is_valid_id("012") and not SteamExport.is_valid_id("12345678901") and not SteamExport.is_valid_id("1 2")
	for bad in ["abc", "480; rm", "-1", ""]:
		ProjectSettings.set_setting("godot_noa/steam/app_id", bad)
		r = SteamExport.write_files(exe, true)
		print("bad app id ", bad, ": ", r.error)
		ok = ok and r.error != 0
	ProjectSettings.set_setting("godot_noa/steam/app_id", "480")
	ProjectSettings.set_setting("godot_noa/steam/depot_id", "x")
	ok = ok and SteamExport.write_files(exe, false).error != 0
	ProjectSettings.set_setting("godot_noa/steam/depot_id", "")
	ok = ok and not SteamExport.is_safe_folder_name('a"b') and not SteamExport.is_safe_folder_name("a\nb") and not SteamExport.is_safe_folder_name("a{b") and SteamExport.is_safe_folder_name("My Game Build")
	var evil := base.path_join('x"y')
	DirAccess.make_dir_recursive_absolute(evil)
	r = SteamExport.write_files(evil.path_join("game"), false)
	print("quote in folder: ", r.error)
	ok = ok and r.error != 0
	# Inside the project: refused.
	r = SteamExport.write_files("res://build/game", false)
	ok = ok and r.error != 0 and not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path("res://steam_build"))
	ProjectSettings.set_setting("godot_noa/steam/app_id", "")

	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
