# Imports Assets/Fx/Particles.unity (five particle systems) and takes three screenshots.
# Run in an editor build (the importer is editor only):
#   godot --headless --import --path tests/unity_particles_import
#   godot --path tests/unity_particles_import res://test.tscn -- --out=/tmp/ptest
extends Node3D

var t := 0.0
var shots := [1.2, 2.4, 3.6]
var idx := 0
var out := "/tmp/ptest_out"

func _ready():
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.08, 0.08, 0.1)
	var we := WorldEnvironment.new(); we.environment = env; add_child(we)
	var scene: PackedScene = load("res://Assets/Fx/Particles.unity")
	if scene == null:
		print("LOAD FAILED"); get_tree().quit(1); return
	var root := scene.instantiate()
	add_child(root)
	_dump(root, 0)
	var cam := Camera3D.new()
	cam.position = Vector3(0, 2.2, 9)
	add_child(cam)
	cam.look_at(Vector3(0, 2.0, 0))
	cam.fov = 60

func _dump(n: Node, d: int):
	var s := "  ".repeat(d) + n.name + " [" + n.get_class() + "]"
	if n is GPUParticles3D:
		var g := n as GPUParticles3D
		s += " amount=%d life=%.2f local=%s" % [g.amount, g.lifetime, g.local_coords]
		if n.get_class() == "ParticleSystem3D":
			s += " rate=%s bursts=%d dur=%s" % [n.get("rate_over_time"), n.get("bursts").size(), n.get("duration")]
	print(s)
	for c in n.get_children():
		_dump(c, d + 1)

func _process(dt):
	t += dt
	if idx < shots.size() and t >= shots[idx]:
		get_viewport().get_texture().get_image().save_png("%s_%d.png" % [out, idx])
		print("shot ", idx, " at ", t)
		idx += 1
		if idx >= shots.size():
			get_tree().quit()
