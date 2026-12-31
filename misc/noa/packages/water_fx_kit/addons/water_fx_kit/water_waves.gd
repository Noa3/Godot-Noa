class_name WaterFxWaves
extends RefCounted
## The wave layers of a BBWater node as plain numbers, so that the compute shaders and the CPU see the same surface.
##
## BBWater builds up to four Gerstner layers from its properties. This class rebuilds the same layers from the
## properties, so nothing in the engine has to expose them. The test compares the result with BBWater.get_height_at().

const LAYERS := 4
const ANGLE_OFFSETS := [0.0, 0.35, -0.5, 0.9]
const LENGTH_FACTORS := [1.0, 0.62, 0.38, 0.23]
const AMPLITUDE_FACTORS := [1.0, 0.55, 0.3, 0.15]

## (direction x, direction z, wave number, amplitude) per layer.
var waves: Array[Vector4] = []
## (angular speed, steepness factor, 0, 0) per layer.
var extra: Array[Vector4] = []
var time := 0.0
var level := 0.0


static func is_water(node: Node) -> bool:
	return node != null and node.has_method("get_height_at") and node.get("wave_amplitude") != null


func read(water: Node3D) -> void:
	waves.clear()
	extra.clear()
	var count := clampi(int(water.get("wave_count")), 1, LAYERS)
	var base_angle := deg_to_rad(float(water.get("wave_direction")))
	var length: float = water.get("wave_length")
	var amplitude: float = water.get("wave_amplitude")
	var spread: float = water.get("wave_spread")
	var speed: float = water.get("wave_speed")
	var steepness: float = water.get("wave_steepness")
	for i in LAYERS:
		if i >= count:
			waves.append(Vector4(1, 0, 1, 0))
			extra.append(Vector4(0, 0, 0, 0))
			continue
		var angle: float = base_angle + ANGLE_OFFSETS[i] * spread
		var k := TAU / maxf(length * LENGTH_FACTORS[i], 0.05)
		var a: float = amplitude * AMPLITUDE_FACTORS[i]
		var omega := sqrt(9.81 * k) * speed
		var q := steepness / (k * a * count) if a > 0.0 else 0.0
		waves.append(Vector4(cos(angle), sin(angle), k, a))
		extra.append(Vector4(omega, q, 0, 0))
	time = float(water.get("wave_time"))
	level = water.global_position.y


## Sum of all amplitudes: the surface never leaves level +- this.
func max_height() -> float:
	var s := 0.0
	for w in waves:
		s += w.w
	return s


## Displacement of the surface point that started at lattice position x0 (world x and z).
func displacement(x0: Vector2) -> Vector3:
	var d := Vector3.ZERO
	for i in waves.size():
		var w := waves[i]
		if w.w <= 0.0:
			continue
		var f := w.z * (w.x * x0.x + w.y * x0.y) - extra[i].x * time
		var c := cos(f)
		d.x += extra[i].y * w.w * w.x * c
		d.z += extra[i].y * w.w * w.y * c
		d.y += w.w * sin(f)
	return d


## Height of the surface above a world position, found the way BBWater finds it.
func height_at(world_xz: Vector2) -> float:
	var p := world_xz
	for i in 4:
		var d := displacement(p)
		p = world_xz - Vector2(d.x, d.z)
	return level + displacement(p).y


## Velocity of the water surface above a world position (the orbital motion of the Gerstner layers).
func velocity_at(world_xz: Vector2) -> Vector3:
	var x0 := world_xz
	for i in 3:
		var d := displacement(x0)
		x0 = world_xz - Vector2(d.x, d.z)
	var v := Vector3.ZERO
	for i in waves.size():
		var w := waves[i]
		if w.w <= 0.0:
			continue
		var f := w.z * (w.x * x0.x + w.y * x0.y) - extra[i].x * time
		var s := sin(f)
		v.x += extra[i].y * w.w * extra[i].x * s * w.x
		v.z += extra[i].y * w.w * extra[i].x * s * w.y
		v.y -= w.w * extra[i].x * cos(f)
	return v


## The wave constants as the first eight vec4 of the shader parameter block.
func write_to(block: PackedFloat32Array) -> void:
	for i in LAYERS:
		var w := waves[i]
		block[i * 4] = w.x
		block[i * 4 + 1] = w.y
		block[i * 4 + 2] = w.z
		block[i * 4 + 3] = w.w
		var e := extra[i]
		block[(4 + i) * 4] = e.x
		block[(4 + i) * 4 + 1] = e.y
