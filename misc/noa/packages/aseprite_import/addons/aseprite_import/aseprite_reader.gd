@tool
class_name AsepriteReader
extends RefCounted
## Reads the public .aseprite / .ase file format (header, frames, layers, cels, tags, palette, slices).
## read() returns a Dictionary: {"error": "" or a message, "width", "height", "frames": [{"duration": ms, "image": Image}],
## "layers": [...], "tags": [{"name", "from", "to", "direction", "repeat"}], "slices": [{"name", "frame", "rect", "pivot", "center"}]}.
## Frames are the flattened pictures of all visible layers (or of all layers with include_hidden_layers) (normal blend mode, layer and cel opacity).

const MAX_SIZE := 16384
const MAX_FRAMES := 4096

const CHUNK_LAYER := 0x2004
const CHUNK_CEL := 0x2005
const CHUNK_TAGS := 0x2018
const CHUNK_PALETTE := 0x2019
const CHUNK_OLD_PALETTE := 0x0004
const CHUNK_SLICE := 0x2022

const DIRECTION_FORWARD := 0
const DIRECTION_REVERSE := 1
const DIRECTION_PING_PONG := 2
const DIRECTION_PING_PONG_REVERSE := 3


static func _fail(message: String) -> Dictionary:
	return {"error": message}


static func _string(buf: StreamPeerBuffer) -> String:
	var n := buf.get_u16()
	if n == 0:
		return ""
	var r := buf.get_data(n)
	return (r[1] as PackedByteArray).get_string_from_utf8()


## Converts the pixel data of a cel to RGBA8 bytes (palette is an Array of Color for indexed files).
static func _to_rgba(data: PackedByteArray, w: int, h: int, depth: int, palette: Array, transparent_index: int, is_background: bool) -> PackedByteArray:
	var out := PackedByteArray()
	out.resize(w * h * 4)
	var count := w * h
	if depth == 32:
		if data.size() < count * 4:
			return PackedByteArray()
		return data.slice(0, count * 4)
	elif depth == 16:
		if data.size() < count * 2:
			return PackedByteArray()
		for i in count:
			var v := data[i * 2]
			out[i * 4] = v
			out[i * 4 + 1] = v
			out[i * 4 + 2] = v
			out[i * 4 + 3] = data[i * 2 + 1]
	elif depth == 8:
		if data.size() < count:
			return PackedByteArray()
		for i in count:
			var idx := data[i]
			if idx == transparent_index and not is_background:
				continue # Stays transparent (all zero).
			if idx < palette.size():
				var c: Color = palette[idx]
				out[i * 4] = int(round(c.r * 255.0))
				out[i * 4 + 1] = int(round(c.g * 255.0))
				out[i * 4 + 2] = int(round(c.b * 255.0))
				out[i * 4 + 3] = int(round(c.a * 255.0))
	else:
		return PackedByteArray()
	return out


static func read(bytes: PackedByteArray, include_hidden_layers := false) -> Dictionary:
	if bytes.size() < 128:
		return _fail("The file is too small to be an Aseprite file.")
	var buf := StreamPeerBuffer.new()
	buf.data_array = bytes
	buf.big_endian = false
	buf.get_u32() # File size.
	if buf.get_u16() != 0xA5E0:
		return _fail("Not an Aseprite file (wrong magic number).")
	var frame_count := buf.get_u16()
	var width := buf.get_u16()
	var height := buf.get_u16()
	var depth := buf.get_u16()
	buf.get_u32() # Flags.
	buf.get_u16() # Speed (deprecated).
	buf.get_u32()
	buf.get_u32()
	var transparent_index := buf.get_u8()
	buf.seek(128)
	if width == 0 or height == 0 or width > MAX_SIZE or height > MAX_SIZE:
		return _fail("The image size is not supported (%d x %d)." % [width, height])
	if frame_count == 0 or frame_count > MAX_FRAMES:
		return _fail("The number of frames is not supported (%d)." % frame_count)
	if depth != 32 and depth != 16 and depth != 8:
		return _fail("The color depth %d is not supported." % depth)

	var layers: Array = [] # {"name", "visible", "type", "level", "opacity", "background", "effective_visible"}
	var visible_by_level: Array = []
	var tags: Array = []
	var slices: Array = []
	var palette: Array = []
	var cels_by_frame: Array = [] # Per frame: {layer_index: cel Dictionary}
	var durations: Array = []

	for f in frame_count:
		var frame_start := buf.get_position()
		if frame_start + 16 > bytes.size():
			return _fail("The file ends inside frame %d." % f)
		var frame_bytes := buf.get_u32()
		if buf.get_u16() != 0xF1FA:
			return _fail("Frame %d has a wrong header." % f)
		var old_chunks := buf.get_u16()
		var duration := buf.get_u16()
		buf.get_data(2)
		var new_chunks := buf.get_u32()
		var chunk_count := new_chunks if new_chunks != 0 else old_chunks
		durations.append(maxi(duration, 1))
		var cels := {}
		var frame_end := frame_start + frame_bytes
		if frame_end > bytes.size() or frame_bytes < 16:
			return _fail("Frame %d has a wrong size." % f)
		for c in chunk_count:
			var chunk_start := buf.get_position()
			if chunk_start + 6 > frame_end:
				return _fail("A chunk of frame %d is cut off." % f)
			var chunk_size := buf.get_u32()
			var chunk_type := buf.get_u16()
			var chunk_end := chunk_start + chunk_size
			if chunk_size < 6 or chunk_end > frame_end:
				return _fail("A chunk of frame %d has a wrong size." % f)
			match chunk_type:
				CHUNK_LAYER:
					var flags := buf.get_u16()
					var ltype := buf.get_u16()
					var level := buf.get_u16()
					buf.get_u16()
					buf.get_u16()
					buf.get_u16() # Blend mode.
					var opacity := buf.get_u8()
					buf.get_data(3)
					var lname := _string(buf)
					var vis: bool = (flags & 1) != 0
					while visible_by_level.size() <= level:
						visible_by_level.append(true)
					var parent_visible: bool = level == 0 or bool(visible_by_level[level - 1])
					visible_by_level[level] = vis and parent_visible
					layers.append({"name": lname, "visible": vis, "type": ltype, "level": level, "opacity": opacity, "background": (flags & 8) != 0, "effective_visible": vis and parent_visible})
				CHUNK_CEL:
					var layer_index := buf.get_u16()
					var x := buf.get_16()
					var y := buf.get_16()
					var opacity := buf.get_u8()
					var cel_type := buf.get_u16()
					var z := buf.get_16()
					buf.get_data(5)
					var cel := {"x": x, "y": y, "opacity": opacity, "z": z, "layer": layer_index, "width": 0, "height": 0, "rgba": PackedByteArray()}
					if layer_index >= layers.size():
						return _fail("A cel refers to a layer that does not exist.")
					if cel_type == 0 or cel_type == 2:
						var cw := buf.get_u16()
						var ch := buf.get_u16()
						if cw > MAX_SIZE or ch > MAX_SIZE:
							return _fail("A cel is too large.")
						var raw: PackedByteArray = buf.get_data(chunk_end - buf.get_position())[1]
						if cel_type == 2:
							var expected := cw * ch * (depth / 8)
							raw = raw.decompress(expected, FileAccess.COMPRESSION_DEFLATE)
							if raw.size() != expected:
								return _fail("A cel could not be unpacked.")
						cel["width"] = cw
						cel["height"] = ch
						cel["rgba"] = _to_rgba(raw, cw, ch, depth, palette, transparent_index, layers[layer_index]["background"])
						if (cel["rgba"] as PackedByteArray).is_empty() and cw * ch > 0:
							return _fail("A cel has too little pixel data.")
					elif cel_type == 1:
						var link := buf.get_u16()
						if link >= f or not (cels_by_frame[link] as Dictionary).has(layer_index):
							return _fail("A linked cel points to a missing cel.")
						var source: Dictionary = cels_by_frame[link][layer_index]
						cel["width"] = source["width"]
						cel["height"] = source["height"]
						cel["rgba"] = source["rgba"]
					# Tilemap cels (type 3) are not supported and left out.
					if cel_type != 3:
						cels[layer_index] = cel
				CHUNK_TAGS:
					var n := buf.get_u16()
					buf.get_data(8)
					for t in n:
						var from_f := buf.get_u16()
						var to_f := buf.get_u16()
						var direction := buf.get_u8()
						var repeat := buf.get_u16()
						buf.get_data(6)
						buf.get_data(4) # Deprecated color and extra byte.
						tags.append({"name": _string(buf), "from": from_f, "to": to_f, "direction": direction, "repeat": repeat})
				CHUNK_PALETTE:
					buf.get_u32()
					var first := buf.get_u32()
					var last := buf.get_u32()
					buf.get_data(8)
					if last >= 65536 or last < first:
						return _fail("The palette is not valid.")
					while palette.size() <= last:
						palette.append(Color(0, 0, 0, 0))
					for i in range(first, last + 1):
						var eflags := buf.get_u16()
						var r := buf.get_u8()
						var g := buf.get_u8()
						var b := buf.get_u8()
						var a := buf.get_u8()
						palette[i] = Color8(r, g, b, a)
						if (eflags & 1) != 0:
							_string(buf)
				CHUNK_OLD_PALETTE:
					# Only used if there is no new palette chunk (the new one replaces entries later).
					var packets := buf.get_u16()
					var index := 0
					for p in packets:
						index += buf.get_u8()
						var cnt := buf.get_u8()
						if cnt == 0:
							cnt = 256
						for i in cnt:
							while palette.size() <= index + i:
								palette.append(Color(0, 0, 0, 0))
							palette[index + i] = Color8(buf.get_u8(), buf.get_u8(), buf.get_u8(), 255)
						index += cnt
				CHUNK_SLICE:
					var key_count := buf.get_u32()
					var sflags := buf.get_u32()
					buf.get_u32()
					var sname := _string(buf)
					if key_count > 100000:
						return _fail("A slice has too many keys.")
					for k in key_count:
						var s := {"name": sname, "frame": buf.get_u32(), "rect": Rect2i(buf.get_32(), buf.get_32(), buf.get_u32(), buf.get_u32()), "pivot": null, "center": null}
						if (sflags & 1) != 0:
							s["center"] = Rect2i(buf.get_32(), buf.get_32(), buf.get_u32(), buf.get_u32())
						if (sflags & 2) != 0:
							s["pivot"] = Vector2i(buf.get_32(), buf.get_32())
						slices.append(s)
				_:
					pass
			buf.seek(chunk_end)
		cels_by_frame.append(cels)
		buf.seek(frame_end)

	# Flatten every frame.
	var frames: Array = []
	for f in frame_count:
		var image := Image.create_empty(width, height, false, Image.FORMAT_RGBA8)
		var order: Array = []
		for li in cels_by_frame[f]:
			order.append(cels_by_frame[f][li])
		order.sort_custom(func(a, b): return (a["layer"] + a["z"]) < (b["layer"] + b["z"]) or ((a["layer"] + a["z"]) == (b["layer"] + b["z"]) and a["z"] < b["z"]))
		for cel in order:
			var layer: Dictionary = layers[cel["layer"]]
			if not (layer["effective_visible"] or include_hidden_layers) or layer["type"] != 0 or cel["width"] == 0 or cel["height"] == 0:
				continue
			var data: PackedByteArray = cel["rgba"]
			var factor := float(layer["opacity"]) / 255.0 * float(cel["opacity"]) / 255.0
			if factor < 0.999:
				data = data.duplicate()
				for i in range(3, data.size(), 4):
					data[i] = int(round(data[i] * factor))
			var cel_image := Image.create_from_data(cel["width"], cel["height"], false, Image.FORMAT_RGBA8, data)
			image.blend_rect(cel_image, Rect2i(0, 0, cel["width"], cel["height"]), Vector2i(cel["x"], cel["y"]))
		frames.append({"duration": durations[f], "image": image})
	return {"error": "", "width": width, "height": height, "frames": frames, "layers": layers, "tags": tags, "slices": slices}
