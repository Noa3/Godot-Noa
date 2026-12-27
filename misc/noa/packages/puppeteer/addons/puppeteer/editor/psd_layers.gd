@tool
class_name PuppeteerPsd
extends RefCounted
## Reads the layers of a Photoshop (.psd) file: name, group path, rectangle, visibility, opacity, stable layer id and the
## pixels of every layer. Written from the public description of the PSD format, no Adobe code.
##
## The header and layer record parsing follows the reader of the optional package psd_import (PR 418), which only reads
## the merged picture and the layer names; this one also decodes the pixels of each layer, resolves layer groups and
## reads the layer ids. Unify both after PR 418 is merged.
##
## read() returns {"error": "" or a message, "width", "height", "layers": [...], "warnings": [...]}.
## Every layer is a Dictionary: {name, path ("Head/Eyes/Eye L"), id (Photoshop layer id, -1 if the file has none), rect: Rect2i,
## visible, opacity (0..1), is_group, image (RGBA8 Image of the rect size, null for groups and empty layers), order}
## in the order of the file from the bottom layer to the top layer; "path" tells the group it is in.

const MAX_SIZE := 16384


static func read(bytes: PackedByteArray, require_complete := false) -> Dictionary:
	var warnings: PackedStringArray = []
	if bytes.size() < 26:
		return _fail("The file is too small to be a PSD file.")
	if bytes.slice(0, 4).get_string_from_ascii() != "8BPS":
		return _fail("Not a PSD file (wrong signature).")
	var buf := StreamPeerBuffer.new()
	buf.data_array = bytes
	buf.big_endian = true
	buf.seek(4)
	if buf.get_u16() != 1:
		return _fail("Only PSD files are supported, not the large format (PSB).")
	buf.seek(12)
	var channels := buf.get_u16()
	var height := buf.get_u32()
	var width := buf.get_u32()
	var depth := buf.get_u16()
	var mode := buf.get_u16()
	if width == 0 or height == 0 or width > MAX_SIZE or height > MAX_SIZE:
		return _fail("The image size is not supported (%d x %d)." % [width, height])
	if depth != 8 and depth != 16:
		return _fail("The bit depth %d is not supported (8 and 16 bit work)." % depth)
	if mode != 1 and mode != 3:
		return _fail("The color mode %d is not supported (grayscale and RGB work)." % mode)
	if channels < 1 or channels > 56:
		return _fail("The number of channels is not valid.")
	for i in 2: # color mode data, image resources
		if buf.get_position() + 4 > bytes.size():
			return _fail("The file is cut off.")
		var skip := buf.get_u32()
		if buf.get_position() + skip > bytes.size():
			return _fail("The file is cut off.")
		buf.seek(buf.get_position() + skip)
	if buf.get_position() + 4 > bytes.size():
		return _fail("The file is cut off.")
	var lm_len := buf.get_u32()
	var lm_end := buf.get_position() + lm_len
	if lm_end > bytes.size():
		return _fail("The file is cut off.")
	var records: Array = []
	if lm_len >= 6:
		var li_len := buf.get_u32()
		var li_end := mini(buf.get_position() + li_len, lm_end)
		if li_len >= 2:
			var count := absi(buf.get_16())
			for l in count:
				var rec := _read_record(buf, li_end)
				if rec.is_empty():
					return _fail("A layer record is cut off or not valid.")
				records.append(rec)
			# Channel image data, layer after layer, channel after channel.
			for rec: Dictionary in records:
				var rect: Rect2i = rec["rect"]
				var planes := {}
				for ch: Dictionary in rec["channels"]:
					var start := buf.get_position()
					var end: int = start + ch["length"]
					if end > bytes.size():
						return _fail("The pixel data of layer \"%s\" is cut off." % rec["name"])
					if ch["id"] >= -1 and rect.size.x > 0 and rect.size.y > 0:
						var plane := _decode_channel(bytes, start, end, rect.size.x, rect.size.y, depth, warnings, rec["name"])
						if not plane.is_empty():
							planes[ch["id"]] = plane
					buf.seek(end)
				rec["planes"] = planes
	if require_complete:
		var problem := _check_merged_image(bytes, lm_end, width, height, channels, depth)
		if problem != "":
			return _fail(problem)
	var layers := _build_layers(records, mode, warnings)
	return {"error": "", "width": width, "height": height, "layers": layers, "warnings": warnings}


## The merged picture comes after the layers. Layers do not need it, but a file whose end is missing is one a painting program
## is still writing, which is what the Studio's watcher wants to know.
static func _check_merged_image(bytes: PackedByteArray, start: int, width: int, height: int, channels: int, depth: int) -> String:
	if start + 2 > bytes.size():
		return "The file is cut off (the merged picture is missing)."
	var comp := (bytes[start] << 8) | bytes[start + 1]
	var rest := bytes.size() - (start + 2)
	if comp == 0:
		if rest < width * height * channels * (depth / 8):
			return "The file is cut off (the merged picture is incomplete)."
	elif comp == 1:
		var table := channels * height * 2
		if rest < table:
			return "The file is cut off (the merged picture is incomplete)."
		var total := 0
		for i in channels * height:
			total += (bytes[start + 2 + i * 2] << 8) | bytes[start + 3 + i * 2]
		if rest < table + total:
			return "The file is cut off (the merged picture is incomplete)."
	elif rest <= 0:
		return "The file is cut off (the merged picture is missing)."
	return ""


static func _fail(message: String) -> Dictionary:
	return {"error": message, "layers": [], "warnings": PackedStringArray()}


static func _read_record(buf: StreamPeerBuffer, li_end: int) -> Dictionary:
	if buf.get_position() + 34 > li_end:
		return {}
	var top := buf.get_32()
	var left := buf.get_32()
	var bottom := buf.get_32()
	var right := buf.get_32()
	var ch_count := buf.get_u16()
	if ch_count > 56 or buf.get_position() + ch_count * 6 + 16 > li_end:
		return {}
	var channels: Array = []
	for c in ch_count:
		var id := buf.get_16()
		var length := buf.get_u32()
		channels.append({"id": id, "length": length})
	buf.get_data(8) # '8BIM' and the blend mode key
	var opacity := buf.get_u8()
	buf.get_u8() # clipping
	var flags := buf.get_u8()
	buf.get_u8() # filler
	var extra_len := buf.get_u32()
	var extra_end := buf.get_position() + extra_len
	if extra_end > li_end:
		return {}
	var name := ""
	var unicode_name := ""
	var layer_id := -1
	var section := 0
	if extra_len >= 8:
		for i in 2: # layer mask data, blending ranges
			var n := buf.get_u32()
			buf.seek(mini(buf.get_position() + n, extra_end))
		if buf.get_position() < extra_end:
			var nlen := buf.get_u8()
			name = (buf.get_data(mini(nlen, extra_end - buf.get_position()))[1] as PackedByteArray).get_string_from_utf8()
			buf.seek(mini(buf.get_position() + ((4 - (1 + nlen) % 4) % 4), extra_end))
			while buf.get_position() + 12 <= extra_end:
				var sig := (buf.get_data(4)[1] as PackedByteArray).get_string_from_ascii()
				var key := (buf.get_data(4)[1] as PackedByteArray).get_string_from_ascii()
				var blen := buf.get_u32()
				if (sig != "8BIM" and sig != "8B64") or buf.get_position() + blen > extra_end:
					break
				var block_end := buf.get_position() + blen
				if key == "luni" and blen >= 4:
					var chars := buf.get_u32()
					var u := PackedByteArray()
					for c in mini(chars, (blen - 4) / 2):
						var hi := buf.get_u8()
						var lo := buf.get_u8()
						u.append(lo)
						u.append(hi)
					unicode_name = u.get_string_from_utf16()
				elif key == "lyid" and blen >= 4:
					layer_id = buf.get_u32()
				elif key == "lsct" and blen >= 4:
					section = buf.get_u32()
				buf.seek(block_end)
				if blen % 2 == 1 and buf.get_position() < extra_end:
					buf.seek(buf.get_position() + 1)
	buf.seek(extra_end)
	return {
		"name": unicode_name if not unicode_name.is_empty() else name,
		"rect": Rect2i(left, top, maxi(right - left, 0), maxi(bottom - top, 0)),
		"channels": channels, "opacity": opacity / 255.0, "visible": (flags & 2) == 0, "id": layer_id, "section": section,
	}


static func _decode_channel(bytes: PackedByteArray, start: int, end: int, w: int, h: int, depth: int, warnings: PackedStringArray, layer_name: String) -> PackedByteArray:
	if end - start < 2:
		return PackedByteArray()
	var compression := (bytes[start] << 8) | bytes[start + 1]
	var bpp := depth / 8
	var row_bytes := w * bpp
	var pos := start + 2
	var plane := PackedByteArray()
	if compression == 0:
		if pos + row_bytes * h > end:
			warnings.append("Layer \"%s\": raw pixel data is shorter than the layer." % layer_name)
			return PackedByteArray()
		plane = bytes.slice(pos, pos + row_bytes * h)
	elif compression == 1:
		var data_pos := pos + h * 2
		if data_pos > end:
			warnings.append("Layer \"%s\": the row table is cut off." % layer_name)
			return PackedByteArray()
		var offset := data_pos
		for y in h:
			var cnt := (bytes[pos + y * 2] << 8) | bytes[pos + y * 2 + 1]
			if offset + cnt > end:
				warnings.append("Layer \"%s\": a pixel row is cut off." % layer_name)
				return PackedByteArray()
			var row := _unpack_bits(bytes, offset, cnt, row_bytes)
			if row.is_empty():
				warnings.append("Layer \"%s\": a pixel row could not be unpacked." % layer_name)
				return PackedByteArray()
			plane.append_array(row)
			offset += cnt
	else:
		warnings.append("Layer \"%s\": the compression %d is not supported (raw and RLE work); the layer is left out. In Photoshop, save without ZIP compression." % [layer_name, compression])
		return PackedByteArray()
	if depth == 16: # keep the high byte (big endian)
		var reduced := PackedByteArray()
		reduced.resize(plane.size() / 2)
		for i in reduced.size():
			reduced[i] = plane[i * 2]
		plane = reduced
	return plane


static func _unpack_bits(src: PackedByteArray, start: int, count: int, row_bytes: int) -> PackedByteArray:
	var out := PackedByteArray()
	var pos := start
	var end := start + count
	while pos < end and out.size() < row_bytes:
		var n := src[pos]
		pos += 1
		if n < 128:
			var len := n + 1
			if pos + len > end:
				return PackedByteArray()
			out.append_array(src.slice(pos, pos + len))
			pos += len
		elif n > 128:
			var len := 257 - n
			if pos >= end:
				return PackedByteArray()
			var run := PackedByteArray()
			run.resize(len)
			run.fill(src[pos])
			out.append_array(run)
			pos += 1
	if out.size() < row_bytes:
		return PackedByteArray()
	return out.slice(0, row_bytes)


## Turns the records (bottom to top) into the layer list with group paths and RGBA images.
static func _build_layers(records: Array, mode: int, warnings: PackedStringArray) -> Array:
	var layers: Array = []
	var stack: Array = [] # names of the open groups, innermost last; a divider opens one, its folder record closes it
	# The file lists a group's members first, then the folder record. A divider ("</Layer group>") comes before the members.
	# Walking from the TOP of the file down gives the folder (named) first, then members, then the divider.
	var order := records.size()
	var tmp: Array = []
	for i in range(records.size() - 1, -1, -1):
		var rec: Dictionary = records[i]
		var section: int = rec["section"]
		if section == 3: # bounding divider: the group ends here (seen from the top)
			if not stack.is_empty():
				stack.pop_back()
			continue
		var path_names: Array = stack.duplicate()
		var path := "/".join(PackedStringArray(path_names + [rec["name"]]))
		var is_group := section == 1 or section == 2
		var layer := {
			"name": rec["name"], "path": path, "group_path": "/".join(PackedStringArray(path_names)), "id": rec["id"], "rect": rec["rect"],
			"visible": rec["visible"], "opacity": rec["opacity"], "is_group": is_group, "image": null, "order": i,
		}
		if not is_group:
			layer["image"] = _make_image(rec, mode, warnings)
		tmp.append(layer)
		if is_group:
			stack.append(rec["name"])
	# tmp is top to bottom; make it bottom to top (the drawing order)
	for i in range(tmp.size() - 1, -1, -1):
		layers.append(tmp[i])
	# A hidden group hides everything inside it.
	for layer: Dictionary in layers:
		if layer["is_group"] and not layer["visible"]:
			for other: Dictionary in layers:
				if not other["is_group"] and String(other["path"]).begins_with(String(layer["path"]) + "/"):
					other["visible"] = false
	return layers


static func _make_image(rec: Dictionary, mode: int, warnings: PackedStringArray) -> Image:
	var rect: Rect2i = rec["rect"]
	var planes: Dictionary = rec["planes"]
	if rect.size.x <= 0 or rect.size.y <= 0 or planes.is_empty():
		return null
	var count := rect.size.x * rect.size.y
	var r: PackedByteArray = planes.get(0, PackedByteArray())
	var g: PackedByteArray = planes.get(1, r) if mode == 3 else r
	var b: PackedByteArray = planes.get(2, r) if mode == 3 else r
	var a: PackedByteArray = planes.get(-1, PackedByteArray())
	if r.size() != count or g.size() != count or b.size() != count:
		warnings.append("Layer \"%s\" has no complete color channels; it is left out." % rec["name"])
		return null
	var has_alpha := a.size() == count
	var out := PackedByteArray()
	out.resize(count * 4)
	for i in count:
		var o := i * 4
		out[o] = r[i]
		out[o + 1] = g[i]
		out[o + 2] = b[i]
		out[o + 3] = a[i] if has_alpha else 255
	return Image.create_from_data(rect.size.x, rect.size.y, false, Image.FORMAT_RGBA8, out)
