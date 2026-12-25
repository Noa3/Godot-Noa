extends RefCounted
## Spielstand eines importierten RPG-Maker-Spiels (Schalter, Variablen, Gold, Inventar, Position).
## Statische Variablen leben so lange wie der Prozess; `reset()` startet ein neues Spiel.

static var database: Resource = null
static var switches: Dictionary = {}
static var variables: Dictionary = {}
static var self_switches: Dictionary = {}  # "map,event,A" -> bool
static var gold: int = 0
static var items: Dictionary = {}    # id -> Anzahl
static var weapons: Dictionary = {}
static var armors: Dictionary = {}
static var party: Array = []
static var player_map: int = 0
static var player_x: int = 0
static var player_y: int = 0
static var player_dir: int = 2

static func reset() -> void:
	switches = {}
	variables = {}
	self_switches = {}
	gold = 0
	items = {}
	weapons = {}
	armors = {}
	party = []
	player_map = 0
	player_x = 0
	player_y = 0
	player_dir = 2

static func ensure_database(db: Resource) -> void:
	if db == null:
		return
	if database != db:
		database = db
	if player_map == 0:
		new_game()

static func new_game() -> void:
	var sys: Dictionary = table_entry("System", -1)
	party = []
	for a in sys.get("partyMembers", []):
		party.append(int(a))
	player_map = int(sys.get("startMapId", 1))
	player_x = int(sys.get("startX", 0))
	player_y = int(sys.get("startY", 0))
	player_dir = 2

static func table(name: String) -> Variant:
	if database == null:
		return []
	var tables: Dictionary = database.get("tables")
	return tables.get(name, [])

## Eintrag einer Tabelle nach ID; id -1 liefert die Tabelle selbst (fuer System).
static func table_entry(name: String, id: int) -> Dictionary:
	var t: Variant = table(name)
	if id < 0:
		return t if t is Dictionary else {}
	if t is Array and id < t.size() and t[id] is Dictionary:
		return t[id]
	return {}

static func get_switch(id: int) -> bool:
	return bool(switches.get(id, false))

static func set_switch(id: int, value: bool) -> void:
	switches[id] = value

static func get_var(id: int) -> int:
	return int(variables.get(id, 0))

static func set_var(id: int, value: int) -> void:
	variables[id] = value

static func get_self_switch(map_id: int, event_id: int, ch: String) -> bool:
	return bool(self_switches.get("%d,%d,%s" % [map_id, event_id, ch], false))

static func set_self_switch(map_id: int, event_id: int, ch: String, value: bool) -> void:
	self_switches["%d,%d,%s" % [map_id, event_id, ch]] = value

static func inventory(kind: String) -> Dictionary:
	match kind:
		"weapon":
			return weapons
		"armor":
			return armors
	return items

static func item_count(kind: String, id: int) -> int:
	return int(inventory(kind).get(id, 0))

static func change_items(kind: String, id: int, amount: int) -> void:
	var inv := inventory(kind)
	var n: int = maxi(0, int(inv.get(id, 0)) + amount)
	inv[id] = n

static func actor_name(id: int) -> String:
	return str(table_entry("Actors", id).get("name", ""))
