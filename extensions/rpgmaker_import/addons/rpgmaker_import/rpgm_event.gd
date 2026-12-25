@tool
extends "rpgm_character.gd"
## Importiertes RPG-Maker-Event. Die Seiten stehen als Daten in `pages`; zur Laufzeit waehlt das
## Event die aktive Seite nach Schaltern, Variablen, Selbstschaltern und Items.

@export var event_id: int = 0
@export var event_name: String = ""
@export var note: String = ""
@export var pages: Array = []

var map: Node = null       # rpgm_map.gd, wird von der Karte gesetzt
var active_page: Dictionary = {}
var erased: bool = false
var parallel_running: bool = false

func _ready() -> void:
	tile_x = int(position.x / tile_size)
	tile_y = int(position.y / tile_size)
	if Engine.is_editor_hint() or map == null:
		# Im Editor und bei einzeln geladenen Szenen: Bild der ersten Seite zeigen.
		if not pages.is_empty():
			_apply_page(pages[0])

func refresh() -> void:
	var page: Dictionary = {}
	if not erased:
		for i in range(pages.size() - 1, -1, -1):
			if _conditions_met(pages[i].get("conditions", {})):
				page = pages[i]
				break
	if page != active_page:
		active_page = page
		_apply_page(page)

func _apply_page(page: Dictionary) -> void:
	if page.is_empty():
		character_name = ""
		_update_sprite()
		return
	var image: Dictionary = page.get("image", {})
	character_name = str(image.get("characterName", ""))
	character_index = int(image.get("characterIndex", 0))
	direction = int(image.get("direction", 2))
	pattern = int(image.get("pattern", 1))
	move_speed = int(page.get("moveSpeed", 4))
	through = bool(page.get("through", false))
	walk_anime = bool(page.get("walkAnime", true))
	_update_sprite()

func _conditions_met(c: Dictionary) -> bool:
	const State = preload("rpgm_state.gd")
	if c.get("switch1Valid", false) and not State.get_switch(int(c.get("switch1Id", 0))):
		return false
	if c.get("switch2Valid", false) and not State.get_switch(int(c.get("switch2Id", 0))):
		return false
	if c.get("variableValid", false) and State.get_var(int(c.get("variableId", 0))) < int(c.get("variableValue", 0)):
		return false
	if c.get("selfSwitchValid", false):
		var map_id: int = int(map.map_id) if map != null else 0
		if not State.get_self_switch(map_id, event_id, str(c.get("selfSwitchCh", "A"))):
			return false
	if c.get("itemValid", false) and State.item_count("item", int(c.get("itemId", 0))) <= 0:
		return false
	if c.get("actorValid", false) and not int(c.get("actorId", 0)) in State.party:
		return false
	return true

func trigger() -> int:
	return int(active_page.get("trigger", 0)) if not active_page.is_empty() else -1

func blocks_movement() -> bool:
	## Events mit Prioritaet "wie Figuren" versperren den Weg (ohne Durchgang).
	return not active_page.is_empty() and int(active_page.get("priorityType", 1)) == 1 and not through

func command_list() -> Array:
	return active_page.get("list", []) if not active_page.is_empty() else []
