extends SceneTree
## 150 000 glowing points in four spiral arms, a ring of 4 000 instanced rocks, a bright core.

const ARMS := 4
const RADIUS := 8.0

var cam: Camera3D
var rocks: MultiMeshInstance3D
var time := 0.0


func _initialize() -> void:
	Stage.look(root, "space")
	cam = Stage.camera(root, Vector3(0, 4.5, 9), Vector3.ZERO, 55.0)
	var rng := RandomNumberGenerator.new()
	rng.seed = 12345
	var positions := PackedVector3Array()
	var colors := PackedColorArray()
	var sizes := PackedFloat32Array()
	for i in 150000:
		var r := pow(rng.randf(), 1.6) * RADIUS
		var angle := float(i % ARMS) / ARMS * TAU + r * 1.1
		var spread := 0.12 * r + 0.05
		positions.append(Vector3(cos(angle) * r + _gauss(rng) * spread, _gauss(rng) * spread * 0.35 * (1.2 - r / RADIUS), sin(angle) * r + _gauss(rng) * spread))
		colors.append(Color("ffb36b").lerp(Color("4a7bff"), r / RADIUS))
		sizes.append(0.35 + rng.randf() * 1.4)
	Stage.points(root, positions, colors, sizes, {"spin": 0.12})
	Stage.add(root, Stage.mesh("sphere", {"radius": 0.35}), Stage.material("emissive", {"color": Color(1.0, 0.75, 0.45), "energy": 1.3}))
	Stage.point_light(root, Vector3.ZERO, Color(1.0, 0.75, 0.5), 14.0)
	rocks = Stage.scatter(root, Stage.mesh("icosphere", {"radius": 0.06, "detail": 0}), Stage.material("matte"), 4000, func(_i: int, r: RandomNumberGenerator) -> Dictionary:
		var angle := r.randf() * TAU
		var dist := 3.2 + _gauss(r) * 0.35
		return {"position": Vector3(cos(angle) * dist, _gauss(r) * 0.05, sin(angle) * dist),
				"rotation": Vector3(r.randf(), r.randf(), r.randf()) * 6.0, "scale": 0.5 + r.randf() * 1.6,
				"color": Color.from_hsv(0.08, 0.2, 0.45 + r.randf() * 0.3).srgb_to_linear()}, 7)


func _process(delta: float) -> bool:
	time += delta
	rocks.rotation.y = -time * 0.08
	Stage.orbit(cam, Vector3.ZERO, 9.0, 4.5, sin(time * 0.05) * 0.3)
	return false


func _gauss(rng: RandomNumberGenerator) -> float:
	return (rng.randf() + rng.randf() + rng.randf() + rng.randf() - 2.0) * 0.9
