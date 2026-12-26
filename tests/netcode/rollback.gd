extends SceneTree
# NetRollback test, one process: --role=server|client. Arguments after "--": --role= --port= --latency= --jitter= --loss= --seconds=
# Both computers play the fight of rollback_rules.gd with rollback. In the end the state of a frame that is long confirmed is
# compared with a replay made from the pure input function: it must be exactly the same on both computers.

var args := {}
var role := "server"
var seconds := 15.0
var clock: NetClock
var rb: NetRollback
var rules: Node
var sim: NetSimulatedPeer
var started := false
var start_wall := 0.0
var desyncs := 0

func _initialize():
	for a in OS.get_cmdline_user_args():
		var kv = a.trim_prefix("--").split("=")
		args[kv[0]] = kv[1] if kv.size() > 1 else "1"
	role = args.get("role", "server")
	seconds = float(args.get("seconds", "15"))
	Engine.max_fps = 60
	Engine.physics_ticks_per_second = 60
	var g := Node.new()
	g.name = "Game"
	root.add_child(g)
	clock = NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60
	clock.lead_ticks = 0   # rollback needs the same frame on every computer, not a client that runs ahead
	g.add_child(clock)
	rules = Node.new()
	rules.name = "Rules"
	rules.set_script(load("res://rollback_rules.gd"))
	g.add_child(rules)
	rb = NetRollback.new()
	rb.name = "Rollback"
	rb.target_path = NodePath("../Rules")
	rb.input_delay = 2
	rules.rb = rb
	g.add_child(rb)
	rb.desync_detected.connect(func(fr): desyncs += 1; print(role, " DESYNC at frame ", fr))
	rb.started.connect(func():
		started = true
		rules.setup(Array(rb.get_players())))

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
	start_wall = Time.get_unix_time_from_system()
	if role == "server":
		get_multiplayer().peer_connected.connect(func(_id): _begin_when_ready())

func _begin_when_ready():
	await create_timer(1.5).timeout   # give the client's clock time to settle
	rb.start(1.0)

var physics_frames := 0
func _physics_process(_delta):
	physics_frames += 1
	# --stall=MS: this computer's frame takes that long about once a second (a busy machine).
	if args.has("stall") and physics_frames % 61 == 0:
		OS.delay_msec(int(args.stall))
	return false

func _process(_delta):
	if Time.get_unix_time_from_system() - start_wall > seconds:
		var st := rb.get_statistics()
		var check_frame: int = maxi(rb.get_confirmed_frame() - 20, 1)
		var mine: int = rules.played.get(check_frame, 0)
		var truth: int = rules.replay(check_frame)
		print("%s frames=%d rollbacks=%d resimulated=%d max_depth=%d stalled=%d desyncs=%d rejected=%d | frame %d: played %d replay %d -> %s" % [role, st.frame, st.rollbacks, st.resimulated_frames, st.max_rollback_depth, st.stalled_frames, desyncs, st.rejected_packets, check_frame, mine, truth, "SAME" if mine == truth else "DIFFERENT"])
		quit()
	return false
