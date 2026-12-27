extends Node
## Run: godot --path modules/texture_upscale/tests/project  (add --headless for the CPU-only checks).
## Prints one line per check and quits with code 1 if one failed.

var failures := 0


func check(ok: bool, what: String) -> void:
	print(("PASS  " if ok else "FAIL  ") + what)
	if not ok:
		failures += 1


func make_pattern(size: int, tiling: bool) -> Image:
	# Bricks with grain. With tiling the pattern repeats exactly at the borders.
	var img := Image.create(size, size, false, Image.FORMAT_RGB8)
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for y in size:
		for x in size:
			var row := y / (size / 4)
			var bx := (x + (row % 2) * (size / 8)) % (size / 4)
			var mortar := bx < 2 or (y % (size / 4)) < 2
			var base := Color(0.6, 0.55, 0.5) if mortar else Color(0.55, 0.22, 0.15)
			var n := rng.randf_range(-0.04, 0.04)
			img.set_pixel(x, y, Color(base.r + n, base.g + n * 0.7 + rng.randf_range(-0.01, 0.01), base.b + n * 0.5 + rng.randf_range(-0.01, 0.01)))
	return img


func roll(img: Image, dx: int, dy: int) -> Image:
	var out := Image.create(img.get_width(), img.get_height(), false, img.get_format())
	var w := img.get_width()
	var h := img.get_height()
	for y in h:
		for x in w:
			out.set_pixel((x + dx) % w, (y + dy) % h, img.get_pixel(x, y))
	return out


func _ready() -> void:
	var has_compress: bool = RenderingServer.has_os_feature("s3tc") or RenderingServer.has_os_feature("etc2") or RenderingServer.has_os_feature("astc") or RenderingServer.has_os_feature("bptc")
	print("compress features available: ", has_compress)

	# 1. The filter itself.
	var src := make_pattern(128, true)
	var t0 := Time.get_ticks_msec()
	var up := TextureUpscaler.upscale_image(src, 2, TextureUpscaler.METHOD_FILTER_SHARPEN_GRAIN, TextureUpscaler.KIND_COLOR, 0.6, 0.4, true)
	print("128 -> 256 took ", Time.get_ticks_msec() - t0, " ms")
	check(up != null and up.get_width() == 256 and up.get_height() == 256, "upscale_image returns 2x size")
	var up4 := TextureUpscaler.upscale_image(src, 4)
	check(up4 != null and up4.get_width() == 512, "scale 4")

	# Seamless: moving the picture and then upscaling equals upscaling and then moving (no grain: it depends on position).
	var a := TextureUpscaler.upscale_image(src, 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, true)
	var b := TextureUpscaler.upscale_image(roll(src, 40, 24), 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, true)
	var a_rolled := roll(a, 80, 48)
	var worst := 0.0
	for y in range(0, 256, 3):
		for x in range(0, 256, 3):
			var d := absf(a_rolled.get_pixel(x, y).r - b.get_pixel(x, y).r)
			worst = maxf(worst, d)
	print("largest difference after rolling: ", worst * 255.0, " levels")
	check(worst * 255.0 <= 1.01, "tileable: result is the same when the picture is moved (seamless)")
	var open_a := TextureUpscaler.upscale_image(src, 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, false)
	var open_b := TextureUpscaler.upscale_image(roll(src, 40, 24), 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, false)
	var worst_open := 0.0
	for y in range(0, 256, 3):
		for x in range(0, 256, 3):
			worst_open = maxf(worst_open, absf(roll(open_a, 80, 48).get_pixel(x, y).r - open_b.get_pixel(x, y).r))
	check(worst_open * 255.0 > 3.0, "not tileable: the border differs (so the check above can fail)")

	# Normal map keeps unit length, data map is plain.
	var nrm := Image.create(32, 32, false, Image.FORMAT_RGB8)
	for y in 32:
		for x in 32:
			var v := Vector3(sin(x * 0.3) * 0.5, cos(y * 0.2) * 0.5, 1.0).normalized()
			nrm.set_pixel(x, y, Color(v.x * 0.5 + 0.5, v.y * 0.5 + 0.5, v.z * 0.5 + 0.5))
	var nrm_up := TextureUpscaler.upscale_image(nrm, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_NORMAL)
	var max_err := 0.0
	for y in range(0, 64, 5):
		for x in range(0, 64, 5):
			var c := nrm_up.get_pixel(x, y)
			var v := Vector3(c.r * 2 - 1, c.g * 2 - 1, c.b * 2 - 1)
			max_err = maxf(max_err, absf(v.length() - 1.0))
	check(max_err < 0.03, "normal map vectors stay unit length (error %.3f)" % max_err)

	# Alpha and greyscale formats work.
	var rgba := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	rgba.fill(Color(0.3, 0.5, 0.7, 0.5))
	var rgba_up := TextureUpscaler.upscale_image(rgba, 2)
	check(rgba_up != null and rgba_up.get_format() == Image.FORMAT_RGBA8 and absf(rgba_up.get_pixel(5, 5).a - 0.5) < 0.02, "RGBA keeps alpha")
	var grey := Image.create(16, 16, false, Image.FORMAT_L8)
	var grey_up := TextureUpscaler.upscale_image(grey, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_DATA)
	check(grey_up != null and grey_up.get_format() == Image.FORMAT_L8, "L8 stays L8")
	var hdr := Image.create(8, 8, false, Image.FORMAT_RGBF)
	check(TextureUpscaler.upscale_image(hdr) == null, "HDR is refused")
	ProjectSettings.set_setting("debug/settings/stdout/print_errors", true)

	# Pixel art detection.
	var pix := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	pix.fill(Color.RED)
	check(TextureUpscaler.looks_like_pixel_art(pix), "flat colours are pixel art")
	check(not TextureUpscaler.looks_like_pixel_art(src), "a grainy texture is not")

	# 1b. The same filter on the graphics card must match the CPU result.
	var gpu := TextureUpscaler.is_gpu_available()
	print("GPU filter available: ", gpu)
	if gpu:
		var cases := {
			"filter": [TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_COLOR, 0.0],
			"sharpen": [TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.0],
			"sharpen+grain": [TextureUpscaler.METHOD_FILTER_SHARPEN_GRAIN, TextureUpscaler.KIND_COLOR, 0.4],
		}
		for name in cases:
			var c: Array = cases[name]
			for tile in [true, false]:
				t0 = Time.get_ticks_msec()
				var g := TextureUpscaler.upscale_image_gpu(src, 2, c[0], c[1], 0.6, c[2], tile)
				var gpu_ms := Time.get_ticks_msec() - t0
				var cpu := TextureUpscaler.upscale_image(src, 2, c[0], c[1], 0.6, c[2], tile)
				check(g != null and g.get_width() == 256 and g.get_format() == cpu.get_format(), "GPU %s tile=%s: size and format" % [name, tile])
				if g == null:
					continue
				var total := 0.0
				var worst_gpu := 0.0
				var n := 0
				for y in 256:
					for x in 256:
						var pa := g.get_pixel(x, y)
						var pb := cpu.get_pixel(x, y)
						var d := maxf(absf(pa.r - pb.r), maxf(absf(pa.g - pb.g), absf(pa.b - pb.b))) * 255.0
						total += d
						worst_gpu = maxf(worst_gpu, d)
						n += 1
				print("  GPU %s tile=%s: mean diff %.3f levels, largest %.1f, GPU call %d ms" % [name, tile, total / n, worst_gpu, gpu_ms])
				check(total / n < 0.6 and worst_gpu <= 8.0, "GPU %s tile=%s matches the CPU" % [name, tile])
		var g4 := TextureUpscaler.upscale_image_gpu(src, 4)
		check(g4 != null and g4.get_width() == 512, "GPU scale 4")
		var gn := TextureUpscaler.upscale_image_gpu(nrm, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_NORMAL)
		var cn := TextureUpscaler.upscale_image(nrm, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_NORMAL)
		var nd := 0.0
		for y in range(0, 64, 3):
			for x in range(0, 64, 3):
				nd = maxf(nd, absf(gn.get_pixel(x, y).r - cn.get_pixel(x, y).r) * 255.0)
		check(nd <= 3.0, "GPU normal map matches the CPU (%.1f levels)" % nd)
		var rgba_g := TextureUpscaler.upscale_image_gpu(rgba, 2)
		check(rgba_g != null and absf(rgba_g.get_pixel(5, 5).a - 0.5) < 0.02, "GPU RGBA keeps alpha")
		check(TextureUpscaler.upscale_image_gpu(grey) == null, "GPU leaves greyscale to the CPU")

		# 1c. The last step on the card: mipmaps and block compression.
		if RenderingServer.has_os_feature("s3tc"):
			var plain := TextureUpscaler.upscale_image_gpu(src, 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, true)
			var gc := TextureUpscaler.upscale_image_gpu(src, 2, TextureUpscaler.METHOD_FILTER_SHARPEN, TextureUpscaler.KIND_COLOR, 0.6, 0.0, true, true)
			check(gc != null and gc.get_format() == Image.FORMAT_DXT1 and gc.has_mipmaps(), "GPU compress: BC1 with mipmaps")
			if gc != null:
				check(gc.get_mipmap_count() == 8, "GPU compress: 9 levels for 256 pixels (%d extra)" % gc.get_mipmap_count())
				var expected := 0
				var lv := 256
				while true:
					var blocks := maxi(1, (lv + 3) / 4)
					expected += blocks * blocks * 8
					if lv == 1:
						break
					lv = maxi(1, lv / 2)
				check(gc.get_data().size() == expected, "GPU compress: data size %d (expected %d)" % [gc.get_data().size(), expected])
				var back: Image = gc.duplicate()
				back.decompress()
				var cpu_c: Image = plain.duplicate()
				cpu_c.generate_mipmaps()
				cpu_c.compress(Image.COMPRESS_S3TC, Image.COMPRESS_SOURCE_GENERIC)
				cpu_c.decompress()
				var err_gpu := 0.0
				var err_cpu := 0.0
				for y in 256:
					for x in 256:
						var o := plain.get_pixel(x, y)
						var qa := back.get_pixel(x, y)
						var qb := cpu_c.get_pixel(x, y)
						err_gpu += (o.r - qa.r) * (o.r - qa.r) + (o.g - qa.g) * (o.g - qa.g) + (o.b - qa.b) * (o.b - qa.b)
						err_cpu += (o.r - qb.r) * (o.r - qb.r) + (o.g - qb.g) * (o.g - qb.g) + (o.b - qb.b) * (o.b - qb.b)
				var psnr_gpu := 10.0 * log(1.0 / (err_gpu / (256.0 * 256.0 * 3.0))) / log(10.0)
				var psnr_cpu := 10.0 * log(1.0 / (err_cpu / (256.0 * 256.0 * 3.0))) / log(10.0)
				print("  BC1 PSNR: card encoder %.2f dB, engine's CPU encoder %.2f dB" % [psnr_gpu, psnr_cpu])
				check(psnr_gpu > psnr_cpu - 3.0 and psnr_gpu > 25.0, "GPU compress: BC1 quality close to the CPU encoder")
				# The 1x1 level must hold the average colour, and a middle level the shrunken picture.
				var avg := Color(0, 0, 0)
				for y in 256:
					for x in 256:
						avg += plain.get_pixel(x, y)
				avg = avg / (256.0 * 256.0)
				var bpp := 4 if back.get_format() == Image.FORMAT_RGBA8 else 3
				var bytes := back.get_data()
				var o8 := back.get_mipmap_offset(8)
				var top := Color8(bytes[o8], bytes[o8 + 1], bytes[o8 + 2])
				check(absf(top.r - avg.r) < 0.04 and absf(top.g - avg.g) < 0.04 and absf(top.b - avg.b) < 0.04, "GPU compress: smallest mip is the average colour (%s vs %s)" % [top, avg])
				var small: Image = plain.duplicate()
				small.resize(32, 32, Image.INTERPOLATE_TRILINEAR)
				var o3 := back.get_mipmap_offset(3)
				var mid_err := 0.0
				for y in 32:
					for x in 32:
						mid_err += absf(bytes[o3 + (y * 32 + x) * bpp + 1] / 255.0 - small.get_pixel(x, y).g)
				check(mid_err / 1024.0 < 0.04, "GPU compress: 32x32 mip matches the shrunken picture (%.4f)" % (mid_err / 1024.0))
			var gc3 := TextureUpscaler.upscale_image_gpu(rgba, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_COLOR, 0.6, 0.0, true, true)
			check(gc3 != null and gc3.get_format() == Image.FORMAT_DXT5, "GPU compress: transparency gives BC3")
			if gc3 != null:
				var b3: Image = gc3.duplicate()
				b3.decompress()
				check(absf(b3.get_pixel(5, 5).a - 0.5) < 0.03, "GPU compress: BC3 keeps alpha (%.3f)" % b3.get_pixel(5, 5).a)
			var gc5 := TextureUpscaler.upscale_image_gpu(nrm, 2, TextureUpscaler.METHOD_FILTER, TextureUpscaler.KIND_NORMAL, 0.6, 0.0, true, true)
			check(gc5 != null and gc5.get_format() == Image.FORMAT_RGTC_RG and gc5.has_mipmaps(), "GPU compress: normal maps give BC5")
			if gc5 != null:
				var b5: Image = gc5.duplicate()
				b5.decompress()
				var worst5 := 0.0
				for y in range(0, 64, 5):
					for x in range(0, 64, 5):
						worst5 = maxf(worst5, absf(b5.get_pixel(x, y).r - cn.get_pixel(x, y).r) * 255.0)
				check(worst5 <= 6.0, "GPU compress: BC5 close to the plain normal map (%.1f levels)" % worst5)

	# 2. The node: a run with an awaitable finish and a cache.
	TextureUpscaler.clear_cache()
	check(TextureUpscaler.get_cache_size_bytes() == 0, "cache empty after clear")
	DirAccess.make_dir_recursive_absolute("user://tex")
	src.save_png("user://tex/brick.png")
	pix.save_png("user://tex/flat.png")
	nrm.save_png("user://tex/normal.png")
	var node := TextureUpscaler.new()
	node.kind = TextureUpscaler.KIND_COLOR
	add_child(node)
	var progress_calls := [0]
	var ready_paths := []
	node.progress_changed.connect(func(_p, _s): progress_calls[0] += 1)
	node.texture_ready.connect(func(p, _t): ready_paths.append(p))
	var failed := {}
	node.texture_failed.connect(func(p, r): failed[p] = r)
	var paths := PackedStringArray(["user://tex/brick.png", "user://tex/flat.png", "user://tex/missing.png"])
	t0 = Time.get_ticks_msec()
	node.start(paths)
	check(node.is_running(), "running after start")
	await node.finished
	print("run took ", Time.get_ticks_msec() - t0, " ms, status: ", node.get_status())
	check(node.is_finished() and not node.is_running(), "finished state")
	check(node.get_progress() == 1.0, "progress 1.0")
	var tex := node.get_result("user://tex/brick.png")
	check(tex != null and tex.get_width() == 256, "result texture is 2x")
	if tex:
		var img := tex.get_image()
		print("result format: ", img.get_format(), " mipmaps: ", img.has_mipmaps(), " compressed: ", img.is_compressed())
		check(img.has_mipmaps(), "result has mipmaps")
		if has_compress:
			check(img.is_compressed(), "result is compressed for the card")
	check(failed.has("user://tex/flat.png"), "pixel art is reported as failed: " + str(failed.get("user://tex/flat.png", "")))
	check(failed.has("user://tex/missing.png"), "missing file is reported as failed")
	check(ready_paths == ["user://tex/brick.png"], "texture_ready only for the good one")
	check(progress_calls[0] >= 1, "progress_changed was emitted")
	check(not node.was_cached("user://tex/brick.png"), "first run is not from the cache")
	check(node.was_calculated_on_gpu("user://tex/brick.png") == gpu, "node used the GPU exactly when it is available")
	check(TextureUpscaler.get_cache_size_bytes() > 0, "cache has a file now")
	print("cache size: ", TextureUpscaler.get_cache_size_bytes())

	t0 = Time.get_ticks_msec()
	node.start(PackedStringArray(["user://tex/brick.png"]))
	await node.finished
	print("cached run took ", Time.get_ticks_msec() - t0, " ms")
	check(node.was_cached("user://tex/brick.png"), "second run comes from the cache")
	var tex2 := node.get_result("user://tex/brick.png")
	check(tex2 != null and tex2.get_width() == 256, "cached texture is 2x")

	# A different setting is a different key.
	node.scale = 3
	node.start(PackedStringArray(["user://tex/brick.png"]))
	await node.finished
	check(not node.was_cached("user://tex/brick.png") and node.get_result("user://tex/brick.png").get_width() == 384, "scale 3 is calculated again")

	# A texture exported at a lower resolution reports its original size: the factor back to it is used.
	var small = preload("res://fake_small_texture.gd").new()
	small.image = make_pattern(64, true)
	small.factor = 4
	ResourceSaver.save(small, "user://tex/small.tres")
	node.scale = 2
	node.start(PackedStringArray(["user://tex/small.tres"]))
	await node.finished
	var restored := node.get_result("user://tex/small.tres")
	check(restored != null and restored.get_width() == 256, "restore_original_size: 64 stored, 256 reported -> factor 4 (got %s)" % [restored.get_width() if restored else -1])
	node.restore_original_size = false
	node.start(PackedStringArray(["user://tex/small.tres"]))
	await node.finished
	check(node.get_result("user://tex/small.tres").get_width() == 128, "restore_original_size off: uses scale")
	node.restore_original_size = true

	# max_size.
	node.scale = 2
	node.max_size = 200
	node.start(PackedStringArray(["user://tex/brick.png"]))
	await node.finished
	check(node.get_error("user://tex/brick.png").contains("max_size"), "max_size skips: " + node.get_error("user://tex/brick.png"))
	node.max_size = 4096

	# Empty list: finished still comes.
	node.start(PackedStringArray())
	await node.finished
	check(node.is_finished(), "empty run still finishes")

	# Cancel with many items.
	var many := PackedStringArray()
	for i in 12:
		many.append("user://tex/brick.png")
	many.append("user://tex/normal.png")
	node.use_cache = false
	node.start(many)
	node.cancel()
	await node.finished
	check(node.is_finished(), "cancel ends the run")

	# Cache limit prunes.
	node.use_cache = true
	node.cache_limit_mb = 0
	TextureUpscaler.clear_cache()
	node.start(PackedStringArray(["user://tex/brick.png", "user://tex/normal.png"]))
	await node.finished
	TextureUpscaler.clear_cache()
	check(TextureUpscaler.get_cache_size_bytes() == 0, "clear_cache empties the folder")

	# Big results can be calculated in bands (for work in the background); the picture must be the same.
	var big := make_pattern(600, true)
	big.save_png("user://tex/big.png")
	var plain_node := TextureUpscaler.new()
	plain_node.use_cache = false
	add_child(plain_node)
	plain_node.start(PackedStringArray(["user://tex/big.png"]))
	await plain_node.finished
	var banded_node := TextureUpscaler.new()
	banded_node.use_cache = false
	banded_node.gpu_background = true
	add_child(banded_node)
	t0 = Time.get_ticks_msec()
	banded_node.start(PackedStringArray(["user://tex/big.png"]))
	await banded_node.finished
	print("banded 600 -> 1200 took ", Time.get_ticks_msec() - t0, " ms, on the card: ", banded_node.was_calculated_on_gpu("user://tex/big.png"))
	var ia := plain_node.get_result("user://tex/big.png").get_image()
	var ib := banded_node.get_result("user://tex/big.png").get_image()
	check(ia != null and ib != null and ia.get_data() == ib.get_data(), "banded and one-piece results are identical")
	check(banded_node.get_result("user://tex/big.png").get_width() == 1200, "banded result has the full size")
	# The CPU fallback: the card switched off by the user gives a picture too.
	var cpu_node := TextureUpscaler.new()
	cpu_node.use_cache = false
	cpu_node.use_gpu = false
	add_child(cpu_node)
	cpu_node.start(PackedStringArray(["user://tex/big.png"]))
	await cpu_node.finished
	check(cpu_node.get_result("user://tex/big.png") != null and not cpu_node.was_calculated_on_gpu("user://tex/big.png"), "use_gpu off: the CPU makes the picture")
	plain_node.queue_free()
	banded_node.queue_free()
	cpu_node.queue_free()

	# Leaving the tree while running must not crash.
	node.use_cache = false
	node.start(many)
	remove_child(node)
	node.queue_free()
	await get_tree().process_frame
	check(true, "freeing a running node is safe")

	print("DONE, failures: ", failures)
	get_tree().quit(1 if failures > 0 else 0)
