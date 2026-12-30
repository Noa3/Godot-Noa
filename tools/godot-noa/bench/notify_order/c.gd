extends "res://b.gd"
func _notification(w):
	if w in [10, 11, 13, 17, 12, 1, 3, 4, 5]:
		print("C ", w)
