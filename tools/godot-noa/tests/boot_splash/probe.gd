extends Node
## Autoload: prints when the game really starts so a test can compare it with the splash log.

func _init() -> void:
	printerr("PROBE autoload _init at %d ms" % Time.get_ticks_msec())


func _ready() -> void:
	printerr("PROBE autoload _ready at %d ms" % Time.get_ticks_msec())
