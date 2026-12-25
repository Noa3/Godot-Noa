extends SceneTree
## Zweiter Testschritt, nach `godot --headless --import` (Bilder muessen importiert sein):
## Zeigt die importierte Karte an und prueft, dass das Event sein Figurenbild bekommt.
func _initialize() -> void:
	var scene := load("res://rpgmaker_import/TestGame/maps/Map001_Dorf.tscn") as PackedScene
	var root := scene.instantiate()
	get_root().add_child(root)
	await process_frame
	var ev := root.get_node("Events").get_child(0)
	var sprite := ev.get_node_or_null("Figur") as Sprite2D
	var ok := sprite != null
	if ok:
		# Actor1.png ist 576x384: 12x8 Bilder je 48x48; Figur 2 -> Spalte 2 Reihe 0 -> x = 2*3*48 + 1*48
		print("region ", sprite.region_rect, " pos ", sprite.position)
		ok = sprite.region_rect == Rect2(2 * 3 * 48 + 48, 0, 48, 48)
	print("Figurbild angezeigt: ", "ok" if ok else "FAIL")
	quit(0 if ok else 1)
