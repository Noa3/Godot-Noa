extends SceneTree
## Checks of the Aseprite importer without a window (builds small .aseprite files in memory):
##   godot --headless --path misc/noa/packages/aseprite_import -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1.

const Reader := preload("res://addons/aseprite_import/aseprite_reader.gd")
const Importer := preload("res://addons/aseprite_import/aseprite_import_plugin.gd")

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _string(b: StreamPeerBuffer, s: String) -> void:
	var u := s.to_utf8_buffer()
	b.put_u16(u.size())
	b.put_data(u)


func _chunk(type: int, body: PackedByteArray) -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.put_u32(body.size() + 6)
	b.put_u16(type)
	b.put_data(body)
	return b.data_array


func _layer(name: String, flags: int, opacity: int, level := 0, layer_type := 0) -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.put_u16(flags)
	b.put_u16(layer_type)
	b.put_u16(level)
	b.put_u16(0)
	b.put_u16(0)
	b.put_u16(0)
	b.put_u8(opacity)
	b.put_data(PackedByteArray([0, 0, 0]))
	_string(b, name)
	return _chunk(0x2004, b.data_array)


func _cel(layer: int, x: int, y: int, opacity: int, cel_type: int, w: int, h: int, pixels: PackedByteArray, link := 0) -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.put_u16(layer)
	b.put_16(x)
	b.put_16(y)
	b.put_u8(opacity)
	b.put_u16(cel_type)
	b.put_16(0)
	b.put_data(PackedByteArray([0, 0, 0, 0, 0]))
	if cel_type == 1:
		b.put_u16(link)
	else:
		b.put_u16(w)
		b.put_u16(h)
		b.put_data(pixels.compress(FileAccess.COMPRESSION_DEFLATE) if cel_type == 2 else pixels)
	return _chunk(0x2005, b.data_array)


func _tags(list: Array) -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.put_u16(list.size())
	b.put_data(PackedByteArray([0, 0, 0, 0, 0, 0, 0, 0]))
	for t in list:
		b.put_u16(t[1])
		b.put_u16(t[2])
		b.put_u8(t[3])
		b.put_u16(t[4])
		b.put_data(PackedByteArray([0, 0, 0, 0, 0, 0]))
		b.put_data(PackedByteArray([0, 0, 0, 0]))
		_string(b, t[0])
	return _chunk(0x2018, b.data_array)


func _slice() -> PackedByteArray:
	var b := StreamPeerBuffer.new()
	b.put_u32(1)
	b.put_u32(3) # Nine patch and pivot.
	b.put_u32(0)
	_string(b, "icon")
	b.put_u32(0)
	b.put_32(1)
	b.put_32(0)
	b.put_u32(2)
	b.put_u32(2)
	b.put_32(1)
	b.put_32(1)
	b.put_u32(1)
	b.put_u32(1)
	b.put_32(1)
	b.put_32(1)
	return _chunk(0x2022, b.data_array)


func _frame(duration: int, chunks: Array) -> PackedByteArray:
	var body := PackedByteArray()
	for c in chunks:
		body.append_array(c)
	var b := StreamPeerBuffer.new()
	b.put_u32(body.size() + 16)
	b.put_u16(0xF1FA)
	b.put_u16(chunks.size())
	b.put_u16(duration)
	b.put_data(PackedByteArray([0, 0]))
	b.put_u32(chunks.size())
	b.put_data(body)
	return b.data_array


func _file(w: int, h: int, depth: int, frames: Array) -> PackedByteArray:
	var body := PackedByteArray()
	for f in frames:
		body.append_array(f)
	var b := StreamPeerBuffer.new()
	b.put_u32(128 + body.size())
	b.put_u16(0xA5E0)
	b.put_u16(frames.size())
	b.put_u16(w)
	b.put_u16(h)
	b.put_u16(depth)
	b.put_u32(1)
	b.put_u16(100)
	b.put_u32(0)
	b.put_u32(0)
	b.put_u8(0)
	var pad := PackedByteArray()
	pad.resize(128 - b.get_position())
	b.put_data(pad)
	b.put_data(body)
	return b.data_array


func _fill(w: int, h: int, c: Color) -> PackedByteArray:
	var p := PackedByteArray()
	for i in w * h:
		p.append_array(PackedByteArray([int(c.r * 255), int(c.g * 255), int(c.b * 255), int(c.a * 255)]))
	return p


func _init() -> void:
	var red := Color(1, 0, 0, 1)
	var green := Color(0, 1, 0, 1)
	var blue := Color(0, 0, 1, 1)
	var data := _file(4, 2, 32, [
		_frame(100, [
			_layer("Base", 1, 255), _layer("Hidden", 0, 255), _layer("Half", 1, 128),
			_cel(0, 0, 0, 255, 0, 4, 2, _fill(4, 2, red)),
			_cel(1, 0, 0, 255, 2, 4, 2, _fill(4, 2, green)),
			_cel(2, 1, 0, 255, 2, 2, 1, _fill(2, 1, blue)),
			_tags([["walk", 0, 1, 0, 0], ["back", 0, 2, 2, 0], ["once", 1, 2, 1, 1]]),
			_slice(),
		]),
		_frame(200, [_cel(0, 0, 0, 255, 1, 0, 0, PackedByteArray(), 0)]),
		_frame(300, [_cel(0, 0, 0, 255, 2, 4, 2, _fill(4, 2, green))]),
	])
	var parsed := Reader.read(data)
	check(parsed["error"] == "", "parse error: " + String(parsed["error"]))
	if parsed["error"] != "":
		_finish()
		return
	check(parsed["width"] == 4 and parsed["height"] == 2 and parsed["frames"].size() == 3, "size and frame count")
	check(parsed["layers"].size() == 3 and not parsed["layers"][1]["visible"], "layers")
	var f0: Image = parsed["frames"][0]["image"]
	check(f0.get_pixel(0, 0).is_equal_approx(red), "frame 0: base layer is red, the hidden green layer is not drawn")
	var mix := f0.get_pixel(1, 0)
	check(absf(mix.r - 0.5) < 0.02 and absf(mix.b - 0.5) < 0.02 and mix.a > 0.99, "frame 0: half opaque blue over red")
	var f1: Image = parsed["frames"][1]["image"]
	check(f1.get_pixel(1, 0).is_equal_approx(red) and f1.get_pixel(3, 1).is_equal_approx(red), "frame 1: linked cel shows the base layer only")
	check((parsed["frames"][2]["image"] as Image).get_pixel(2, 1).is_equal_approx(green), "frame 2: own cel")
	check(parsed["frames"][0]["duration"] == 100 and parsed["frames"][1]["duration"] == 200 and parsed["frames"][2]["duration"] == 300, "durations")
	check(parsed["tags"].size() == 3 and parsed["tags"][1]["name"] == "back" and parsed["tags"][1]["direction"] == 2, "tags")
	check(parsed["slices"].size() == 1 and parsed["slices"][0]["rect"] == Rect2i(1, 0, 2, 2), "slice")

	var with_hidden := Reader.read(data, true)
	check((with_hidden["frames"][0]["image"] as Image).get_pixel(0, 0).is_equal_approx(red) == false, "include_hidden_layers draws the hidden layer (green over red)")

	check(Importer.frame_order(0, 2, 0) == [0, 1, 2], "order forward")
	check(Importer.frame_order(1, 2, 1) == [2, 1], "order reverse")
	check(Importer.frame_order(0, 2, 2) == [0, 1, 2, 1], "order ping-pong")
	check(Importer.frame_order(0, 2, 3) == [2, 1, 0, 1], "order ping-pong reverse")
	check(Importer.frame_order(0, 0, 2) == [0], "order one frame")
	check(Importer.frame_order(2, 1, 0).is_empty(), "order empty")

	var sf: SpriteFrames = Importer.build_sprite_frames(parsed)
	check(sf.has_animation("walk") and sf.has_animation("back") and sf.has_animation("once") and not sf.has_animation("default"), "animations from tags")
	check(sf.get_animation_loop("walk") and not sf.get_animation_loop("once"), "loop from repeat")
	check(sf.get_frame_count("back") == 4 and sf.get_frame_count("once") == 2, "frames per animation")
	check(is_equal_approx(sf.get_frame_duration("walk", 0) / sf.get_animation_speed("walk"), 0.1), "frame time of the first frame is 0.1 s")
	check(is_equal_approx(sf.get_frame_duration("walk", 1) / sf.get_animation_speed("walk"), 0.2), "frame time of the second frame is 0.2 s")
	var tex := sf.get_frame_texture("walk", 0) as AtlasTexture
	check(tex != null and tex.region.size == Vector2(4, 2), "atlas region")
	var slices: Array = sf.get_meta("aseprite_slices")
	check(slices.size() == 1 and slices[0]["pivot"] == Vector2(0.5, 0.5) and slices[0]["border"] == Vector4i(1, 1, 0, 0), "slice pivot and border")

	# Without tags there is one animation "default" with all frames.
	var plain := Reader.read(_file(2, 1, 32, [_frame(50, [_layer("L", 1, 255), _cel(0, 0, 0, 255, 0, 2, 1, _fill(2, 1, red))])]))
	var sf2: SpriteFrames = Importer.build_sprite_frames(plain)
	check(sf2.has_animation("default") and sf2.get_frame_count("default") == 1, "default animation")

	# Indexed colors with a palette; index 0 is transparent.
	var pal := StreamPeerBuffer.new()
	pal.put_u32(2)
	pal.put_u32(0)
	pal.put_u32(1)
	pal.put_data(PackedByteArray([0, 0, 0, 0, 0, 0, 0, 0]))
	for c in [[0, 0, 0, 0], [10, 20, 30, 255]]:
		pal.put_u16(0)
		pal.put_data(PackedByteArray(c))
	var indexed := Reader.read(_file(2, 1, 8, [_frame(50, [_chunk(0x2019, pal.data_array), _layer("L", 1, 255), _cel(0, 0, 0, 255, 0, 2, 1, PackedByteArray([1, 0]))])]))
	check(indexed["error"] == "", "indexed parse: " + String(indexed["error"]))
	if indexed["error"] == "":
		var ip: Image = indexed["frames"][0]["image"]
		check(ip.get_pixel(0, 0) == Color8(10, 20, 30, 255) and ip.get_pixel(1, 0).a == 0.0, "indexed colors and transparent index")

	# Bad input gives an error, never a crash.
	check(Reader.read(PackedByteArray()).error != "", "empty file")
	var bad := data.duplicate()
	bad[4] = 0
	check(Reader.read(bad).error != "", "wrong magic")
	check(Reader.read(data.slice(0, 200)).error != "", "cut off file")
	var huge := data.duplicate()
	huge.encode_u16(8, 60000)
	check(Reader.read(huge).error != "", "huge image size")
	var zero_frames := data.duplicate()
	zero_frames.encode_u16(6, 0)
	check(Reader.read(zero_frames).error != "", "no frames")
	var bad_layer := Reader.read(_file(2, 1, 32, [_frame(50, [_cel(5, 0, 0, 255, 0, 2, 1, _fill(2, 1, red))])]))
	check(bad_layer["error"] != "", "cel with a missing layer")
	_finish()


func _finish() -> void:
	print("RESULT: ", "PASS" if failures == 0 else "FAIL")
	quit(1 if failures else 0)
