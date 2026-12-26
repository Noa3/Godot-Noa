extends SceneTree
## Island from noise with a cloudy sky, shadows, aerial perspective and water.

const SIZE := 700.0


func _initialize() -> void:
	Stage.look(root, "day")
	Stage.camera(root, Vector3(-300, 26, 230), Vector3(0, 20, 0), 55.0)
	var noise := FastNoiseLite.new()
	noise.fractal_octaves = 6
	noise.frequency = 0.006
	Stage.terrain(root, SIZE, 220, func(x: float, z: float) -> float:
		var shore := 1.0 - (x * x + z * z) / pow(SIZE * 0.5, 2) * 1.1
		return pow(noise.get_noise_2d(x + 500.0, z + 500.0) * 0.5 + 0.5, 1.5) * 150.0 * maxf(0.0, shore) - 8.0,
		func(h: float) -> Color:
			var color := Color("c9b27a") if h < 1.5 else Color("2c6b14").lerp(Color("7a6a30"), h / 45.0) if h < 28.0 else Color("5a554e") if h < 62.0 else Color("f2f4f6")
			return color * randf_range(0.85, 1.15))
	Stage.water(root)
