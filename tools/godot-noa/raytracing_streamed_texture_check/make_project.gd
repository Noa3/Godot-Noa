# Writes the test project: 6 solid-colour 512x512 PNGs imported as streamed textures. Called by run.sh.
extends SceneTree

const COLORS := [Color(1, 0, 0), Color(0, 1, 0), Color(0, 0, 1), Color(1, 1, 0), Color(0, 1, 1), Color(1, 0, 1)]

func _initialize() -> void:
	DirAccess.make_dir_recursive_absolute("res://tex")
	for i in COLORS.size():
		var im := Image.create(512, 512, false, Image.FORMAT_RGBA8)
		im.fill(COLORS[i])
		im.save_png("res://tex/c%d.png" % i)
		var f := FileAccess.open("res://tex/c%d.png.import" % i, FileAccess.WRITE)
		f.store_string("""[remap]

importer="streamed_texture_2d"
type="StreamedTexture2D"

[deps]

source_file="res://tex/c%d.png"

[params]

compress/high_quality=false
compress/hdr_compression=1
compress/normal_map=0
compress/channel_pack=0
roughness/mode=0
roughness/src_normal=""
streaming/min_lod_override=0
streaming/max_lod_override=0
""" % i)
		f.close()
	quit()
