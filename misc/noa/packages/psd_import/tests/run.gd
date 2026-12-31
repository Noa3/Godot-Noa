extends SceneTree
## Checks of the PSD importer without a window (builds small .psd files in memory):
##   godot --headless --path misc/noa/packages/psd_import -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

const Reader := preload("res://addons/psd_import/psd_reader.gd")
const Importer := preload("res://addons/psd_import/psd_import_plugin.gd")

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _pascal(b: StreamPeerBuffer, s: String) -> void:
	var u := s.to_ascii_buffer()
	b.put_u8(u.size())
	b.put_data(u)
	var pad := (4 - (1 + u.size()) % 4) % 4
	for i in pad:
		b.put_u8(0)


func _layer_record(name: String, rect: Rect2i, hidden: bool, unicode_name := "") -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.big_endian = true
	b.put_32(rect.position.y)
	b.put_32(rect.position.x)
	b.put_32(rect.end.y)
	b.put_32(rect.end.x)
	b.put_u16(0) # No channels (the pixels of layers are not read).
	b.put_data("8BIM".to_ascii_buffer())
	b.put_data("norm".to_ascii_buffer())
	b.put_u8(255)
	b.put_u8(0)
	b.put_u8(2 if hidden else 0)
	b.put_u8(0)
	var extra := StreamPeerBuffer.new()
	extra.big_endian = true
	extra.put_u32(0) # Layer mask.
	extra.put_u32(0) # Blending ranges.
	_pascal(extra, name)
	if unicode_name != "":
		var u := PackedByteArray()
		for ch in unicode_name:
			u.append(ch.unicode_at(0) >> 8)
			u.append(ch.unicode_at(0) & 255)
		extra.put_data("8BIM".to_ascii_buffer())
		extra.put_data("luni".to_ascii_buffer())
		extra.put_u32(4 + u.size())
		extra.put_u32(unicode_name.length())
		extra.put_data(u)
	b.put_u32(extra.get_size())
	b.put_data(extra.data_array)
	return b.data_array


func _psd(w: int, h: int, mode: int, channels: int, planes: Array, rle: bool, layers: Array, depth := 8) -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.big_endian = true
	b.put_data("8BPS".to_ascii_buffer())
	b.put_u16(1)
	b.put_data(PackedByteArray([0, 0, 0, 0, 0, 0]))
	b.put_u16(channels)
	b.put_u32(h)
	b.put_u32(w)
	b.put_u16(depth)
	b.put_u16(mode)
	b.put_u32(0) # Color mode data.
	b.put_u32(0) # Image resources.
	var li := StreamPeerBuffer.new()
	li.big_endian = true
	li.put_16(layers.size())
	for l in layers:
		li.put_data(l)
	var li_bytes := li.data_array
	if li_bytes.size() % 2 == 1:
		li_bytes.append(0)
	var lm := StreamPeerBuffer.new()
	lm.big_endian = true
	if layers.is_empty():
		b.put_u32(0)
	else:
		lm.put_u32(li_bytes.size())
		lm.put_data(li_bytes)
		lm.put_u32(0) # Global layer mask info.
		b.put_u32(lm.get_size())
		b.put_data(lm.data_array)
	if not rle:
		b.put_u16(0)
		for p in planes:
			b.put_data(p)
	else:
		b.put_u16(1)
		var rows := PackedByteArray()
		var counts := StreamPeerBuffer.new()
		counts.big_endian = true
		var row_bytes := w * (depth / 8)
		for p in planes:
			for y in h:
				var row: PackedByteArray = p.slice(y * row_bytes, (y + 1) * row_bytes)
				var enc := PackedByteArray()
				var i := 0
				while i < row.size():
					# A run if the next byte repeats, else literals up to 3 bytes (keeps the test small and tests both paths).
					if i + 1 < row.size() and row[i] == row[i + 1]:
						var n := 1
						while i + n < row.size() and row[i + n] == row[i] and n < 128:
							n += 1
						enc.append(257 - n)
						enc.append(row[i])
						i += n
					else:
						var n := 1
						while i + n < row.size() and n < 3 and row[i + n] != row[i + n - 1]:
							n += 1
						enc.append(n - 1)
						enc.append_array(row.slice(i, i + n))
						i += n
				counts.put_u16(enc.size())
				rows.append_array(enc)
		b.put_data(counts.data_array)
		b.put_data(rows)
	return b.data_array


func _plane(w: int, h: int, f: Callable) -> PackedByteArray:
	var p := PackedByteArray()
	for y in h:
		for x in w:
			p.append(f.call(x, y))
	return p


func _init() -> void:
	var w := 6
	var h := 2
	var red := _plane(w, h, func(x, y): return 255 if x < 3 else 10)
	var green := _plane(w, h, func(x, y): return 20 + y)
	var blue := _plane(w, h, func(x, y): return 30)
	var alpha := _plane(w, h, func(x, y): return 255 if x != 5 else 0)
	var layers := [
		_layer_record("Background", Rect2i(0, 0, 6, 2), false),
		_layer_record("old name", Rect2i(1, 0, 2, 2), false, "Hero Ü"),
		_layer_record("Hidden", Rect2i(4, 0, 2, 1), true),
		_layer_record("Empty", Rect2i(0, 0, 0, 0), false),
	]
	for rle in [false, true]:
		var label := "RLE" if rle else "raw"
		var parsed := Reader.read(_psd(w, h, 3, 4, [red, green, blue, alpha], rle, layers))
		check(parsed["error"] == "", label + " parse: " + String(parsed["error"]))
		if parsed["error"] != "":
			continue
		var img: Image = parsed["image"]
		check(img.get_size() == Vector2i(w, h), label + " size")
		check(img.get_pixel(0, 0) == Color8(255, 20, 30, 255), label + " pixel 0,0")
		check(img.get_pixel(4, 1) == Color8(10, 21, 30, 255), label + " pixel 4,1")
		check(img.get_pixel(5, 0).a == 0.0, label + " alpha channel")
		check(parsed["layers"].size() == 4, label + " layer count")
		check(parsed["layers"][0]["name"] == "Background" and parsed["layers"][0]["rect"] == Rect2i(0, 0, 6, 2), label + " layer rect")
		check(parsed["layers"][1]["name"] == "Hero Ü", label + " unicode layer name")
		check(not parsed["layers"][2]["visible"], label + " hidden layer")

	# Grayscale without layers, and RGB without alpha.
	var gray := Reader.read(_psd(w, h, 1, 1, [red], true, []))
	check(gray["error"] == "" and (gray["image"] as Image).get_pixel(0, 0) == Color8(255, 255, 255, 255) and (gray["image"] as Image).get_pixel(4, 0) == Color8(10, 10, 10, 255), "grayscale")
	var rgb := Reader.read(_psd(w, h, 3, 3, [red, green, blue], false, []))
	check(rgb["error"] == "" and (rgb["image"] as Image).get_pixel(5, 0).a == 1.0, "RGB without alpha is opaque")
	# 16 bit keeps the high byte.
	var p16 := PackedByteArray()
	for i in w * h:
		p16.append(200)
		p16.append(7)
	var d16 := Reader.read(_psd(w, h, 1, 1, [p16], false, [], 16))
	check(d16["error"] == "" and (d16["image"] as Image).get_pixel(1, 1) == Color8(200, 200, 200, 255), "16 bit")

	# The texture and its layer slices.
	var parsed2 := Reader.read(_psd(w, h, 3, 4, [red, green, blue, alpha], true, layers))
	var tex := Importer.build_texture(parsed2)
	var list: Array = tex.get_meta("psd_layers")
	check(list.size() == 2 and list[0]["name"] == "Background" and list[1]["name"] == "Hero Ü", "slices: hidden and empty layers are left out")
	check(Importer.build_texture(parsed2, true).get_meta("psd_layers").size() == 3, "include_hidden_layers")

	# Bad input gives an error, never a crash.
	check(Reader.read(PackedByteArray()).error != "", "empty file")
	var data := _psd(w, h, 3, 4, [red, green, blue, alpha], true, layers)
	var bad := data.duplicate()
	bad[0] = 0
	check(Reader.read(bad).error != "", "wrong signature")
	check(Reader.read(data.slice(0, 60)).error != "", "cut off in the layers")
	check(Reader.read(data.slice(0, data.size() - 5)).error != "", "cut off in the picture")
	var psb := data.duplicate()
	psb[5] = 2
	check(Reader.read(psb).error != "", "PSB is refused")
	var cmyk := _psd(w, h, 4, 4, [red, green, blue, alpha], false, [])
	check(Reader.read(cmyk).error != "", "CMYK is refused")
	var huge := data.duplicate()
	huge.encode_u32(14, 1000000)
	check(Reader.read(huge).error != "", "huge image")
	var zip := _psd(w, h, 3, 3, [red, green, blue], false, [])
	zip[zip.size() - 3 * w * h - 1] = 2
	check(Reader.read(zip).error != "", "zip compression is refused")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(1 if failures else 0)
