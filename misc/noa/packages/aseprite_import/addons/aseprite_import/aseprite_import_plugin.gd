@tool
extends EditorImportPlugin
## Imports .aseprite / .ase files as SpriteFrames.

const Reader := preload("aseprite_reader.gd")


func _get_importer_name() -> String:
	return "godot_noa.aseprite"


func _get_visible_name() -> String:
	return "Aseprite (SpriteFrames)"


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["aseprite", "ase"])


func _get_save_extension() -> String:
	return "res"


func _get_resource_type() -> String:
	return "SpriteFrames"


func _get_priority() -> float:
	return 1.0


func _get_import_order() -> int:
	return 0


func _get_preset_count() -> int:
	return 1


func _get_preset_name(_preset: int) -> String:
	return "Default"


func _get_import_options(_path: String, _preset: int) -> Array[Dictionary]:
	return [
		{"name": "include_hidden_layers", "default_value": false},
	]


func _get_option_visibility(_path: String, _option: StringName, _options: Dictionary) -> bool:
	return true


func _import(source_file: String, save_path: String, options: Dictionary, _platform_variants: Array[String], _gen_files: Array[String]) -> Error:
	var bytes := FileAccess.get_file_as_bytes(source_file)
	var parsed := Reader.read(bytes, bool(options.get("include_hidden_layers", false)))
	if parsed["error"] != "":
		push_error("%s: %s" % [source_file, parsed["error"]])
		return ERR_FILE_CORRUPT
	var frames := build_sprite_frames(parsed)
	return ResourceSaver.save(frames, "%s.%s" % [save_path, _get_save_extension()])


## The frame order of an animation for a tag: forward, reverse or ping-pong (the end frames are not repeated).
static func frame_order(from_frame: int, to_frame: int, direction: int) -> Array[int]:
	var order: Array[int] = []
	if to_frame < from_frame:
		return order
	match direction:
		Reader.DIRECTION_REVERSE:
			for i in range(to_frame, from_frame - 1, -1):
				order.append(i)
		Reader.DIRECTION_PING_PONG, Reader.DIRECTION_PING_PONG_REVERSE:
			var forward: Array[int] = []
			for i in range(from_frame, to_frame + 1):
				forward.append(i)
			if direction == Reader.DIRECTION_PING_PONG_REVERSE:
				forward.reverse()
			order.append_array(forward)
			for i in range(forward.size() - 2, 0, -1):
				order.append(forward[i])
		_:
			for i in range(from_frame, to_frame + 1):
				order.append(i)
	return order


## Builds a SpriteFrames from the result of AsepriteReader.read(): one atlas texture, one animation per tag
## ("default" with all frames if the file has no tags), slices in the metadata "aseprite_slices" (and a
## SpriteSheet in "sprite_sheet" when that class exists in the editor).
static func build_sprite_frames(parsed: Dictionary) -> SpriteFrames:
	var width: int = parsed["width"]
	var height: int = parsed["height"]
	var frames: Array = parsed["frames"]
	var count := frames.size()
	var columns := int(ceil(sqrt(float(count))))
	var rows := int(ceil(float(count) / columns))
	var atlas := Image.create_empty(width * columns, height * rows, false, Image.FORMAT_RGBA8)
	for i in count:
		var image: Image = frames[i]["image"]
		atlas.blit_rect(image, Rect2i(0, 0, width, height), Vector2i((i % columns) * width, (i / columns) * height))
	var texture := ImageTexture.create_from_image(atlas)

	var sprite_frames := SpriteFrames.new()
	sprite_frames.remove_animation("default")
	# SpriteFrames times a frame as duration / animation speed seconds, so speed 1000 makes the duration the time in milliseconds.
	var tags: Array = parsed["tags"]
	if tags.is_empty():
		tags = [{"name": "default", "from": 0, "to": count - 1, "direction": Reader.DIRECTION_FORWARD, "repeat": 0}]
	for tag in tags:
		var name := String(tag["name"])
		if name.is_empty() or sprite_frames.has_animation(name):
			name = "%s_%d" % [name if not name.is_empty() else "tag", sprite_frames.get_animation_names().size()]
		sprite_frames.add_animation(name)
		sprite_frames.set_animation_speed(name, 1000.0)
		# Aseprite: repeat 0 means forever; a tag that repeats a fixed number of times does not loop.
		sprite_frames.set_animation_loop(name, int(tag["repeat"]) == 0)
		for index in frame_order(int(tag["from"]), mini(int(tag["to"]), count - 1), int(tag["direction"])):
			var atlas_texture := AtlasTexture.new()
			atlas_texture.atlas = texture
			atlas_texture.region = Rect2((index % columns) * width, (index / columns) * height, width, height)
			sprite_frames.add_frame(name, atlas_texture, float(frames[index]["duration"]))

	var slice_info: Array = []
	for s in parsed["slices"]:
		if int(s["frame"]) != 0:
			continue # The first key is enough for a static slice.
		var rect: Rect2i = s["rect"]
		var entry := {"name": s["name"], "rect": rect, "pivot": Vector2(0.5, 0.5), "border": Vector4i()}
		if s["pivot"] != null:
			var p: Vector2i = s["pivot"]
			entry["pivot"] = Vector2(float(p.x) / maxf(rect.size.x, 1.0), float(p.y) / maxf(rect.size.y, 1.0))
		if s["center"] != null:
			var c: Rect2i = s["center"]
			entry["border"] = Vector4i(c.position.x, c.position.y, rect.size.x - (c.position.x + c.size.x), rect.size.y - (c.position.y + c.size.y))
		slice_info.append(entry)
	sprite_frames.set_meta("aseprite_slices", slice_info)
	sprite_frames.set_meta("aseprite_size", Vector2i(width, height))
	if not slice_info.is_empty() and ClassDB.class_exists("SpriteSheet") and ClassDB.class_exists("SpriteSlice"):
		# The slices refer to the first frame, which is the top left cell of the atlas.
		var sheet: Resource = ClassDB.instantiate("SpriteSheet")
		sheet.set("texture", texture)
		for entry in slice_info:
			var slice: Resource = ClassDB.instantiate("SpriteSlice")
			slice.set("slice_name", entry["name"])
			slice.set("rect", entry["rect"])
			slice.set("pivot", entry["pivot"])
			slice.set("border", entry["border"])
			sheet.call("add_slice", slice)
		sprite_frames.set_meta("sprite_sheet", sheet)
	return sprite_frames
