@tool
extends EditorPlugin

func _w(path: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()

func _names(zip: String) -> PackedStringArray:
	var r := ZIPReader.new()
	r.open(zip)
	var n := r.get_files()
	r.close()
	return n

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var base := OS.get_cache_dir().path_join("godot_noa_share_test")
	OS.execute("rm", ["-rf", base])
	DirAccess.make_dir_recursive_absolute(base)
	OS.execute("rm", ["-rf", ProjectSettings.globalize_path("res://stuff"), ProjectSettings.globalize_path("res://packages"), ProjectSettings.globalize_path("res://addons/dlss_x"), ProjectSettings.globalize_path("res://addons/own")])

	# Pure helpers.
	ok = ok and ProjectShare.is_secret_file("release.KEYSTORE") and ProjectShare.is_secret_file(".env") and ProjectShare.is_secret_file(".env.local") and ProjectShare.is_secret_file("export_credentials.cfg") and ProjectShare.is_secret_file("a.p12")
	ok = ok and not ProjectShare.is_secret_file("player.gd") and not ProjectShare.is_secret_file("keyboard.png")
	ok = ok and ProjectShare.is_skipped_folder(".godot") and ProjectShare.is_skipped_folder(".git") and not ProjectShare.is_skipped_folder("addons")
	ok = ok and ProjectShare.clean_preset_line('script_encryption_key="ABCDEF"') == 'script_encryption_key=""'
	ok = ok and ProjectShare.clean_preset_line('keystore/release_password="x"') == 'keystore/release_password=""'
	ok = ok and ProjectShare.clean_preset_line('name="Windows"') == 'name="Windows"'

	_w("res://stuff/player.gd", "extends Node")
	_w("res://stuff/secret.keystore", "KEY")
	_w("res://.env", "TOKEN=1")
	_w("res://.git/config", "git")
	_w("res://.godot/cache.bin", "cache")
	_w("res://export_presets.cfg", '[preset.0]\nname="Windows"\nscript_encryption_key="DEADBEEF"\n')
	_w("res://addons/own/plugin.cfg", "own addon")
	_w("res://packages/pkg_a/a.gd", "pkg")
	_w("res://addons/dlss_x/d.dll", "NVIDIA")
	_w("res://packages.json", JSON.stringify({"dependencies": {"pkg_a": {"source": "folder", "path": "/x"}}, "extensions": {"dlss_x": {"install_to": "res://addons/dlss_x", "no_redistribute": true, "sha256": "0".repeat(64), "download_url": "https://example.com/d.zip"}}}))

	var plan: Dictionary = ProjectShare.plan(false)
	print("plan: ", plan)
	var files: Array = plan.files
	ok = ok and "stuff/player.gd" in files and "packages.json" in files and "export_presets.cfg" in files and "addons/own/plugin.cfg" in files
	ok = ok and not ("stuff/secret.keystore" in files) and not (".env" in files) and not (".git/config" in files) and not (".godot/cache.bin" in files)
	ok = ok and "stuff/secret.keystore" in plan.secrets_skipped and ".env" in plan.secrets_skipped
	ok = ok and not ("packages/pkg_a/a.gd" in files) and not ("addons/dlss_x/d.dll" in files)

	# Packages in: the normal one comes along, the one that must not be passed on never does.
	plan = ProjectShare.plan(true)
	files = plan.files
	ok = ok and "packages/pkg_a/a.gd" in files and not ("addons/dlss_x/d.dll" in files)
	ok = ok and "dlss_x" in plan.packages_skipped and "pkg_a" in plan.packages_included

	var zip := base.path_join("share.zip")
	var r: Dictionary = ProjectShare.share(zip, true)
	print("share: ", r.message)
	ok = ok and r.error == 0
	var names := _names(zip)
	var top: String = ProjectSettings.globalize_path("res://").trim_suffix("/").get_file()
	ok = ok and (top + "/stuff/player.gd") in names and (top + "/packages/pkg_a/a.gd") in names
	ok = ok and not (top + "/stuff/secret.keystore") in names and not (top + "/.env") in names and not (top + "/addons/dlss_x/d.dll") in names
	var rd := ZIPReader.new()
	rd.open(zip)
	var presets := rd.read_file(top + "/export_presets.cfg").get_string_from_utf8()
	rd.close()
	print(presets)
	ok = ok and "DEADBEEF" not in presets and 'name="Windows"' in presets and 'script_encryption_key=""' in presets
	# The original is untouched.
	ok = ok and "DEADBEEF" in FileAccess.get_file_as_string("res://export_presets.cfg")

	# Bad targets.
	ok = ok and ProjectShare.share(base.path_join("x.txt"), false).error != 0
	ok = ok and ProjectShare.share(ProjectSettings.globalize_path("res://inside.zip"), false).error != 0 and not FileAccess.file_exists("res://inside.zip")

	for p in ["res://stuff", "res://packages", "res://addons/dlss_x", "res://addons/own", "res://.env", "res://.git", "res://export_presets.cfg", "res://packages.json"]:
		OS.execute("rm", ["-rf", ProjectSettings.globalize_path(p)])
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
