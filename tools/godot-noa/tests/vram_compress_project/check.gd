extends Node

func _ready() -> void:
	# The names are put together so that this script does not mention a file name, which would keep that file as it is.
	for stem in ["colour", "noisy", "odd", "normal", "rough", "excluded", "node_use", "sky"]:
		var n: String = stem + (".hdr" if stem == "sky" else ".png")
		var tex: Texture2D = load("res://" + n)
		var img := tex.get_image()
		print("RESULT %s compressed=%s format=%d size=%dx%d image=%dx%d" % [n, str(img.is_compressed()), img.get_format(), tex.get_width(), tex.get_height(), img.get_width(), img.get_height()])
	get_tree().quit()
