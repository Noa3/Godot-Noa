extends Node2D

var failures := 0

func check(name: String, ok: bool, detail := "") -> void:
	print("%s: %s %s" % [name, "OK" if ok else "FAIL", detail])
	if not ok:
		failures += 1

func _ready() -> void:
	# Grid sheet: 4 x 2 cells of 32 px, two cells left empty.
	var img := Image.create(128, 64, false, Image.FORMAT_RGBA8)
	for cell in [0, 1, 3, 4, 5, 6]:
		var cx: int = (cell % 4) * 32
		var cy: int = (cell / 4) * 32
		img.fill_rect(Rect2i(cx + 6, cy + 4, 20, 24), Color.RED)
	var sheet := SpriteSheet.new()
	sheet.texture = ImageTexture.create_from_image(img)
	var n := sheet.slice_grid(Vector2i(32, 32))
	check("grid slices without empty cells", n == 6 and sheet.get_slice_count() == 6, str(n))
	check("grid slice rect", sheet.get_slice(2).rect == Rect2i(96, 0, 32, 32), str(sheet.get_slice(2).rect))
	n = sheet.slice_grid(Vector2i(32, 32), Vector2i.ZERO, Vector2i.ZERO, false)
	check("grid slices with empty cells", n == 8, str(n))

	# Automatic: two close parts (merge), one far blob, one tiny speck (ignored).
	var a := Image.create(200, 100, false, Image.FORMAT_RGBA8)
	a.fill_rect(Rect2i(10, 10, 30, 40), Color.GREEN)
	a.fill_rect(Rect2i(44, 20, 12, 12), Color.GREEN)      # 4 px away from the first part
	a.fill_rect(Rect2i(120, 10, 40, 60), Color.BLUE)
	a.fill_rect(Rect2i(90, 90, 2, 2), Color.WHITE)         # speck
	var s2 := SpriteSheet.new()
	s2.texture = ImageTexture.create_from_image(a)
	n = s2.slice_automatic(0.05, 4, 0)
	check("auto slices without merge (speck ignored)", n == 3, str(n))
	n = s2.slice_automatic(0.05, 4, 6)
	check("auto slices with merge distance", n == 2, str(n))
	check("auto slice reading order", s2.get_slice(0).rect == Rect2i(10, 10, 46, 40) and s2.get_slice(1).rect == Rect2i(120, 10, 40, 60), str(s2.get_slice(0).rect) + " " + str(s2.get_slice(1).rect))
	check("slice names", s2.get_slice(0).slice_name == "sprite_0" and s2.find_slice("sprite_1") != null)

	# Pivot, border, sprite and nine patch.
	var sl: SpriteSlice = s2.get_slice(1)
	sl.pivot = Vector2(0.5, 1.0)
	sl.border = Vector4i(4, 5, 6, 7)
	var spr := s2.create_sprite("sprite_1")
	check("sprite offset puts pivot at origin", spr.offset == Vector2(-20, -60) and not spr.centered, str(spr.offset))
	check("sprite texture is a slice", spr.texture is AtlasTexture and spr.texture.region == Rect2(120, 10, 40, 60))
	var np := s2.create_nine_patch("sprite_1")
	check("nine patch margins", np.patch_margin_left == 4 and np.patch_margin_top == 5 and np.patch_margin_right == 6 and np.patch_margin_bottom == 7)
	check("nine patch size and position", np.size == Vector2(40, 60) and np.position == Vector2(-20, -60), str(np.size) + str(np.position))

	# Outline.
	s2.generate_outline(1)
	var ol := sl.outline
	check("outline made", ol.size() >= 4, str(ol.size()))
	var bounds := Rect2(ol[0], Vector2.ZERO)
	for p in ol:
		bounds = bounds.expand(p)
	check("outline follows the shape (local coordinates)", bounds.size.x >= 38 and bounds.size.y >= 58 and bounds.position.x >= -1 and bounds.position.x <= 2 and bounds.position.y >= -1 and bounds.position.y <= 2, str(bounds))

	# Save and load as a resource.
	var path := "user://sheet_test.tres"
	check("save", ResourceSaver.save(s2, path) == OK)
	var loaded: SpriteSheet = load(path)
	check("reload keeps slices", loaded != null and loaded.get_slice_count() == 2 and loaded.get_slice(1).pivot == Vector2(0.5, 1.0) and loaded.get_slice(1).border == Vector4i(4, 5, 6, 7))
	print("RESULT ", "PASS" if failures == 0 else "FAIL")
	get_tree().quit()
