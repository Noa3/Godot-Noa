extends SceneTree
# The server kicks the client after 3 s while a NetReplicator keeps sending. Nothing may print an error.
# Arguments after "--": --client, --port=, --force (kick at once: disconnect_peer(id, true), the peer is dropped without a signal)
var role := "server"
var port := 27777
var force := false
var start := 0.0
var kicked := false
var repl: NetReplicator
var node: Node2D
var registered := false

func _initialize():
	for a in OS.get_cmdline_user_args():
		if a == "--client":
			role = "client"
		elif a == "--force":
			force = true
		elif a.begins_with("--port="):
			port = int(a.trim_prefix("--port="))
	var game := Node.new()
	game.name = "Game"
	root.add_child(game)
	var clock := NetClock.new()
	clock.name = "NetClock"
	clock.tick_rate = 60
	clock.lead_ticks = -1
	game.add_child(clock)
	node = Node2D.new()
	node.name = "Thing"
	game.add_child(node)
	repl = NetReplicator.new()
	repl.name = "Repl"
	var s := NetStateSchema.new()
	s.add_vector2("position", -1000, 1000, 16)
	repl.schema = s
	repl.properties = PackedStringArray(["position"])
	repl.send_rate = 20
	game.add_child(repl)
	var e := ENetMultiplayerPeer.new()
	if role == "server":
		e.create_server(port, 4)
	else:
		e.create_client("127.0.0.1", port)
	get_multiplayer().multiplayer_peer = e
	start = Time.get_unix_time_from_system()

func _process(_d):
	if not registered:
		registered = true
		repl.register_entity(node, 1)
	var el := Time.get_unix_time_from_system() - start
	node.position = Vector2(sin(el), cos(el)) * 100.0
	if role == "server" and not kicked and el > 3.0 and get_multiplayer().get_peers().size() > 0:
		kicked = true
		print("server: kicking")
		(get_multiplayer().multiplayer_peer as ENetMultiplayerPeer).disconnect_peer(get_multiplayer().get_peers()[0], force)
	if el > 6.0:
		quit()
	return false
