extends RefCounted
class_name PsdTestWriter
## A minimal PSD writer for tests (8 bit RGB, layers with alpha, groups, ids, unicode names). Writes only what the tests draw themselves.

static func ellipse(w: int, h: int, color: Color) -> Image:
	var img := Image.create(w, h, false, Image.FORMAT_RGBA8)
	img.fill(Color(0, 0, 0, 0))
	for y in h:
		for x in w:
			var q := Vector2((x + 0.5) / w * 2.0 - 1.0, (y + 0.5) / h * 2.0 - 1.0)
			if q.length() <= 1.0:
				img.set_pixel(x, y, color)
	return img


static func u16(v: int) -> PackedByteArray:
	return PackedByteArray([(v >> 8) & 255, v & 255])


static func u32(v: int) -> PackedByteArray:
	return PackedByteArray([(v >> 24) & 255, (v >> 16) & 255, (v >> 8) & 255, v & 255])


static func packbits(row: PackedByteArray) -> PackedByteArray:
	var out := PackedByteArray()
	var i := 0
	while i < row.size():
		var n := mini(128, row.size() - i)
		out.append(n - 1)
		out.append_array(row.slice(i, i + n))
		i += n
	return out


## layer: {name, rect: Rect2i, image: Image or null, id, visible, section (0 layer, 1 folder, 3 divider), rle}
static func write_psd(width: int, height: int, layers: Array) -> PackedByteArray:
	var out := PackedByteArray()
	out.append_array("8BPS".to_ascii_buffer())
	out.append_array(u16(1))
	out.append_array(PackedByteArray([0, 0, 0, 0, 0, 0]))
	out.append_array(u16(3))
	out.append_array(u32(height))
	out.append_array(u32(width))
	out.append_array(u16(8))
	out.append_array(u16(3))
	out.append_array(u32(0))
	out.append_array(u32(0))
	var records := PackedByteArray()
	var data := PackedByteArray()
	for l: Dictionary in layers:
		var rect: Rect2i = l["rect"]
		var img: Image = l["image"]
		var chans := PackedByteArray()
		var planes: Array = []
		var ids := [0, 1, 2, -1]
		for ci in 4:
			var comp := 0
			var body := PackedByteArray()
			if img != null:
				var plane := PackedByteArray()
				var raw := img.get_data()
				for i in rect.size.x * rect.size.y:
					plane.append(raw[i * 4 + [0, 1, 2, 3][ci]])
				if l.get("rle", false):
					comp = 1
					var counts := PackedByteArray()
					var rows := PackedByteArray()
					for y in rect.size.y:
						var packed := packbits(plane.slice(y * rect.size.x, (y + 1) * rect.size.x))
						counts.append_array(u16(packed.size()))
						rows.append_array(packed)
					body = counts + rows
				else:
					body = plane
			planes.append(u16(comp) + body)
			chans.append_array(u16(ids[ci] & 0xFFFF))
			chans.append_array(u32(planes[ci].size()))
		var rec := PackedByteArray()
		rec.append_array(u32(rect.position.y))
		rec.append_array(u32(rect.position.x))
		rec.append_array(u32(rect.end.y))
		rec.append_array(u32(rect.end.x))
		rec.append_array(u16(4))
		rec.append_array(chans)
		rec.append_array("8BIMnorm".to_ascii_buffer())
		rec.append(255)
		rec.append(0)
		rec.append(0 if l.get("visible", true) else 2)
		rec.append(0)
		var extra := PackedByteArray()
		extra.append_array(u32(0))
		extra.append_array(u32(0))
		var nm := String(l["name"]).to_ascii_buffer() if String(l["name"]).is_valid_ascii_identifier() or true else PackedByteArray()
		var pascal := PackedByteArray([mini(nm.size(), 255)]) + nm
		while pascal.size() % 4 != 0:
			pascal.append(0)
		extra.append_array(pascal)
		# unicode name
		var uni := PackedByteArray()
		var s: String = l["name"]
		uni.append_array(u32(s.length()))
		for ch in s:
			uni.append_array(u16(ch.unicode_at(0)))
		if uni.size() % 2 == 1:
			uni.append(0)
		extra.append_array("8BIMluni".to_ascii_buffer() + u32(uni.size()) + uni)
		if int(l.get("id", -1)) >= 0:
			extra.append_array("8BIMlyid".to_ascii_buffer() + u32(4) + u32(int(l["id"])))
		if int(l.get("section", 0)) != 0:
			extra.append_array("8BIMlsct".to_ascii_buffer() + u32(4) + u32(int(l["section"])))
		rec.append_array(u32(extra.size()))
		rec.append_array(extra)
		records.append_array(rec)
		for p: PackedByteArray in planes:
			data.append_array(p)
	var layer_info := u16(layers.size()) + records + data
	if layer_info.size() % 2 == 1:
		layer_info.append(0)
	var section := u32(layer_info.size()) + layer_info + u32(0)
	out.append_array(u32(section.size()))
	out.append_array(section)
	# merged picture: raw, 3 channels
	out.append_array(u16(0))
	var merged := PackedByteArray()
	merged.resize(width * height * 3)
	merged.fill(128)
	out.append_array(merged)
	return out


static func hero_layers(face_x := 60, eye_size := 24, with_body := true, face_name := "Face", face_id := 11) -> Array:
	var layers: Array = []
	if with_body:
		layers.append({"name": "Body", "rect": Rect2i(40, 120, 120, 120), "image": ellipse(120, 120, Color.RED), "id": 10, "rle": true})
	layers.append({"name": "</Layer group>", "rect": Rect2i(), "image": null, "section": 3, "id": 20})
	layers.append({"name": face_name, "rect": Rect2i(face_x, 20, 100, 100), "image": ellipse(100, 100, Color("f7e9c9")), "id": face_id})
	layers.append({"name": "Eye L", "rect": Rect2i(80, 50, eye_size, eye_size), "image": ellipse(eye_size, eye_size, Color.BLUE), "id": 12, "rle": true})
	layers.append({"name": "Hidden guide", "rect": Rect2i(0, 0, 50, 50), "image": ellipse(50, 50, Color.GREEN), "id": 13, "visible": false})
	layers.append({"name": "Head", "rect": Rect2i(), "image": null, "section": 1, "id": 21})
	return layers
