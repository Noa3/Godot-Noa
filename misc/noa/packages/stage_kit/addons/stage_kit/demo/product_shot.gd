extends SceneTree
## Product shot: gold knot, real glass, car paint, studio light, bloom. Run it with
##   godotn --path <project> --script res://addons/stage_kit/demo/product_shot.gd

var knot: MeshInstance3D
var spark: MeshInstance3D
var time := 0.0


func _initialize() -> void:
	Stage.look(root, "studio")
	Stage.camera(root, Vector3(0, 2.2, 9.5), Vector3(0, 1.0, 0), 32.0)
	Stage.ground(root)
	Stage.spot(root, Vector3(-5, 9, 6), Vector3(0, 1, 0), 60.0)
	Stage.sun(root, 20.0, 135.0, 1.2, false).light_color = Color(0.42, 0.65, 1.0)
	knot = Stage.add(root, Stage.mesh("torus_knot", {"radius": 0.7, "tube": 0.24}), Stage.material("gold"), Vector3(-2.6, 1.2, 0))
	Stage.add(root, Stage.mesh("sphere"), Stage.material("glass"), Vector3(0, 1, 0))
	Stage.add(root, Stage.mesh("sphere"), Stage.material("clearcoat", {"color": Color(0.42, 0.01, 0.04)}), Vector3(2.6, 1, 0))
	spark = Stage.add(root, Stage.mesh("sphere", {"radius": 0.35}), Stage.material("emissive", {"color": Color(0.2, 0.84, 1.0), "energy": 1.1}), Vector3(0, 0.35, 1.7))


func _process(delta: float) -> bool:
	time += delta
	knot.rotation = Vector3(time * 0.4, time * 0.6, 0.0)
	spark.position.y = 0.45 + sin(time * 2.0) * 0.1
	return false
