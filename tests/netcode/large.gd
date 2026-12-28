extends SceneTree
# Large world test, one process: --role=server|client. The server is player A (host), the client is player B.
# Arguments after "--": --role= --port= --latency= --jitter= --loss= --seconds= --out= --interest=
# Both players start about 100 km from the zero point of the world (A at +x, B at -x, so 200 km apart). Every computer has
# its own FloatingOrigin that follows its own player and is moved by hand every couple of seconds. At 6 s (after the client
# joined) the server puts B next to A (the players meet), then both shoot at each other every 0.3 s.
# Logs (in --out, a folder): the exact position (cell, offset as doubles) of every simulated tick of both players, the
# position of A as seen by B (interpolated), and the shot statistics of the server.

const A_START := Vector3(100000.0, 0.0, 0.0)
const B_START := Vector3(-100000.0, 120.0, 40000.0)

var args := {}
var role := "server"
var seconds := 20.0
var out_dir := "/tmp"
var world: Node3D
var origin: FloatingOrigin
var clock: NetClock
var pa: Node3D
var pb: Node3D
var pred_a: NetPredictor
var pred_b: NetPredictor
var interp_a: NetInterpolator
var repl: NetReplicator
var lag: NetLagCompensator
var sim: NetSimulatedPeer
var start_wall := 0.0
var joined_wall := -1.0
var client_id := 0
var shifts := 0
var next_shift := 1.5
var shift_sign := 1
var teleported := false
var teleport_tick := -1
var next_shot := 8.5
var registered := false
var view_set := false
var view_log: FileAccess
var shots := {}      # peer -> [shots, hits, hits without rewind]
var shot_errors := 0

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "20"))
	out_dir = args.get("out", "/tmp")
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60
	clock.lead_ticks = -1
	game.add_child(clock)
	world = Node3D.new()
	world.name = "World"
	game.add_child(world)
	pa = _make_player("PlayerA", 0.0)
	pb = _make_player("PlayerB", 1.7)
	pred_a = pa.get_node("Pred")
	pred_b = pb.get_node("Pred")
	# The exact starting places (far from the zero point): set them like this, not with the position of the node.
	pred_a.set_world_position(WorldPosition.from_doubles(A_START.x, A_START.y, A_START.z))
	pred_b.set_world_position(WorldPosition.from_doubles(B_START.x, B_START.y, B_START.z))
	# --noorigin: a server without any FloatingOrigin (a dedicated server has no camera and needs none).
	if not (role == "server" and args.has("noorigin")):
		origin = FloatingOrigin.new()
		origin.name = "Origin"
		origin.world_root = NodePath("..")
		origin.target = NodePath("../PlayerA" if role == "server" else "../PlayerB")
		world.add_child(origin)
		origin.origin_shifted.connect(func(_s, _c): shifts += 1)

	repl = NetReplicator.new()
	repl.name = "Repl"
	var schema := NetStateSchema.new()
	schema.add_world_position("global_position", 24)
	repl.schema = schema
	repl.properties = PackedStringArray(["global_position"])
	repl.send_rate = 20
	repl.position_property = "global_position"
	repl.interest_radius = float(args.get("interest", "300"))
	game.add_child(repl)
	lag = NetLagCompensator.new()
	lag.name = "Lag"
	lag.view_delay = 0.1
	game.add_child(lag)
	lag.shot_resolved.connect(_on_shot_resolved)

	var enet := ENetMultiplayerPeer.new()
	var port := int(args.get("port", "27015"))
	if role == "server":
		enet.create_server(port, 4)
	else:
		enet.create_client("127.0.0.1", port)
	var peer: MultiplayerPeer = enet
	if float(args.get("latency", "0")) > 0.0 or float(args.get("loss", "0")) > 0.0:
		sim = NetSimulatedPeer.new()
		sim.peer = enet
		sim.latency = float(args.get("latency", "0"))
		sim.jitter = float(args.get("jitter", "0"))
		sim.loss = float(args.get("loss", "0"))
		sim.set_random_seed(7 if role == "server" else 11)
		peer = sim
	get_multiplayer().multiplayer_peer = peer
	pred_a.owner_peer = 1
	pred_b.process_mode = Node.PROCESS_MODE_DISABLED   # nobody plays B before the client has joined
	if role == "server":
		pa.log_file = FileAccess.open(out_dir + "/server_a.log", FileAccess.WRITE)
		pb.log_file = FileAccess.open(out_dir + "/server_b.log", FileAccess.WRITE)
		get_multiplayer().peer_connected.connect(func(id):
			client_id = id
			pred_b.owner_peer = id
			pb.set_multiplayer_authority(id, false)
			lag.register_target(pb, "", id)
			lag.add_hitbox(pb, "body", NetLagCompensator.SHAPE_SPHERE, Vector3(0.4, 0, 0), Vector3.ZERO)
			pred_b.process_mode = Node.PROCESS_MODE_INHERIT
			joined_wall = Time.get_unix_time_from_system())
		lag.register_target(pa, "", 1)
		lag.add_hitbox(pa, "body", NetLagCompensator.SHAPE_SPHERE, Vector3(0.4, 0, 0), Vector3.ZERO)
	else:
		view_log = FileAccess.open(out_dir + "/client_view_a.log", FileAccess.WRITE)
		pb.log_file = FileAccess.open(out_dir + "/client_b.log", FileAccess.WRITE)
		get_multiplayer().connected_to_server.connect(func():
			client_id = get_multiplayer().get_unique_id()
			pred_b.owner_peer = client_id
			pb.set_multiplayer_authority(client_id, false)
			pred_b.process_mode = Node.PROCESS_MODE_INHERIT
			joined_wall = Time.get_unix_time_from_system())
	start_wall = Time.get_unix_time_from_system()

func _make_player(player_name: String, phase: float) -> Node3D:
	var p := Node3D.new()
	p.name = player_name
	p.set_script(load("res://player3d.gd"))
	p.phase = phase
	world.add_child(p)
	var pred := NetPredictor.new()
	pred.name = "Pred"
	pred.state_properties = PackedStringArray(["global_position", "velocity"])
	p.pred = pred
	p.add_child(pred)
	var interp := NetInterpolator.new()
	interp.name = "Interp"
	interp.properties = PackedStringArray(["global_position"])
	interp.interpolation_delay = 0.1
	p.add_child(interp)
	if player_name == "PlayerA":
		interp_a = interp
	return p

func _on_shot_resolved(peer_id: int, result: Dictionary) -> void:
	var s: Array = shots.get(peer_id, [0, 0, 0])
	s[0] += 1
	if not result.get("valid", false):
		shot_errors += 1
		print("shot rejected: ", result.get("reason", "?"))
	elif result.hit:
		s[1] += 1
	# What the hit would have been without the rewind (only meaningful for the client's shots).
	if peer_id != 1 and result.get("valid", false):
		var live := lag.raycast(result.origin, result.direction, result.max_distance, -1, pb)
		if live.hit:
			s[2] += 1
	shots[peer_id] = s

func _local_player() -> Node3D:
	return pa if role == "server" else pb

func _other_player() -> Node3D:
	return pb if role == "server" else pa

var last_print := 0.0
func _process(_delta):
	var now := Time.get_unix_time_from_system()
	var el := now - start_wall
	if not registered and repl.is_inside_tree() and pa.is_inside_tree():
		registered = true
		repl.register_entity(pa, 1)
		repl.register_entity(pb, 2, false)
	if role == "server" and client_id > 0 and registered and not view_set:
		view_set = true
		repl.set_peer_view_entity(client_id, 2)
	if joined_wall < 0.0:
		if el > 8.0:
			print(role, " no connection")
			quit()
		return false
	var t := now - joined_wall
	# This computer moves its own origin by a cell now and then, at its own times.
	if t > next_shift:
		next_shift += 1.7 if role == "server" else 2.3
		shift_sign = -shift_sign
		if origin:
			origin.shift_by_cells(Vector3i(shift_sign, 0, 0))
	if role == "server":
		if not teleported and t > 6.0:
			teleported = true
			teleport_tick = clock.get_tick()
			var a: Variant = pred_a.get_world_position()
			pred_b.set_world_position(a.moved_by(Vector3(40, 0, 0)))
			print("server: B put next to A at tick ", teleport_tick)
			var f := FileAccess.open(out_dir + "/teleport.txt", FileAccess.WRITE)
			f.store_line(str(teleport_tick))
	else:
		_log_view()
	if t > next_shot and t > 8.5:
		next_shot += 0.3
		var me := _local_player()
		var other := _other_player()
		var dir := (other.global_position - me.global_position).normalized()
		if dir.length() > 0.5 and me.global_position.distance_to(other.global_position) < 200.0:
			lag.fire(me.global_position, dir, 250.0)
	if now - last_print >= 1.0:
		last_print = now
		print(role, " t=", int(t), " shifts=", shifts, " origin_cell=", origin.origin_cell if origin else "none", " ", pred_b.get_statistics().get("corrections", 0), " corrections of B")
	if el > seconds:
		_finish()
	return false

func _log_view() -> void:
	# A as this computer sees it (interpolated), as an exact position, together with the server time it stands for.
	if view_log == null or not clock.is_synchronized() or interp_a.get_buffer().get_size() == 0:
		return
	var tick_f := interp_a.get_render_time() * float(clock.tick_rate)
	var wp: WorldPosition = origin.to_world_position(pa.global_position)
	var d := wp.to_doubles()
	view_log.store_line("%.3f %.4f %.4f %.4f" % [tick_f, d[0], d[1], d[2]])

func _finish() -> void:
	print(role, " shifts=", shifts, " pred_b=", pred_b.get_statistics())
	if role == "server":
		print("server shots (peer: [shots, hits, hits without rewind]): ", shots, " errors=", shot_errors, " stats=", lag.get_statistics())
	quit()
