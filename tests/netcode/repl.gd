extends SceneTree
# NetReplicator test, one process: --role=server|client.
# Arguments after "--": --role= --port= --latency= --jitter= --loss= --seconds= --out= --radius= --count= --limit=
# The server has --count objects (every second one moves in a circle, the others stand still) and sends them at
# 20 Hz to a client whose view point moves along the row of objects. The client shows them through NetInterpolators.

var args := {}
var role := "server"
var seconds := 15.0
var clock: NetClock
var repl: NetReplicator
var entities: Array = []
var out: FileAccess
var start_wall := 0.0
var sim: NetSimulatedPeer
var count := 60
var peer_ids := []
var last_update := {}   # entity node -> wall time of the last received state
var left := {}
var id_map := {}

func base_pos(i: int) -> Vector2:
	return Vector2((i % 10) * 300.0 - 1350.0, (i / 10) * 300.0 - 600.0)

func pos_at(i: int, t: float) -> Vector2:
	if i % 2 == 1:
		return base_pos(i)
	var w := 1.0 + i * 0.05
	return base_pos(i) + Vector2(cos(w * t), sin(w * t)) * 40.0

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "15"))
	count = int(args.get("count", "60"))
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	clock = NetClock.new()
	clock.name = "NetClock"
	game.add_child(clock)

	repl = NetReplicator.new()
	repl.name = "Repl"
	var schema := NetStateSchema.new()
	schema.add_vector2("position", -2000, 2000, 16)
	schema.add_int("health", 0, 100)
	repl.schema = schema
	repl.properties = PackedStringArray(["position", "health"])
	repl.interest_radius = float(args.get("radius", "500"))
	repl.bandwidth_limit = int(args.get("limit", "0"))
	repl.send_rate = 20
	game.add_child(repl)

	for i in count:
		var e := Node2D.new()
		e.name = "E%d" % i
		e.set_script(load("res://repl_entity.gd"))
		game.add_child(e)
		if role == "client":
			var ip := NetInterpolator.new()
			ip.name = "Interp"
			ip.interpolation_delay = 0.2
			e.add_child(ip)
		entities.append(e)
		e.position = base_pos(i)
	repl.entity_updated.connect(func(id, _v):
		var n = id_map.get(id)
		if n:
			n.seen = true
			n.last_seen = Time.get_unix_time_from_system())
	repl.entity_left.connect(func(id): left[id] = Time.get_unix_time_from_system())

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
	out = FileAccess.open(args.get("out", "/tmp/repl_%s.log" % role), FileAccess.WRITE)
	start_wall = Time.get_unix_time_from_system()

var registered := false
func _register():
	# Nodes can only be registered once they are in the tree.
	registered = true
	for e in entities:
		id_map[repl.register_entity(e)] = e

func _physics_process(_delta):
	if not registered:
		_register()
	if role == "server":
		var t := clock.get_server_time()
		for i in count:
			var e: Node2D = entities[i]
			e.position = pos_at(i, t)
			e.health = (i + int(t) * (1 if i % 2 == 0 else 0)) % 100
		# The client's view point moves along the row of objects and back.
		var vx := 1400.0 * sin((Time.get_unix_time_from_system() - start_wall) * 0.5)
		for id in get_multiplayer().get_peers():
			repl.set_peer_view_position(id, Vector2(vx, 0))
		out.store_line("%.6f %.6f %.3f" % [Time.get_unix_time_from_system(), t, vx])
	return false

var frames := 0
func _process(_delta):
	var now := Time.get_unix_time_from_system()
	if role == "client" and clock.is_synchronized() and now - start_wall > 4.0:
		# per frame: estimated server time, then for every object that is in range its error
		var t := clock.get_server_time() - 0.2
		var sum := 0.0
		var n := 0
		var worst := 0.0
		for i in count:
			var e: Node2D = entities[i]
			if e.get("seen") != true:
				continue
			var err := e.position.distance_to(pos_at(i, t))
			# Moving objects in range are updated every 50 ms, standing ones once a second.
			if now - float(e.get("last_seen")) < (0.4 if i % 2 == 0 else 2.5):
				sum += err
				worst = max(worst, err)
				n += 1
		if n > 0:
			out.store_line("%.6f %d %.4f %.4f" % [now, n, sum / n, worst])
	if now - start_wall > seconds:
		var st := repl.get_statistics()
		if role == "client":
			print("client stats ", st)
		else:
			print("server stats ", st, " per second: ", st.bytes_sent / seconds, " B/s")
		out.flush()
		quit()
	return false
