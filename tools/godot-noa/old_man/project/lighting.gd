class_name OldManLighting
extends RefCounted
## Three lightings. Each returns the nodes it created (added under `root`) and sets the environment.
## Units: the engine's light energy, tuned by eye on the PC. Head centre is about (0, 0.79, 0.05).

static func _area(root: Node3D, pos: Vector3, target: Vector3, size: Vector2, energy: float, color: Color, show_surface := true) -> AreaLight3D:
	var l := AreaLight3D.new()
	l.area_size = size
	l.light_energy = energy
	l.light_color = color
	l.shadow_enabled = true
	if "area_show_surface" in l:
		l.area_show_surface = show_surface
	root.add_child(l)
	l.look_at_from_position(pos, target, Vector3.UP)
	return l

static func apply(kind: String, root: Node3D, env: Environment, exposure: float) -> void:
	var c := Vector3(0.0, 0.79, 0.05)
	match kind:
		"studio":
			# Rembrandt-style: large softbox key upper left, small fill right, hair/rim light from behind right.
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0.035, 0.035, 0.04)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.5, 0.52, 0.58)
			env.ambient_light_energy = 0.03
			_area(root, Vector3(-0.85, 1.25, 1.0), c, Vector2(0.9, 0.6), 22.0, Color(1.0, 0.96, 0.9))
			_area(root, Vector3(0.95, 0.85, 0.9), c, Vector2(0.5, 0.5), 5.0, Color(0.85, 0.92, 1.0))
			_area(root, Vector3(0.7, 1.1, -0.8), c, Vector2(0.15, 0.7), 40.0, Color(1.0, 1.0, 1.0))
		"portrait":
			# Low-key character portrait: one hard-ish softbox high on the left, almost black fill, a thin hair light behind.
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0.016, 0.018, 0.024)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.5, 0.5, 0.55)
			env.ambient_light_energy = 0.0004
			# Energies are calibrated for --exposure=1.0 (first guesses were 8x too bright; round 2 at 2.7 was still about 2x too bright for a low-key look).
			_area(root, Vector3(-0.75, 1.2, 0.85), c, Vector2(0.45, 0.45), 1.6, Color(1.0, 0.95, 0.88))
			_area(root, Vector3(0.9, 0.7, 0.8), c, Vector2(0.6, 0.6), 0.0, Color(0.8, 0.88, 1.0), false)
			_area(root, Vector3(-0.5, 1.15, -0.8), c, Vector2(0.2, 0.5), 1.1, Color(1.0, 1.0, 1.0), false)   # back light: its surface must not show behind the head in the three-quarter view
		"portrait_soft":
			# Same low-key room as "portrait", but a larger softbox a little higher and a weak frontal fill (for the frontal view).
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0.016, 0.018, 0.024)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.5, 0.5, 0.55)
			env.ambient_light_energy = 0.0004
			_area(root, Vector3(-0.70, 1.40, 0.85), c, Vector2(0.95, 0.95), 2.6, Color(1.0, 0.95, 0.88))
			_area(root, Vector3(0.55, 0.88, 1.0), c, Vector2(1.1, 1.1), 0.22, Color(0.8, 0.88, 1.0), false)
			_area(root, Vector3(-0.5, 1.15, -0.8), c, Vector2(0.2, 0.5), 1.1, Color(1.0, 1.0, 1.0), false)
		"window":
			# Overcast daylight through a tall window on the left, a dim room, warm bounce from the right.
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0.06, 0.055, 0.05)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.9, 0.82, 0.74)
			env.ambient_light_energy = 0.05
			_area(root, Vector3(-1.1, 0.95, 0.5), c, Vector2(0.9, 1.5), 16.0, Color(0.86, 0.93, 1.0))
			_area(root, Vector3(0.9, 0.7, 0.8), c, Vector2(0.8, 0.8), 1.2, Color(1.0, 0.78, 0.55), false)
		"lamp":
			# Night, one warm table lamp low on the left, a cool faint window rim from behind right.
			env.background_mode = Environment.BG_COLOR
			env.background_color = Color(0.012, 0.014, 0.02)
			env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
			env.ambient_light_color = Color(0.3, 0.35, 0.5)
			env.ambient_light_energy = 0.01
			_area(root, Vector3(-0.6, 0.62, 0.7), c, Vector2(0.18, 0.18), 5.0, Color(1.0, 0.62, 0.3))
			_area(root, Vector3(0.9, 1.0, -0.6), c, Vector2(0.4, 1.0), 4.0, Color(0.55, 0.7, 1.0), false)
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	# studio/window/lamp light energies were written for exposure ~0.09 (round 4: blown out at 1.0); portrait is already calibrated
	env.tonemap_exposure = exposure * (1.0 if kind.begins_with("portrait") else 0.09)
