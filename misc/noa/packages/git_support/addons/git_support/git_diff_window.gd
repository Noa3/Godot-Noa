@tool
extends AcceptDialog
## Shows what changed in one file: coloured lines for text, "before" and "after" side by side for pictures.

const Texts := preload("git_texts.gd")

const IMAGE_EXTENSIONS := ["png", "jpg", "jpeg", "webp", "bmp", "tga", "svg"]
const MAX_LINES := 6000

var _text: RichTextLabel
var _images: HBoxContainer
var _before_rect: TextureRect
var _after_rect: TextureRect
var _before_label: Label
var _after_label: Label


func _init() -> void:
	min_size = Vector2i(900, 600)
	exclusive = false
	ok_button_text = Texts.t("Close")
	var box := VBoxContainer.new()
	add_child(box)

	_text = RichTextLabel.new()
	_text.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_text.selection_enabled = true
	_text.scroll_following = false
	_text.context_menu_enabled = true
	if Engine.has_singleton("EditorInterface"):
		var mono: Font = EditorInterface.get_editor_theme().get_font("source", "EditorFonts")
		if mono != null:
			_text.add_theme_font_override("normal_font", mono)
	box.add_child(_text)

	_images = HBoxContainer.new()
	_images.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_images.visible = false
	box.add_child(_images)
	for side in 2:
		var column := VBoxContainer.new()
		column.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		_images.add_child(column)
		var label := Label.new()
		label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		column.add_child(label)
		var rect := TextureRect.new()
		rect.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
		rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
		rect.size_flags_vertical = Control.SIZE_EXPAND_FILL
		column.add_child(rect)
		if side == 0:
			_before_label = label
			_before_rect = rect
		else:
			_after_label = label
			_after_rect = rect


static func is_image(path: String) -> bool:
	return IMAGE_EXTENSIONS.has(path.get_extension().to_lower())


## Text differences as git prints them.
func show_text(window_title: String, diff: String) -> void:
	title = window_title
	_images.visible = false
	_text.visible = true
	_text.clear()
	if diff.strip_edges().is_empty():
		_text.add_text(Texts.t("No differences."))
		return
	var count := 0
	for line in diff.split("\n"):
		count += 1
		if count > MAX_LINES:
			_text.push_color(Color(0.7, 0.7, 0.7))
			_text.add_text(Texts.t("... (shortened)") + "\n")
			_text.pop()
			break
		var color := Color(0.85, 0.85, 0.85)
		if line.begins_with("+") and not line.begins_with("+++"):
			color = Color(0.5, 0.88, 0.5)
		elif line.begins_with("-") and not line.begins_with("---"):
			color = Color(1.0, 0.55, 0.5)
		elif line.begins_with("@@"):
			color = Color(0.5, 0.75, 1.0)
		elif line.begins_with("diff ") or line.begins_with("index ") or line.begins_with("+++") or line.begins_with("---"):
			color = Color(0.7, 0.7, 0.7)
		_text.push_color(color)
		_text.add_text(line + "\n")
		_text.pop()


## Pictures: the bytes of the file before and after (empty bytes = the file did not exist then).
func show_images(window_title: String, path: String, before: PackedByteArray, after: PackedByteArray) -> void:
	title = window_title
	_text.visible = false
	_images.visible = true
	_before_label.text = Texts.t("Before")
	_after_label.text = Texts.t("After")
	_before_rect.texture = _texture(path, before)
	_after_rect.texture = _texture(path, after)


func _texture(path: String, bytes: PackedByteArray) -> Texture2D:
	if bytes.is_empty():
		return null
	var image := Image.new()
	var error := ERR_FILE_UNRECOGNIZED
	match path.get_extension().to_lower():
		"png": error = image.load_png_from_buffer(bytes)
		"jpg", "jpeg": error = image.load_jpg_from_buffer(bytes)
		"webp": error = image.load_webp_from_buffer(bytes)
		"bmp": error = image.load_bmp_from_buffer(bytes)
		"tga": error = image.load_tga_from_buffer(bytes)
		"svg": error = image.load_svg_from_buffer(bytes)
	if error != OK:
		return null
	return ImageTexture.create_from_image(image)
