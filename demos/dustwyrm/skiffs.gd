extends Node3D
## A few flapping sky skiffs that circle over the arena. Pure scenery.

const Models = preload("res://models.gd")
const Terrain = preload("res://terrain.gd")

const COUNT := 4

var skiffs: Array = []


func setup() -> void:
	var body := Models.build_skiff_body()
	var wl := Models.build_skiff_wing(-1.0)
	var wr := Models.build_skiff_wing(1.0)
	var mat := StandardMaterial3D.new()
	mat.vertex_color_use_as_albedo = true
	mat.roughness = 0.7
	mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	for i in COUNT:
		var root := Node3D.new()
		add_child(root)
		var b := MeshInstance3D.new()
		b.mesh = body
		b.material_override = mat
		root.add_child(b)
		var left := Node3D.new()
		left.position = Vector3(-0.55, 0.2, -0.2)
		var lm := MeshInstance3D.new()
		lm.mesh = wl
		lm.material_override = mat
		left.add_child(lm)
		root.add_child(left)
		var right := Node3D.new()
		right.position = Vector3(0.55, 0.2, -0.2)
		var rm := MeshInstance3D.new()
		rm.mesh = wr
		rm.material_override = mat
		right.add_child(rm)
		root.add_child(right)
		var s := 1.6
		root.scale = Vector3(s, s, s)
		skiffs.append({
			"root": root, "l": left, "r": right,
			"phase": i * TAU / COUNT, "rad": 130.0 + i * 38.0, "speed": 0.16 + 0.03 * i, "alt": 55.0 + i * 12.0,
			"dir": 1.0 if i % 2 == 0 else -1.0,
		})


func update(dt: float, t: float, center: Vector3) -> void:
	for s in skiffs:
		var a: float = s.phase + t * s.speed * s.dir
		var c := Vector3(center.x, 0, center.z)
		var p: Vector3 = c + Vector3(cos(a), 0, sin(a)) * float(s.rad)
		p.y = Terrain.height(p.x, p.z) + float(s.alt) + sin(t * 0.7 + float(s.phase)) * 4.0
		var tang: Vector3 = Vector3(-sin(a), 0, cos(a)) * float(s.dir)
		var root: Node3D = s.root
		root.global_position = p
		root.look_at(p + tang * 10.0 + Vector3(0, sin(t * 0.7 + s.phase) * 0.5, 0), Vector3.UP)
		root.rotate_object_local(Vector3(0, 0, 1), -0.35 * s.dir)
		var flap := sin(t * 11.0 + s.phase) * 0.55
		s.l.rotation = Vector3(0, 0, -flap)
		s.r.rotation = Vector3(0, 0, flap)
