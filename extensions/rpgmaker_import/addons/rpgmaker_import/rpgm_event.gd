@tool
extends Node2D
## Laufzeit-Hilfsskript fuer importierte RPG-Maker-Events. Wird beim Import in den
## Zielordner kopiert, damit die Szenen auch ohne das Importer-Plugin funktionieren.
## Es zeigt nur das Figurenbild der ersten Seite an; die Eventlogik steht als Daten in `pages`.

@export var event_id: int = 0
@export var event_name: String = ""
@export var note: String = ""
## Alle Eventseiten als Daten (conditions, image, trigger, list, ...).
@export var pages: Array = []
## Ordner mit den importierten Figurenbildern, z. B. res://rpgmaker_import/Spiel/img/characters
@export var characters_dir: String = ""
@export var tile_size: int = 48

func _ready() -> void:
	if pages.is_empty():
		return
	var image: Dictionary = pages[0].get("image", {})
	var char_name := str(image.get("characterName", ""))
	if char_name == "" or characters_dir == "":
		return
	var path := characters_dir.path_join(char_name + ".png")
	if not ResourceLoader.exists(path):
		return
	var tex := load(path) as Texture2D
	if tex == null:
		return
	var single := char_name.begins_with("$")
	var frame_w := tex.get_width() / (3 if single else 12)
	var frame_h := tex.get_height() / (4 if single else 8)
	var index := 0 if single else int(image.get("characterIndex", 0))
	var direction_row: int = {2: 0, 4: 1, 6: 2, 8: 3}.get(int(image.get("direction", 2)), 0)
	var pattern := int(image.get("pattern", 1))
	var sprite := Sprite2D.new()
	sprite.name = "Figur"
	sprite.texture = tex
	sprite.region_enabled = true
	sprite.region_rect = Rect2(
		(index % 4) * 3 * frame_w + pattern * frame_w,
		(index / 4) * 4 * frame_h + direction_row * frame_h,
		frame_w, frame_h)
	# Fuesse an der unteren Kachelmitte, wie im Original.
	sprite.position = Vector2(tile_size / 2.0, tile_size - frame_h / 2.0)
	add_child(sprite)
