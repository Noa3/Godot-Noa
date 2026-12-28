extends SceneTree
# NetLagCompensator test, one process: --role=server|client.
# Arguments after "--": --role= --port= --latency= --jitter= --loss= --seconds= --out=
# A bot (circle, radius 20) runs back and forth on the server at up to 240 px/s and is sent to the client at 20 Hz. The client sees it
# through a NetInterpolator (0.1 s behind), and every 0.2 s shoots from straight above the bot's SHOWN position, so every shot is a
# perfect hit in the shooter's eyes. The server tests each shot twice: rewound to what the shooter saw, and against the present.

var args := {}
var role := "server"
var seconds := 15.0
var clock: NetClock
var repl: NetReplicator
var lag: NetLagCompensator
var bot: Node2D
var out: FileAccess
var start_wall := 0.0
var sim: NetSimulatedPeer
var registered := false
var last_shot := 0.0
var shots := 0
var hits_rewound := 0
var hits_now := 0
var rewound_sum := 0
var rejected := 0

func bot_x(t: float) -> float:
	return 300.0 * sin(0.9 * t)

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "15"))
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60
	game.add_child(clock)
	repl = NetReplicator.new()
	repl.name = "Repl"
	var schema := NetStateSchema.new()
	schema.add_vector2("position", -2000, 2000, 16)
	repl.schema = schema
	repl.properties = PackedStringArray(["position"])
	repl.send_rate = 20
	game.add_child(repl)
	bot = Node2D.new()
	bot.name = "Bot"
	game.add_child(bot)
	if role == "client":
		var ip := NetInterpolator.new()
		ip.name = "Interp"
		ip.interpolation_delay = 0.1
		bot.add_child(ip)
	lag = NetLagCompensator.new()
	lag.name = "Lag"
	lag.view_delay = 0.1
	game.add_child(lag)
	lag.add_hitbox(bot, "body", NetLagCompensator.SHAPE_SPHERE, Vector3(20, 0, 0))
	lag.shot_resolved.connect(_on_shot)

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
	out = FileAccess.open(args.get("out", "/tmp/lag_%s.log" % role), FileAccess.WRITE)
	start_wall = Time.get_unix_time_from_system()

func _on_shot(_peer: int, result: Dictionary):
	if not result.valid:
		rejected += 1
		return
	shots += 1
	rewound_sum += result.rewound_ticks
	if result.hit:
		hits_rewound += 1
	# The same shot against where the bot is right now (what a server without lag compensation would do).
	if lag.raycast(result.origin, result.direction, result.max_distance, -1).hit:
		hits_now += 1

func _physics_process(_delta):
	if not registered:
		registered = true
		repl.register_entity(bot)
	if role == "server":
		bot.position = Vector2(bot_x(clock.get_server_time()), 0)
	return false

func _process(_delta):
	var now := Time.get_unix_time_from_system()
	if role == "client" and clock.is_synchronized() and now - start_wall > 4.0 and now - last_shot > 0.2:
		last_shot = now
		lag.fire(Vector2(bot.position.x, -200), Vector2(0, 1), 1000.0)
	if now - start_wall > seconds:
		if role == "server":
			print("server shots=%d rewound_hits=%d present_hits=%d rejected=%d mean_rewind_ticks=%.1f stats=%s" % [shots, hits_rewound, hits_now, rejected, float(rewound_sum) / max(shots, 1), lag.get_statistics()])
		else:
			print("client rtt=%.3f" % clock.get_rtt())
		quit()
	return false
