extends SceneTree
## Makes the picture for the "exported smaller" test of test_queue.gd (a 64 pixel texture, imported as usual; the
## test then changes the size in the imported file's header, as the export option "Lower Texture Resolution" does).
## Run once before test_queue.tscn:
##   godot --headless --path modules/texture_upscale/tests/project --script res://make_fixture.gd
##   godot --headless --path modules/texture_upscale/tests/project --import


func _init() -> void:
	var img := Image.create(64, 64, false, Image.FORMAT_RGBA8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for y in 64:
		for x in 64:
			img.set_pixel(x, y, Color(0.5 + 0.4 * sin(x * 0.07), 0.5 + 0.4 * cos(y * 0.05), 0.4 + 0.2 * sin((x + y) * 0.03) + rng.randf() * 0.04))
	img.save_png("res://small_fixture.png")
	var f := FileAccess.open("res://small_fixture.png.import", FileAccess.WRITE)
	f.store_string("""[remap]

importer="texture"
type="CompressedTexture2D"

[deps]

source_file="res://small_fixture.png"

[params]

compress/mode=0
compress/high_quality=false
compress/lossy_quality=0.7
compress/hdr_compression=1
compress/normal_map=0
compress/channel_pack=0
mipmaps/generate=true
mipmaps/limit=-1
roughness/mode=0
roughness/src_normal=""
process/fix_alpha_border=true
process/premult_alpha=false
process/normal_map_invert_y=false
process/hdr_as_srgb=false
process/hdr_clamp_exposure=false
process/size_limit=0
detect_3d/compress_to=1
""")
	f.close()
	quit()
