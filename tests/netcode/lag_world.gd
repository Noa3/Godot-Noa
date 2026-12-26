extends SceneTree
# NetLagCompensator with exact world positions (needs the module large_world). One process, no network.
# A target stands 40 million units from the origin; the shooter is 300 units away. The target moves 1 unit per tick.
# The ray is a 3D ray in a frame around the shooter, so nothing is lost to float32 rounding.

class Target extends Node3D:
	var world_position

var done := false

func _process(_delta):
	if done:
		return false
	done = true
	run()
	return false

func run():
	if not ClassDB.class_exists("WorldPosition"):
		print("SKIP: this build has no WorldPosition")
		quit()
		return
	root.add_child(Node.new())
	var lag := NetLagCompensator.new()
	root.add_child(lag)
	var t := Target.new()
	root.add_child(t)
	t.world_position = WorldPosition.from_doubles(40000000.0, 0.0, 0.0)
	lag.register_target(t, "world_position")
	lag.add_hitbox(t, "body", NetLagCompensator.SHAPE_SPHERE, Vector3(1, 0, 0))
	# Ticks 10..14: the target moves along +X by 1 unit per tick, in exact world coordinates.
	for tick in range(10, 15):
		t.world_position = WorldPosition.from_doubles(40000000.0 + (tick - 10), 0.0, 0.0)
		lag.record_frame(tick)
	var fails := 0
	# The shooter stands 300 units to the left of the target's place at tick 12 and shoots along +X.
	var shooter := WorldPosition.from_doubles(40000000.0 + 2 - 300.0, 0.0, 0.0)
	var r: Dictionary = lag.raycast(shooter, Vector3(1, 0, 0), 1000.0, 12)
	if not r.hit or absf(r.distance - 299.0) > 0.001:
		print("FAIL: tick 12 hit=%s distance=%s" % [r.hit, r.get("distance")]); fails += 1
	else:
		print("ok: tick 12 hit at distance %.4f; hit position cell/offset: %s %s" % [r.distance, r.position.cell, r.position.offset])
	# Aimed at where the target was at tick 10 (2 units behind): too late for the same aim at tick 14, a hit at tick 10.
	var r10: Dictionary = lag.raycast(WorldPosition.from_doubles(40000000.0 - 300.0, 3.0, 0.0), Vector3(1, 0, 0), 1000.0, 10)
	var r14: Dictionary = lag.raycast(WorldPosition.from_doubles(40000000.0 - 300.0, 3.0, 0.0), Vector3(1, 0, 0), 1000.0, 14)
	# 3 units off to the side with radius 1: a miss in both. Move the aim down to y = 0.9 for the real comparison.
	if r10.hit or r14.hit:
		print("FAIL: off-axis shot hit"); fails += 1
	var a10: Dictionary = lag.raycast(WorldPosition.from_doubles(40000000.0 - 300.0, 0.9, 0.0), Vector3(1, 0, 0), 1000.0, 10)
	if not a10.hit:
		print("FAIL: tick 10 off-centre shot missed"); fails += 1
	var a14: Dictionary = lag.raycast(WorldPosition.from_doubles(40000000.0 - 300.0, 0.9, 0.0), Vector3(1, 0, 0), 1000.0, 14)
	if not a14.hit:
		print("FAIL: tick 14 off-centre shot missed"); fails += 1
	# Exactness: the distance difference between tick 10 and tick 14 must be exactly 4, which float32 cannot show at 4e7.
	if absf((a14.distance - a10.distance) - 4.0) > 0.01:
		print("FAIL: distance difference %s" % (a14.distance - a10.distance)); fails += 1
	else:
		print("ok: distance difference between tick 10 and 14 is %.4f (exact 4)" % (a14.distance - a10.distance))
	print("RESULT: %s" % ("PASS" if fails == 0 else "FAIL (%d)" % fails))
	quit()
