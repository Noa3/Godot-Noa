extends CanvasLayer
## Shows the controls, the gem counter and the message at the end of the level.

@onready var _hint: Label = $Hint
@onready var _gem_count: Label = $GemCount
@onready var _message: Label = $Message

var _total := 0
var _collected := 0


func _ready() -> void:
	_hint.text = "A / D or arrows: move    Space or W: jump (hold for higher)"
	for gem in get_tree().get_nodes_in_group("gems"):
		_total += 1
		gem.collected.connect(_on_gem_collected)
	for goal in get_tree().get_nodes_in_group("goal"):
		goal.reached.connect(_on_goal_reached)
	_update_gem_count()


func _on_gem_collected() -> void:
	_collected += 1
	_update_gem_count()


func _update_gem_count() -> void:
	_gem_count.text = "Gems: %d / %d" % [_collected, _total]


func _on_goal_reached() -> void:
	_message.text = "You made it!\nGems: %d / %d" % [_collected, _total]
	_message.show()
