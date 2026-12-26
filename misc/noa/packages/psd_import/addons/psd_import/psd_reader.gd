@tool
class_name PsdReader
extends RefCounted
## Reads the public Photoshop (.psd) file format: header, the merged picture and the layer records (name, rectangle, visibility).
## read() returns {"error": "" or a message, "width", "height", "image": Image (RGBA8), "layers": [{"name", "rect": Rect2i, "visible", "opacity"}]}.
## Only the merged picture is decoded, not the pixels of single layers.

const MAX_SIZE := 16384


static func _fail(message: String) -> Dictionary:
	return {"error": message}


static func _packbits(src: PackedByteArray, start: int, count: int, row_bytes: int) -> PackedByteArray:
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


static func read(bytes: PackedByteArray) -> Dictionary:
	if bytes.size() < 26:
		return _fail("The file is too small to be a PSD file.")
	var buf := StreamPeerBuffer.new()
	buf.data_array = bytes
	buf.big_endian = true
	if bytes.slice(0, 4).get_string_from_ascii() != "8BPS":
		return _fail("Not a PSD file (wrong signature).")
	buf.seek(4)
	var version := buf.get_u16()
	if version != 1:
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
	var color_channels := 1 if mode == 1 else 3
	if channels < color_channels or channels > 56:
		return _fail("The number of channels is not valid.")

	# Skip color mode data and image resources.
	for i in 2:
		if buf.get_position() + 4 > bytes.size():
			return _fail("The file is cut off.")
		var skip := buf.get_u32()
		if buf.get_position() + skip > bytes.size():
			return _fail("The file is cut off.")
		buf.seek(buf.get_position() + skip)
	# Layer and mask information.
	if buf.get_position() + 4 > bytes.size():
		return _fail("The file is cut off.")
	var lm_len := buf.get_u32()
	var lm_end := buf.get_position() + lm_len
	if lm_end > bytes.size():
		return _fail("The file is cut off.")
	var layers: Array = []
	if lm_len >= 6:
		var li_len := buf.get_u32()
		var li_end := mini(buf.get_position() + li_len, lm_end)
		if li_len >= 2:
			var count := buf.get_16()
			count = absi(count)
			for l in count:
				if buf.get_position() + 38 > li_end:
					break
				var top := buf.get_32()
				var left := buf.get_32()
				var bottom := buf.get_32()
				var right := buf.get_32()
				var ch := buf.get_u16()
				if ch > 56 or buf.get_position() + ch * 6 + 16 > li_end:
					break
				buf.seek(buf.get_position() + ch * 6)
				buf.get_data(8) # Signature and blend mode key.
				var opacity := buf.get_u8()
				buf.get_u8()
				var flags := buf.get_u8()
				buf.get_u8()
				var extra_len := buf.get_u32()
				var extra_end := buf.get_position() + extra_len
				if extra_end > li_end:
					break
				var name := ""
				if extra_len >= 8:
					for i in 2: # Layer mask data and blending ranges.
						var n := buf.get_u32()
						buf.seek(mini(buf.get_position() + n, extra_end))
					if buf.get_position() < extra_end:
						var nlen := buf.get_u8()
						name = (buf.get_data(mini(nlen, extra_end - buf.get_position()))[1] as PackedByteArray).get_string_from_ascii()
						buf.seek(mini(buf.get_position() + ((4 - (1 + nlen) % 4) % 4), extra_end))
						# Additional blocks: the unicode name ("luni") is the better name.
						while buf.get_position() + 12 <= extra_end:
							var sig := (buf.get_data(4)[1] as PackedByteArray).get_string_from_ascii()
							var key := (buf.get_data(4)[1] as PackedByteArray).get_string_from_ascii()
							var blen := buf.get_u32()
							if (sig != "8BIM" and sig != "8B64") or buf.get_position() + blen > extra_end:
								break
							if key == "luni" and blen >= 4:
								var chars := buf.get_u32()
								var u := PackedByteArray()
								for c in mini(chars, (blen - 4) / 2):
									var hi := buf.get_u8()
									var lo := buf.get_u8()
									u.append(lo)
									u.append(hi)
								name = u.get_string_from_utf16()
								buf.seek(buf.get_position() + (blen - 4 - mini(chars, (blen - 4) / 2) * 2))
							else:
								buf.seek(buf.get_position() + blen)
							if blen % 2 == 1 and buf.get_position() < extra_end:
								buf.seek(buf.get_position() + 1)
				buf.seek(extra_end)
				layers.append({"name": name, "rect": Rect2i(left, top, maxi(right - left, 0), maxi(bottom - top, 0)), "visible": (flags & 2) == 0, "opacity": opacity})
	buf.seek(lm_end)

	# The merged picture.
	if buf.get_position() + 2 > bytes.size():
		return _fail("The file has no merged picture. Save it with Maximize Compatibility.")
	var compression := buf.get_u16()
	var bytes_per := depth / 8
	var row_bytes := width * bytes_per
	var planes: Array = [] # One PackedByteArray of 8-bit values per color/alpha channel.
	var used := mini(channels, color_channels + 1) # Colors and the first extra channel as alpha.
	if compression == 0:
		var need := row_bytes * height * channels
		if buf.get_position() + need > bytes.size():
			return _fail("The merged picture is cut off.")
		var base := buf.get_position()
		for c in used:
			planes.append(bytes.slice(base + c * row_bytes * height, base + (c + 1) * row_bytes * height))
	elif compression == 1:
		var counts_pos := buf.get_position()
		var data_pos := counts_pos + channels * height * 2
		if data_pos > bytes.size():
			return _fail("The merged picture is cut off.")
		var offset := data_pos
		for c in channels:
			var plane := PackedByteArray()
			for y in height:
				var cnt_at := counts_pos + (c * height + y) * 2
				var cnt := (bytes[cnt_at] << 8) | bytes[cnt_at + 1]
				if offset + cnt > bytes.size():
					return _fail("The merged picture is cut off.")
				if c < used:
					var row := _packbits(bytes, offset, cnt, row_bytes)
					if row.is_empty():
						return _fail("A row of the merged picture could not be unpacked.")
					plane.append_array(row)
				offset += cnt
			if c < used:
				planes.append(plane)
	else:
		return _fail("The compression %d of the merged picture is not supported (raw and RLE work)." % compression)

	# 16 bit: keep the high byte (big endian).
	if depth == 16:
		for p in planes.size():
			var src: PackedByteArray = planes[p]
			var dst := PackedByteArray()
			dst.resize(src.size() / 2)
			for i in dst.size():
				dst[i] = src[i * 2]
			planes[p] = dst
	var count_px := width * height
	var out := PackedByteArray()
	out.resize(count_px * 4)
	var has_alpha := planes.size() > color_channels
	for i in count_px:
		var o := i * 4
		if mode == 1:
			var g: int = planes[0][i]
			out[o] = g
			out[o + 1] = g
			out[o + 2] = g
		else:
			out[o] = planes[0][i]
			out[o + 1] = planes[1][i]
			out[o + 2] = planes[2][i]
		out[o + 3] = planes[color_channels][i] if has_alpha else 255
	return {"error": "", "width": width, "height": height, "image": Image.create_from_data(width, height, false, Image.FORMAT_RGBA8, out), "layers": layers}
