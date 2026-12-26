class_name RecorderStills
extends RefCounted
## Single pictures: from a viewport (game or editor) to PNG, JPG or WebP, at the size you want.


## The picture of a viewport, scaled and cropped to [param size] when that differs ((0, 0) keeps the size).
static func grab(viewport: Viewport, size := Vector2i.ZERO) -> Image:
	var img := viewport.get_texture().get_image()
	if img == null or img.is_empty():
		return null
	if size.x > 0 and size.y > 0 and img.get_size() != size:
		# Cover the target aspect ratio like the movie recorder does.
		var src_aspect := float(img.get_width()) / img.get_height()
		var dst_aspect := float(size.x) / size.y
		if src_aspect > dst_aspect + 0.0001:
			var w := int(img.get_height() * dst_aspect)
			img = img.get_region(Rect2i((img.get_width() - w) / 2, 0, w, img.get_height()))
		elif src_aspect < dst_aspect - 0.0001:
			var h := int(img.get_width() / dst_aspect)
			img = img.get_region(Rect2i(0, (img.get_height() - h) / 2, img.get_width(), h))
		img.resize(size.x, size.y, Image.INTERPOLATE_LANCZOS)
	return img


## Saves by file extension: png, jpg/jpeg, webp (lossless). Returns an Error.
static func save(img: Image, path: String, jpg_quality := 0.92) -> Error:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	match path.get_extension().to_lower():
		"png":
			return img.save_png(path)
		"jpg", "jpeg":
			return img.save_jpg(path, jpg_quality)
		"webp":
			return img.save_webp(path, false)
		_:
			return ERR_FILE_UNRECOGNIZED
