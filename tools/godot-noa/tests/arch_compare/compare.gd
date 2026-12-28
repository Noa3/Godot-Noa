extends SceneTree
# Prints one value or hash per area. The same script runs on every processor type (x86_64, arm64); the lines must be equal.
# Use tools/godot-noa/test_arch_compare.py to run it and compare.
func h(v) -> String:
	return str(hash(v))
func fl(n: int, seed_: int) -> PackedFloat32Array:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_
	var a := PackedFloat32Array()
	a.resize(n)
	for i in n:
		a[i] = rng.randf_range(-50.0, 50.0)
	return a
func v3(n: int, seed_: int) -> PackedVector3Array:
	var f := fl(n * 3, seed_)
	var a := PackedVector3Array()
	a.resize(n)
	for i in n:
		a[i] = Vector3(f[i * 3], f[i * 3 + 1], f[i * 3 + 2])
	return a
func _init():
	print("arch ", Engine.get_architecture_name())
	var a := fl(100003, 1)
	var b := fl(100003, 2)
	var c := fl(100003, 3)
	var pm = PackedMath
	print("pm.add ", h(pm.add(a, b)))
	print("pm.mul_add ", h(pm.mul_add(a, b, c)))
	print("pm.lerp ", h(pm.lerp(a, b, 0.37)))
	print("pm.clamp ", h(pm.clamp(a, -10.0, 12.5)))
	print("pm.sqrt ", h(pm.sqrt(pm.abs(a))))
	print("pm.sum ", pm.sum(a), " ", pm.dot(a, b))
	var p := v3(50021, 5)
	var q := v3(50021, 6)
	var t := Transform3D(Basis(Vector3(0.3, 1.2, -0.4).normalized(), 0.77), Vector3(3, -2, 9))
	print("pm.vec3_normalize ", h(pm.vec3_normalize(p)))
	print("pm.vec3_transform ", h(pm.vec3_transform(p, t)))
	print("pm.vec3_cross ", h(pm.vec3_cross(p, q)))
	print("pm.vec3_distance_to ", h(pm.vec3_distance_to(p, Vector3(1, 2, 3))))
	# Threads: different thread counts must give the same bytes
	pm.parallel_threshold = 1000
	print("pm.parallel ", h(pm.vec3_transform(p, t)), " ", pm.sum(a))
	# Math in script: libm functions
	var s := 0.0
	for i in 20000:
		var x := float(i) * 0.013
		s += sin(x) * cos(x * 1.7) + sqrt(absf(x)) + atan2(x, 3.0) + exp(-x * 0.01) + pow(x + 1.0, 0.37) + log(x + 2.0)
	print("libm ", s)
	# Noise and Curve baking, rng
	var n := FastNoiseLite.new()
	n.seed = 7
	var ns := 0.0
	for i in 2000:
		ns += n.get_noise_2d(i * 0.37, i * 0.11) + n.get_noise_3d(i * 0.2, i * 0.3, i * 0.4)
	print("noise ", ns)
	var cv := Curve3D.new()
	cv.add_point(Vector3(0, 0, 0), Vector3(), Vector3(1, 2, 0))
	cv.add_point(Vector3(5, 3, 1), Vector3(-1, 0, 2), Vector3(1, 1, 1))
	cv.add_point(Vector3(9, -2, 4), Vector3(-2, 1, 0), Vector3())
	print("curve ", h(cv.get_baked_points()), " ", cv.get_baked_length())
	# Physics: bodies dropping on a plane with GodotPhysics, fixed steps
	var flo := StaticBody3D.new()
	var fs := CollisionShape3D.new()
	fs.shape = WorldBoundaryShape3D.new()
	flo.add_child(fs)
	root.add_child(flo)
	var bodies: Array[RigidBody3D] = []
	for i in 40:
		var bd := RigidBody3D.new()
		var cs := CollisionShape3D.new()
		if i % 2 == 0:
			cs.shape = SphereShape3D.new()
			cs.shape.radius = 0.5
		else:
			cs.shape = BoxShape3D.new()
		bd.add_child(cs)
		bd.transform = Transform3D(Basis(Vector3(1, 0.3, 0.2).normalized(), i * 0.4), Vector3(float(i % 5) * 0.9, 1.0 + float(i) * 0.7, float(i % 3) * 0.8))
		root.add_child(bd)
		bodies.append(bd)
	for step in 300:
		await physics_frame
	var acc := PackedVector3Array()
	for bd in bodies:
		acc.append(bd.global_position)
	print("physics ", h(acc), " ", bodies[7].global_position)
	quit()
