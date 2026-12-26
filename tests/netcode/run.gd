extends SceneTree
# Netcode test, one process: --server or --client.
# Arguments after "--": --role=server|client --port=N --mode=raw|interp --latency=S --jitter=S --loss=R --seconds=N --out=FILE
# The server moves one object along a known path and replicates it at 10 Hz. The client shows it, either as
# received (raw) or through a NetInterpolator (interp), and writes one line per frame to a file.

var args := {}
var game: Node
var clock: NetClock
var ent: Node2D
var sync_node: MultiplayerSynchronizer
var interp: NetInterpolator
var out: FileAccess
var start_wall := 0.0
var role := "server"
var seconds := 15.0
var sim: NetSimulatedPeer

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "15"))
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var port := int(args.get("port", "27015"))

	game = Node.new()
	game.name = "Game"
	root.add_child(game)
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 30
	game.add_child(clock)
	ent = Node2D.new()
	ent.name = "Ent"
	ent.set_script(load("res://entity.gd"))
	game.add_child(ent)
	sync_node = MultiplayerSynchronizer.new()
	sync_node.name = "Sync"
	var cfg := SceneReplicationConfig.new()
	for p in [".:position", ".:rotation", ".:t"]:
		cfg.add_property(NodePath(p))
		cfg.property_set_spawn(NodePath(p), false)
		cfg.property_set_replication_mode(NodePath(p), SceneReplicationConfig.REPLICATION_MODE_ALWAYS)
	sync_node.root_path = NodePath("..")
	sync_node.replication_config = cfg
	sync_node.replication_interval = 0.1
	ent.add_child(sync_node)

	var enet := ENetMultiplayerPeer.new()
	if role == "server":
		enet.create_server(port, 4)
	else:
		enet.create_client("127.0.0.1", port)
	var peer: MultiplayerPeer = enet
	if float(args.get("latency", "0")) > 0.0 or float(args.get("loss", "0")) > 0.0 or float(args.get("jitter", "0")) > 0.0:
		sim = NetSimulatedPeer.new()
		sim.peer = enet
		sim.latency = float(args.get("latency", "0"))
		sim.jitter = float(args.get("jitter", "0"))
		sim.loss = float(args.get("loss", "0"))
		sim.set_random_seed(7 if role == "server" else 11)
		peer = sim
	get_multiplayer().multiplayer_peer = peer

	if role == "client" and args.get("mode", "raw") == "interp":
		interp = NetInterpolator.new()
		interp.name = "Interp"
		var props := PackedStringArray(["position", "rotation", "t"])
		interp.properties = props
		interp.angle_properties = PackedStringArray(["rotation"])
		interp.synchronizer_path = NodePath("../Sync")
		interp.interpolation_delay = float(args.get("delay", "0.2"))
		ent.add_child(interp)
	out = FileAccess.open(args.get("out", "/tmp/netcode_%s.log" % role), FileAccess.WRITE)
	start_wall = Time.get_unix_time_from_system()

var last_pos := Vector2.ZERO
func _physics_process(_delta):
	if role == "server":
		var t := clock.get_server_time()
		ent.t = t
		ent.position = ent.path_at(t)
		ent.rotation = fposmod(t * 2.0, TAU) - PI
		out.store_line("%.6f %.6f" % [Time.get_unix_time_from_system(), t])
	return false

func _process(_delta):
	var now := Time.get_unix_time_from_system()
	if role == "client" and clock.is_synchronized():
		# wall, estimated server time, shown t, shown x, shown y, shown angle
		out.store_line("%.6f %.6f %.6f %.4f %.4f %.4f %d" % [now, clock.get_server_time(), ent.t, ent.position.x, ent.position.y, ent.rotation, clock.get_server_tick()])
	if now - start_wall > seconds:
		if role == "client":
			print("client done rtt=%.3f jitter=%.3f" % [clock.get_rtt(), clock.get_jitter()])
			if sim:
				print("sim ", sim.get_statistics())
		out.flush()
		quit()
	return false
