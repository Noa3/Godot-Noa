extends Node2D
# Netcode Arena: the smallest game that uses the whole netcode module.
#
#   NetClock          one clock for everybody
#   NetPredictor      my own player reacts at once, the server decides (player.gd)
#   NetReplicator     the server sends the positions of all players, small and only what changed
#   NetInterpolator   the other players move smoothly, although positions arrive 20 times a second
#   NetLagCompensator a shot hits what the shooter saw
#
# Start: host with the "Host" button (or --host), others join with "Join" (or --join=127.0.0.1).
# Move with the arrow keys, shoot with the left mouse button.
# Test a bad connection without changing code: Project Settings > netcode > simulation (or --latency=80 --loss=5).
# Automatic test (no window): run host and join with --headless -- --bot --seconds=15

const PORT := 7777
const Player := preload("res://player.gd")

var args := {}
var clock: NetClock
var repl: NetReplicator
var lag: NetLagCompensator
var players: Node2D
var by_id := {}
var status := Label.new()
var menu := HBoxContainer.new()
var address := LineEdit.new()
var joining_address := ""
var tracer_until := 0.0
var tracer := Line2D.new()
var is_server := false
var in_session := false
var last_bot_shot := 0.0
var started := 0.0
# Counters of the automatic test (server side).
var shots := 0
var hits := 0
var hits_without_rewind := 0

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		var kv: PackedStringArray = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	# A bad connection for testing; the same can be set in the project settings.
	if args.has("latency"):
		ProjectSettings.set_setting("netcode/simulation/enabled", true)
		ProjectSettings.set_setting("netcode/simulation/latency_ms", float(args.latency))
		ProjectSettings.set_setting("netcode/simulation/jitter_ms", float(args.get("jitter", "0")))
		ProjectSettings.set_setting("netcode/simulation/loss_percent", float(args.get("loss", "0")))
	status.position = Vector2(8, 4)
	add_child(status)
	tracer.width = 2.0
	tracer.default_color = Color.YELLOW
	add_child(tracer)
	_build_menu()
	# The three things that can go wrong with a connection, and what to do about each:
	multiplayer.peer_connected.connect(_on_peer_connected)
	multiplayer.peer_disconnected.connect(_on_peer_disconnected)
	multiplayer.connected_to_server.connect(func():
		status.text = "Connected as %d" % _my_id()
		print("arena: connected as ", _my_id()))
	multiplayer.connection_failed.connect(func(): _end_session("Could not connect to %s." % joining_address))
	multiplayer.server_disconnected.connect(func(): _end_session("The host has left the game."))
	if args.has("host"):
		_host()
	elif args.has("join"):
		_join(args.join if args.join != "1" else "127.0.0.1")
	else:
		_show_menu("")
	started = Time.get_ticks_msec() / 1000.0

# The id of this computer, or 0 while there is no connection (get_unique_id() would print an error then).
func _my_id() -> int:
	return multiplayer.get_unique_id() if multiplayer.has_multiplayer_peer() else 0

func _build_menu() -> void:
	menu.position = Vector2(8, 30)
	var host := Button.new()
	host.text = "Host"
	host.pressed.connect(_host)
	menu.add_child(host)
	address.text = "127.0.0.1"
	address.custom_minimum_size = Vector2(140, 0)
	menu.add_child(address)
	var join := Button.new()
	join.text = "Join"
	join.pressed.connect(func(): _join(address.text.strip_edges()))
	menu.add_child(join)
	add_child(menu)

func _show_menu(message: String) -> void:
	menu.visible = true
	status.text = message if message != "" else "Host a game, or enter an address and join."

# Starts everything that belongs to one game. A new one is built for every game, so a second game starts clean.
func _start_session() -> void:
	menu.visible = false
	in_session = true
	by_id.clear()
	players = Node2D.new()
	players.name = "Players"
	add_child(players)
	_build_net_nodes()

# Ends the game and goes back to the start screen. Used when the connection is lost or could not be made.
func _end_session(message: String) -> void:
	if not in_session:
		return
	in_session = false
	is_server = false
	multiplayer.multiplayer_peer = null    # closes the connection
	for node in [clock, repl, lag, players]:
		if node:
			node.queue_free()
	clock = null
	repl = null
	lag = null
	players = null
	by_id.clear()
	print("arena: ", message)
	if args.has("bot"):
		get_tree().quit()    # the automatic test ends with the game
		return
	_show_menu(message)
	if args.has("rejoin") and joining_address != "":
		# Only for the automatic test: try again after a second, as a player would press Join again.
		await get_tree().create_timer(1.0).timeout
		if not in_session:
			_join(joining_address)

func _build_net_nodes() -> void:
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60       # = physics rate
	clock.lead_ticks = -1      # the client works out how far ahead it has to run
	add_child(clock)
	repl = NetReplicator.new()
	repl.name = "NetReplicator"
	var schema := NetStateSchema.new()
	schema.add_vector2("position", -100, 1100, 16)   # 16 bits per axis is enough for this arena
	repl.schema = schema
	repl.properties = PackedStringArray(["position"])
	repl.send_rate = 20
	add_child(repl)
	lag = NetLagCompensator.new()
	lag.name = "NetLagCompensator"
	lag.view_delay = 0.1               # = interpolation_delay of the other players
	lag.max_origin_distance = 100.0    # pixels; the shooter is a little ahead of the server
	add_child(lag)
	lag.shot_resolved.connect(_on_shot_resolved)

func _host() -> void:
	_start_session()
	var peer := ENetMultiplayerPeer.new()
	var error := peer.create_server(PORT, 8)
	if error != OK:
		_end_session("Could not host on port %d (%s). Is another game already running?" % [PORT, error_string(error)])
		return
	multiplayer.multiplayer_peer = NetSimulatedPeer.wrap_with_project_settings(peer)
	is_server = true
	status.text = "Hosting on port %d" % PORT
	_spawn_player(1)

func _join(host_address: String) -> void:
	_start_session()
	joining_address = host_address
	var peer := ENetMultiplayerPeer.new()
	var error := peer.create_client(host_address, PORT)
	if error != OK:
		_end_session("Could not connect to %s (%s)." % [host_address, error_string(error)])
		return
	multiplayer.multiplayer_peer = NetSimulatedPeer.wrap_with_project_settings(peer)
	status.text = "Connecting to %s ..." % host_address

func _on_peer_connected(id: int) -> void:
	if not is_server:
		return
	_spawn_player(id)
	_spawn.rpc(id)                       # tell everybody about the new player
	for other in by_id.keys():           # and tell the new one about everybody else
		if other != id and other != 1:
			_spawn.rpc_id(id, other)
	_spawn.rpc_id(id, 1)

func _on_peer_disconnected(id: int) -> void:
	if by_id.has(id):
		repl.unregister_entity(by_id[id])
		by_id[id].queue_free()
		by_id.erase(id)

@rpc("authority", "call_remote", "reliable")
func _spawn(id: int) -> void:
	if not by_id.has(id):
		_spawn_player(id)

func _spawn_player(id: int) -> void:
	var p: Node2D = Player.new()
	p.name = "P%d" % id
	p.peer_id = id
	p.position = Vector2(100 + (id % 7) * 120, 120 + (id % 3) * 150)
	p.set_multiplayer_authority(id)   # the owner: NetPredictor predicts this player on the owner's computer
	p.is_mine = id == _my_id()
	p.scripted = args.has("bot") and p.is_mine
	players.add_child(p)
	by_id[id] = p
	var pred := NetPredictor.new()
	pred.name = "NetPredictor"
	pred.state_properties = PackedStringArray(["position", "velocity"])
	p.add_child(pred)
	if not is_server:
		# Clients show positions that arrive through NetReplicator smoothly. The own player is predicted instead:
		# skip_authority keeps the interpolator away from it.
		var interp := NetInterpolator.new()
		interp.name = "NetInterpolator"
		interp.interpolation_delay = 0.1
		interp.skip_authority = true
		p.add_child(interp)
	repl.register_entity(p)
	if is_server:
		lag.add_hitbox(p, "body", NetLagCompensator.SHAPE_SPHERE, Vector3(16, 0, 0))

# --- shooting -------------------------------------------------------------------------------------------------

func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		var me: Node2D = by_id.get(_my_id())
		if me:
			_shoot(me.position, (get_global_mouse_position() - me.position).normalized())

func _shoot(origin: Vector2, direction: Vector2) -> void:
	lag.fire(origin, direction, 900.0)      # the server decides what it hits
	tracer.points = PackedVector2Array([origin, origin + direction * 900.0])
	tracer_until = Time.get_ticks_msec() / 1000.0 + 0.08

# Server only: the shot was checked.
func _on_shot_resolved(_peer_id: int, result: Dictionary) -> void:
	if not result.valid:
		return
	shots += 1
	# For the automatic test: what would a server without lag compensation say?
	if lag.raycast(result.origin, result.direction, result.max_distance, -1).hit:
		hits_without_rewind += 1
	if result.hit:
		hits += 1
		var target: Node2D = result.target
		target.hp -= 10 if result.hitbox != &"head" else 25
		if target.hp <= 0:
			target.hp = 100
		_set_hp.rpc(target.peer_id, target.hp)

@rpc("authority", "call_local", "reliable")
func _set_hp(id: int, hp: int) -> void:
	if by_id.has(id):
		by_id[id].hp = hp

func _process(_delta: float) -> void:
	if not in_session:
		return
	var now := Time.get_ticks_msec() / 1000.0
	if now > tracer_until:
		tracer.points = PackedVector2Array()
	# Bot (automatic test): shoots every 0.4 s at the host's player as it is shown.
	if args.has("bot") and not is_server and now - last_bot_shot > 0.4 and clock.is_synchronized() and now - started > 4.0:
		var me: Node2D = by_id.get(_my_id())
		var target: Node2D = by_id.get(1)
		if me and target:
			last_bot_shot = now
			_shoot(me.position, (target.position - me.position).normalized())
	if args.has("seconds") and now - started > float(args.seconds):
		if is_server:
			print("arena shots=%d hits_with_rewind=%d hits_without_rewind=%d" % [shots, hits, hits_without_rewind])
		get_tree().quit()
