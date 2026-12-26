extends SceneTree

# Usage: godot --headless --path <empty project> --script check_scale.gd -- <pack.pck>
# Loads the pack and prints, for every imported texture:
#   CTEX:<source without res:// and .png>:<size the texture reports>:<pixels stored>:<mipmap levels stored>:<bytes of the file>:<unit length ok>
# "unit length ok" is only for normal maps: the share of pixels whose vector has length 1 (+-0.05).
# Prints PACK:ERROR and exits with 1 if the pack cannot be loaded.

func _init() -> void:
	var packs := []
	for a in OS.get_cmdline_user_args():
		packs.append(a)
	for p in packs:
		if not ProjectSettings.load_resource_pack(p):
			print("PACK:ERROR could not load ", p)
			quit(1)
			return
	for source in ["vram_mips", "lossless_mips", "flat_2d", "normal_2d", "small", "keep_me", "force_eighth", "folder/excluded"]:
		var src := "res://%s.png" % source
		var cfg := ConfigFile.new()
		if cfg.load(src + ".import") != OK:
			print("CTEX:", source, ":MISSING")
			continue
		var ctex := ""
		for key in cfg.get_section_keys("remap"):
			if key.begins_with("path"):
				ctex = cfg.get_value("remap", key)
		var f := FileAccess.open(ctex, FileAccess.READ)
		if f == null:
			print("CTEX:", source, ":UNREADABLE")
			continue
		var bytes := f.get_length()
		f.seek(8)
		var ow := f.get_32()
		var oh := f.get_32()
		f.seek(40)
		var w := f.get_16()
		var h := f.get_16()
		var mips := f.get_32()
		var unit := -1.0
		if source == "normal_2d":
			var tex: Texture2D = load(src)
			var img: Image = tex.get_image() if tex else null
			if img and not img.is_empty():
				img.decompress() if img.is_compressed() else null
				var ok := 0
				for y in img.get_height():
					for x in img.get_width():
						var c := img.get_pixel(x, y)
						var v := Vector3(c.r * 2.0 - 1.0, c.g * 2.0 - 1.0, c.b * 2.0 - 1.0)
						if absf(v.length() - 1.0) < 0.05:
							ok += 1
				unit = float(ok) / float(img.get_width() * img.get_height())
		var tex2: Texture2D = load(src)
		var reported := "%dx%d" % [tex2.get_width(), tex2.get_height()] if tex2 else "?"
		print("CTEX:", source, ":", reported, ":", "%dx%d" % [w, h], ":", mips, ":", bytes, ":", unit, ":hdr=", "%dx%d" % [ow, oh])
	quit(0)
