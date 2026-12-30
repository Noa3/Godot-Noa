extends UIDocument

# Builds on the UXML file: the buttons are found by name, like root.Q<Button>("more") in Unity.
var count := 0

func _ready() -> void:
	var root := get_root_visual_element()
	root.query("#more").pressed.connect(_add_card)
	root.query("#clear").pressed.connect(_clear)
	root.query("#dark").toggled.connect(_set_dark)

func _add_card() -> void:
	count += 1
	var cards := get_root_visual_element().query("#cards") # ScrollView content container is inside
	var content := cards.get_child(0) as Control
	var card := VisualElement.new()
	card.classes = PackedStringArray(["card"])
	var label := Label.new()
	label.text = "Card %d" % count
	card.add_child(label)
	content.add_child(card)
	card.refresh_styles()
	get_root_visual_element().query("#status").text = "%d cards" % count

func _clear() -> void:
	var content := get_root_visual_element().query("#cards").get_child(0) as Control
	for c in content.get_children():
		c.queue_free()
	count = 0
	get_root_visual_element().query("#status").text = "Ready"

func _set_dark(on: bool) -> void:
	var window := get_root_visual_element().query("#window") as VisualElement
	window.set_style_property("background-color", "#1f1f1f" if on else "#e8e8e8")
