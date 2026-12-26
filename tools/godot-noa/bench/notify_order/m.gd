extends Node
func _ready():
	var c = load("res://c.gd").new()
	var d = load("res://d.gd").new()
	add_child(c)
	add_child(d)
	c.set_process(true)
	await get_tree().process_frame
	await get_tree().process_frame
	c.free()
	d.free()
	get_tree().quit()
