extends "rpgm_character.gd"
## Spielerfigur: Kachelbewegung mit Pfeiltasten, Aktionstaste (ui_accept) fuer Events davor.

var map: Node = null

func _process(delta: float) -> void:
	super._process(delta)
	if map == null or _moving or map.busy:
		return
	var dir := 0
	if Input.is_action_pressed("ui_down"):
		dir = 2
	elif Input.is_action_pressed("ui_left"):
		dir = 4
	elif Input.is_action_pressed("ui_right"):
		dir = 6
	elif Input.is_action_pressed("ui_up"):
		dir = 8
	if dir != 0:
		try_move(dir)
	elif Input.is_action_just_pressed("ui_accept"):
		map.interact(self)

## Dreht die Figur und geht einen Schritt, wenn die Karte es erlaubt. Gibt zurueck, ob gegangen wurde.
func try_move(dir: int) -> bool:
	set_direction(dir)
	if not map.can_pass(tile_x, tile_y, dir, self):
		map.on_player_blocked(self)
		return false
	var v := dir_vector(dir)
	move_to_tile(tile_x + v.x, tile_y + v.y)
	return true

func _finish_move() -> void:
	map.on_player_arrived(self)

func _ready() -> void:
	move_finished.connect(_finish_move)
