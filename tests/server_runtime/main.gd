extends Node
# Test game for tests/server_runtime/run_test.sh. Every line the script checks starts with "TEST".

var stubborn := false


func _ready() -> void:
	ServerRuntime.declare_option("port", 7777, "UDP port")
	ServerRuntime.declare_option("max_players", 16, "Player limit")
	ServerRuntime.declare_option("password", "", "Join password")
	ServerRuntime.declare_option("stubborn", false, "Test: never quits by itself")
	stubborn = ServerRuntime.get_option("stubborn")
	print("TEST running=", ServerRuntime.is_running())
	print("TEST port=", ServerRuntime.get_option("port"), " from ", ServerRuntime.get_option_source("port"))
	print("TEST max_players=", ServerRuntime.get_option("max_players"), " from ", ServerRuntime.get_option_source("max_players"))
	ServerRuntime.shutdown_requested.connect(func(reason: String, code: int) -> void:
		print("TEST shutdown_requested reason=", reason, " code=", code))
	ServerRuntime.log("info", "test line", {"id": 4})
	ServerRuntime.register_command("say", _on_say, "Tells all players something.", "say <text>")
	if stubborn:
		get_tree().auto_accept_quit = false
	var peer := ENetMultiplayerPeer.new()
	var err := peer.create_server(ServerRuntime.get_option("port"), ServerRuntime.get_option("max_players"))
	print("TEST server_created=", err == OK)
	multiplayer.multiplayer_peer = peer


func _on_say(args: PackedStringArray) -> String:
	print("TEST say=", " ".join(args))
	return "ok"


func _notification(what: int) -> void:
	if what == NOTIFICATION_WM_CLOSE_REQUEST:
		print("TEST close_request")
