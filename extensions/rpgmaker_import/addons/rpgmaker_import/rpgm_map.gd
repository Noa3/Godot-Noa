@tool
extends Node2D
## Laufzeit einer importierten RPG-Maker-Karte: Durchgang pruefen, Spieler und Kamera erzeugen,
## Events ausloesen (Aktionstaste, Beruehrung, Autostart, Parallel), Kartenwechsel.
## Das Skript wird beim Import in den Zielordner kopiert; die Szene laeuft ohne das Plugin.

const State = preload("rpgm_state.gd")
const Character = preload("rpgm_character.gd")
const Player = preload("rpgm_player.gd")
const Interpreter = preload("rpgm_interpreter.gd")
const Message = preload("rpgm_message.gd")

@export var map_id: int = 0
@export var map_width: int = 0
@export var map_height: int = 0
@export var tile_size: int = 48
@export var characters_dir: String = ""
@export var audio_dir: String = ""
@export var database_path: String = ""
@export var map_paths: Dictionary = {}
## Pro Kachel ein Byte: Bits 1, 2, 4, 8 = in Richtung unten, links, rechts, oben begehbar.
@export var passable: PackedByteArray = PackedByteArray()
## Pro Kachel ein Wert: Flags der Kacheln (Bit 0x80 = Tresen u. a.) und darueber das Terrain-Tag (<< 16).
@export var cell_flags: PackedInt32Array = PackedInt32Array()
## Zum Testen: Spielerfigur nicht automatisch erzeugen.
@export var spawn_player: bool = true

var player: Node = null
var camera: Camera2D = null
var message: Node = null
var busy: bool = false
var events: Dictionary = {}  # id -> Event-Knoten
## Wenn gesetzt, wird statt change_scene_to_file aufgerufen (Tests): Callable(map_id, x, y, dir)
var transfer_hook: Callable = Callable()
var _audio: Dictionary = {}

func _ready() -> void:
	if Engine.is_editor_hint():
		return
	if database_path != "" and ResourceLoader.exists(database_path):
		State.ensure_database(load(database_path))
	var events_root := get_node_or_null("Events")
	if events_root != null:
		for ev in events_root.get_children():
			if "event_id" in ev:
				ev.map = self
				events[int(ev.event_id)] = ev
	message = Message.new()
	message.name = "Nachricht"
	add_child(message)
	if spawn_player:
		_spawn_player()
	refresh_events()

func _spawn_player() -> void:
	player = Player.new()
	player.name = "Spieler"
	player.map = self
	player.tile_size = tile_size
	player.characters_dir = characters_dir
	player.z_index = 5
	add_child(player)
	var x := State.player_x
	var y := State.player_y
	if State.player_map != map_id:
		x = 0
		y = 0
	player.set_tile_pos(x, y)
	player.direction = State.player_dir
	var first_actor: int = int(State.party[0]) if not State.party.is_empty() else 0
	var actor: Dictionary = State.table_entry("Actors", first_actor)
	player.set_character(str(actor.get("characterName", "")), int(actor.get("characterIndex", 0)), State.player_dir)
	camera = Camera2D.new()
	camera.position = Vector2(tile_size, tile_size) / 2.0
	camera.limit_left = 0
	camera.limit_top = 0
	camera.limit_right = map_width * tile_size
	camera.limit_bottom = map_height * tile_size
	player.add_child(camera)

func get_event(id: int) -> Node:
	return events.get(id)

func refresh_events() -> void:
	for ev in events.values():
		ev.refresh()

# ------------------------------------------------------------ Durchgang

func in_bounds(x: int, y: int) -> bool:
	return x >= 0 and y >= 0 and x < map_width and y < map_height

func _dir_bit(dir: int) -> int:
	match dir:
		2: return 1
		4: return 2
		6: return 4
		8: return 8
	return 0

func tile_passable(x: int, y: int, dir: int) -> bool:
	if not in_bounds(x, y):
		return false
	if passable.is_empty():
		return true
	return passable[y * map_width + x] & _dir_bit(dir) != 0

func events_at(x: int, y: int) -> Array:
	var out: Array = []
	for ev in events.values():
		if ev.tile_x == x and ev.tile_y == y and not ev.active_page.is_empty():
			out.append(ev)
	return out

## Wie in RPG Maker: Verlassen der Kachel und Betreten der Zielkachel muessen erlaubt sein;
## Events mit Prioritaet "wie Figuren" versperren den Weg.
func can_pass(x: int, y: int, dir: int, who: Node = null) -> bool:
	var v: Vector2i = Character.dir_vector(dir)
	var nx: int = x + v.x
	var ny: int = y + v.y
	if not in_bounds(nx, ny):
		return false
	if who != null and who.through:
		return true
	if not tile_passable(x, y, dir) or not tile_passable(nx, ny, 10 - dir):
		return false
	for ev in events_at(nx, ny):
		if ev != who and ev.blocks_movement():
			return false
	return true

func cell_flag(x: int, y: int) -> int:
	if cell_flags.is_empty() or not in_bounds(x, y):
		return 0
	return cell_flags[y * map_width + x]

func terrain_tag(x: int, y: int) -> int:
	return cell_flag(x, y) >> 16

# ------------------------------------------------------------ Ausloesen

## Aktionstaste: Events vor dem Spieler (ueber Tresen hinweg) und unter ihm.
func interact(who: Node) -> void:
	var v: Vector2i = Character.dir_vector(who.direction)
	var fx: int = who.tile_x + v.x
	var fy: int = who.tile_y + v.y
	var candidates: Array = []
	for ev in events_at(who.tile_x, who.tile_y):
		if int(ev.active_page.get("priorityType", 1)) != 1:
			candidates.append(ev)
	for ev in events_at(fx, fy):
		if int(ev.active_page.get("priorityType", 1)) == 1:
			candidates.append(ev)
	if candidates.is_empty() and cell_flag(fx, fy) & 0x80 != 0:
		for ev in events_at(fx + v.x, fy + v.y):
			if int(ev.active_page.get("priorityType", 1)) == 1:
				candidates.append(ev)
	for ev in candidates:
		if ev.trigger() == 0:
			await run_event(ev, who)
			return

func on_player_arrived(who: Node) -> void:
	State.player_x = who.tile_x
	State.player_y = who.tile_y
	State.player_dir = who.direction
	for ev in events_at(who.tile_x, who.tile_y):
		if ev.trigger() == 1 and not busy:
			await run_event(ev, who)
			return

func on_player_blocked(who: Node) -> void:
	# Beruehrung mit einem Event, das den Weg versperrt (Ausloeser "Spielerberuehrung").
	var v: Vector2i = Character.dir_vector(who.direction)
	for ev in events_at(who.tile_x + v.x, who.tile_y + v.y):
		if ev.trigger() == 1 and ev.blocks_movement() and not busy:
			await run_event(ev, who)
			return

func run_event(ev: Node, who: Node = null) -> void:
	if busy:
		return
	busy = true
	if who != null and ev.trigger() in [0, 1] and not bool(ev.active_page.get("directionFix", false)) \
			and int(ev.active_page.get("priorityType", 1)) == 1:
		ev.set_direction(10 - who.direction)
	var interp := Interpreter.new(self, message)
	await interp.run(ev.command_list(), ev)
	busy = false
	refresh_events()

func _process(_delta: float) -> void:
	if Engine.is_editor_hint():
		return
	for ev in events.values():
		var t: int = ev.trigger()
		if t == 3 and not busy:
			run_event(ev)
			break
		if t == 4 and not ev.parallel_running:
			_run_parallel(ev)

func _run_parallel(ev: Node) -> void:
	ev.parallel_running = true
	var interp := Interpreter.new(self, message)
	await interp.run(ev.command_list(), ev)
	await get_tree().process_frame
	ev.parallel_running = false

# ------------------------------------------------------------ Kartenwechsel und Ton

func transfer_player(target_map: int, x: int, y: int, dir: int) -> void:
	State.player_map = target_map
	State.player_x = x
	State.player_y = y
	if dir != 0:
		State.player_dir = dir
	if transfer_hook.is_valid():
		transfer_hook.call(target_map, x, y, dir)
		return
	if target_map == map_id and player != null:
		player.set_tile_pos(x, y)
		if dir != 0:
			player.set_direction(dir)
		return
	var path: String = str(map_paths.get(target_map, ""))
	if path == "":
		push_warning("RPG-Maker-Import: Zielkarte %d wurde nicht importiert." % target_map)
		return
	get_tree().change_scene_to_file.call_deferred(path)

func play_audio(kind: String, info: Dictionary) -> void:
	var file := str(info.get("name", ""))
	if file == "" or audio_dir == "":
		return
	var path := audio_dir.path_join(kind).path_join(file + ".ogg")
	if not ResourceLoader.exists(path):
		return
	var stream := load(path) as AudioStream
	if stream == null:
		return
	if stream is AudioStreamOggVorbis:
		(stream as AudioStreamOggVorbis).loop = kind != "se"
	var p: AudioStreamPlayer = _audio.get(kind)
	if p == null:
		p = AudioStreamPlayer.new()
		add_child(p)
		_audio[kind] = p
	p.stream = stream
	p.volume_db = linear_to_db(float(info.get("volume", 90)) / 100.0)
	p.pitch_scale = float(info.get("pitch", 100)) / 100.0
	p.play()

func stop_audio(kind: String) -> void:
	var p: AudioStreamPlayer = _audio.get(kind)
	if p != null:
		p.stop()
