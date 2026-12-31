extends Node
## Autoload RecorderCLI: starts an [OfflineRecorder] when the game is run with --write-movie and --record-*
## arguments (after "--"), so tests, scripts and MCP tools can record without any scene change:
## [codeblock]
## godot --path <project> --write-movie out/shot.png --fixed-fps 60 -- --record-size=1920x1080 --record-duration=15 --record-quit
## [/codeblock]
## See [method RecorderSettings.apply_arguments] for all arguments. Without --record-* arguments it does nothing.


func _ready() -> void:
	var args := OS.get_cmdline_user_args()
	var has_record_args := false
	for a in args:
		if a.begins_with("--record"):
			has_record_args = true
			break
	if not has_record_args:
		return
	var rec := OfflineRecorder.new()
	rec.name = "OfflineRecorder"
	rec.settings = RecorderSettings.new()
	rec.settings.apply_arguments(args)
	add_child(rec)
