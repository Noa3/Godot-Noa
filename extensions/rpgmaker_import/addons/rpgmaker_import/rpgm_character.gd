@tool
extends Node2D
## Gemeinsame Basis fuer Figuren (Spieler und Events): Kachelposition, Blickrichtung,
## Figurenbild (Sprite-Sheet im RPG-Maker-Format) und gleitende Bewegung von Kachel zu Kachel.

signal move_finished

@export var characters_dir: String = ""
@export var tile_size: int = 48

var tile_x: int = 0
var tile_y: int = 0
var direction: int = 2  # RPG-Maker-Richtungen: 2 unten, 4 links, 6 rechts, 8 oben
var pattern: int = 1
var character_name: String = ""
var character_index: int = 0
var move_speed: int = 4
var walk_anime: bool = true
var step_anime: bool = false
var through: bool = false

var _sprite: Sprite2D
var _moving: bool = false
var _target: Vector2 = Vector2.ZERO
var _walk_distance: float = 0.0

static func dir_vector(d: int) -> Vector2i:
	match d:
		2: return Vector2i(0, 1)
		4: return Vector2i(-1, 0)
		6: return Vector2i(1, 0)
		8: return Vector2i(0, -1)
	return Vector2i.ZERO

static func reverse_dir(d: int) -> int:
	return 10 - d

func is_moving() -> bool:
	return _moving

func set_tile_pos(x: int, y: int) -> void:
	tile_x = x
	tile_y = y
	position = Vector2(x, y) * tile_size
	_moving = false

func set_character(char_name: String, index: int, dir: int = 2, pat: int = 1) -> void:
	character_name = char_name
	character_index = index
	direction = dir
	pattern = pat
	_update_sprite()

func set_direction(d: int) -> void:
	if d != direction:
		direction = d
		_update_sprite()

func move_to_tile(x: int, y: int) -> void:
	tile_x = x
	tile_y = y
	_target = Vector2(x, y) * tile_size
	_moving = true

func _process(delta: float) -> void:
	if not _moving:
		return
	# RPG Maker: Strecke je Bild = 2^Geschwindigkeit / 256 Kacheln bei 60 Bildern pro Sekunde.
	var step: float = pow(2.0, move_speed) / 256.0 * tile_size * 60.0 * delta
	var before := position
	position = position.move_toward(_target, step)
	_walk_distance += before.distance_to(position)
	if walk_anime:
		pattern = [0, 1, 2, 1][int(_walk_distance / (tile_size / 4.0)) % 4]
		_update_sprite()
	if position.is_equal_approx(_target):
		_moving = false
		_walk_distance = 0.0
		pattern = 1
		_update_sprite()
		move_finished.emit()

func _update_sprite() -> void:
	if character_name == "" or characters_dir == "":
		if _sprite != null:
			_sprite.visible = false
		return
	var path := characters_dir.path_join(character_name + ".png")
	if not ResourceLoader.exists(path):
		return
	var tex := load(path) as Texture2D
	if tex == null:
		return
	if _sprite == null:
		_sprite = Sprite2D.new()
		_sprite.name = "Figur"
		add_child(_sprite)
	_sprite.visible = true
	var single := character_name.begins_with("$")
	var frame_w: int = tex.get_width() / (3 if single else 12)
	var frame_h: int = tex.get_height() / (4 if single else 8)
	var index: int = 0 if single else character_index
	var row: int = {2: 0, 4: 1, 6: 2, 8: 3}.get(direction, 0)
	_sprite.texture = tex
	_sprite.region_enabled = true
	_sprite.region_rect = Rect2(
		(index % 4) * 3 * frame_w + pattern * frame_w,
		(index / 4) * 4 * frame_h + row * frame_h,
		frame_w, frame_h)
	# Fuesse an der unteren Kachelmitte, wie im Original.
	_sprite.position = Vector2(tile_size / 2.0, tile_size - frame_h / 2.0)
