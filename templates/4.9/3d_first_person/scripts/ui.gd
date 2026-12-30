extends CanvasLayer
## Controls hint, orb counter and a pause menu (Esc) with the graphics quality.
## This node keeps running while the game is paused (see "Process > Mode" in the Inspector).

@onready var _hint: Label = $Hint
@onready var _orb_count: Label = $OrbCount
@onready var _menu: Control = $PauseMenu
@onready var _quality: OptionButton = $PauseMenu/Center/Panel/Margin/VBox/QualityRow/Quality

var _total := 0
var _collected := 0


func _ready() -> void:
	_hint.text = "W A S D move   Space jump   Shift sprint   F flashlight   Mouse look   Esc menu\nCollect all orbs."
	for orb in get_tree().get_nodes_in_group("orbs"):
		_total += 1
		orb.collected.connect(_on_orb_collected)
	_update_orb_count()

	$PauseMenu/Center/Panel/Margin/VBox/Resume.pressed.connect(_set_paused.bind(false))
	$PauseMenu/Center/Panel/Margin/VBox/Quit.pressed.connect(get_tree().quit)

	# RenderQuality is the engine's graphics quality switch (Low to Ultra).
	if Engine.has_singleton("RenderQuality"):
		var quality = Engine.get_singleton("RenderQuality")
		for level in range(1, 5):
			_quality.add_item(quality.get_level_name(level), level)
		_quality.select(clampi(quality.level, 1, 4) - 1)
		_quality.item_selected.connect(func(index: int) -> void: quality.set_level(_quality.get_item_id(index)))
	else:
		$PauseMenu/Center/Panel/Margin/VBox/QualityRow.hide()


func _unhandled_input(event: InputEvent) -> void:
	if event.is_action_pressed("ui_cancel"):
		_set_paused(not get_tree().paused)


func _set_paused(paused: bool) -> void:
	get_tree().paused = paused
	_menu.visible = paused
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE if paused else Input.MOUSE_MODE_CAPTURED


func _on_orb_collected() -> void:
	_collected += 1
	_update_orb_count()


func _update_orb_count() -> void:
	if _collected >= _total and _total > 0:
		_orb_count.text = "All %d orbs collected!" % _total
	else:
		_orb_count.text = "Orbs: %d / %d" % [_collected, _total]
