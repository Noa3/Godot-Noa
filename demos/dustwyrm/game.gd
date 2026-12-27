extends Node
## The simulation: worms, bots, eating, collisions, deaths and respawns.

const Terrain = preload("res://terrain.gd")
const Worm = preload("res://worm.gd")

signal worm_killed(victim: Worm, killer: Worm, reason: String)
signal food_eaten(worm: Worm, amount: float)
signal worm_landed(worm: Worm, impact: float)
signal worm_added(worm: Worm)
signal worm_removed(worm: Worm)

const ARENA_R := 440.0
const CELL := 14.0
const GRID_N := 64
const TICK := 0.05

const NAMES := [
	"Sahra", "Kell", "Dunya", "Rakhim", "Tamsin", "Ashur", "Mirek", "Ilvane", "Qadir", "Nuri", "Hesper",
	"Brannoch", "Zeph", "Yara", "Corvin", "Safiya", "Idris", "Thessaly", "Okan", "Ravi", "Lyra", "Bastet",
	"Kaito", "Mara", "Sundar", "Elan", "Rhea", "Tobias", "Noor", "Jasper", "Veyra", "Dorn", "Anouk", "Halim",
]
const SKINS := [
	Color(0.84, 0.74, 0.56), Color(0.72, 0.58, 0.42), Color(0.66, 0.63, 0.6), Color(0.8, 0.52, 0.36),
	Color(0.62, 0.64, 0.46), Color(0.52, 0.55, 0.62), Color(0.88, 0.8, 0.68),
]
const CLOAKS := [
	Color(0.15, 0.5, 0.52), Color(0.72, 0.16, 0.18), Color(0.25, 0.28, 0.62), Color(0.52, 0.2, 0.46),
	Color(0.9, 0.5, 0.14), Color(0.28, 0.55, 0.26), Color(0.2, 0.2, 0.22),
]

var worms: Array[Worm] = []
var player: Worm
var food: Node3D
var rng := RandomNumberGenerator.new()
var bot_target := 8
var food_target := 950
var next_id := 1
var respawns: Array = []
var tick_acc := 0.0
var ai_turn := 0
var time := 0.0
var player_active := false

# spatial grid of body segments (linked lists, no allocation per tick)
var cell_head := PackedInt32Array()
var ent_next := PackedInt32Array()
var ent_worm := PackedInt32Array()
var ent_seg := PackedInt32Array()
var ent_n := 0
var slot_worm: Array[Worm] = []


func setup(food_node: Node3D) -> void:
	rng.randomize()
	food = food_node
	cell_head.resize(GRID_N * GRID_N)
	ent_next.resize(4096)
	ent_worm.resize(4096)
	ent_seg.resize(4096)
	food.setup()
	# the player's worm always exists; in the menu it plays by itself
	player = Worm.new()
	player.id = 0
	player.wname = "You"
	player.is_player = true
	player.color = Color(0.94, 0.86, 0.68)
	player.accent = Color(1.0, 0.77, 0.27)
	_place(player, 55.0)
	player.reset(player.pos, player.heading, 30.0)
	_add(player)
	for i in food_target:
		food.spawn_random(ARENA_R)
	for i in 14:
		var a := rng.randf() * TAU
		var r := sqrt(rng.randf()) * (ARENA_R - 80.0)
		food.spawn_cluster(Vector3(cos(a) * r, 0, sin(a) * r), 18, 14.0)
	for i in bot_target:
		_spawn_bot()


func _add(w: Worm) -> void:
	worms.append(w)
	worm_added.emit(w)


func _spawn_bot() -> Worm:
	var w := Worm.new()
	w.id = next_id
	next_id += 1
	w.wname = _free_name()
	w.color = SKINS[rng.randi() % SKINS.size()]
	w.accent = CLOAKS[rng.randi() % CLOAKS.size()]
	var len := rng.randf_range(24.0, 70.0)
	_place(w, 45.0)
	w.reset(w.pos, w.heading, len)
	w.ai = {"aggr": 1.0 if rng.randf() < 0.3 else 0.0, "wander": rng.randf() * TAU, "hunt": 0.0, "cool": rng.randf() * 5.0, "boost": 0.0, "goal": Vector3.INF, "retarget": 0.0}
	w.spawn_protect = 2.0
	_add(w)
	return w


func _free_name() -> String:
	for tries in 20:
		var n: String = NAMES[rng.randi() % NAMES.size()]
		var used := false
		for o in worms:
			if o.wname == n:
				used = true
				break
		if not used:
			return n
	return NAMES[rng.randi() % NAMES.size()] + str(rng.randi() % 90 + 10)


## Picks a spot with no worm close by and points the worm inwards.
func _place(w: Worm, clear: float) -> void:
	var best := Vector3.ZERO
	var best_d := -1.0
	for tries in 12:
		var a := rng.randf() * TAU
		var r := sqrt(rng.randf()) * (ARENA_R - 90.0)
		var p := Vector3(cos(a) * r, 0, sin(a) * r)
		var md := 1.0e9
		for o in worms:
			if o == w or not o.alive:
				continue
			md = minf(md, Vector2(p.x - o.pos.x, p.z - o.pos.z).length())
			for k in range(0, o.seg_n, 4):
				md = minf(md, Vector2(p.x - o.seg_pos[k].x, p.z - o.seg_pos[k].z).length())
		if md > best_d:
			best_d = md
			best = p
		if md > clear * 2.0:
			break
	w.pos = best
	w.heading = atan2(-best.z, -best.x) + rng.randf_range(-0.6, 0.6)


func respawn_player() -> void:
	_place(player, 60.0)
	player.reset(player.pos, player.heading, Worm.MIN_LEN + 8.0)
	player.spawn_protect = 4.0
	player_active = true
	if not worms.has(player):
		_add(player)


func set_bot_count(n: int) -> void:
	bot_target = n


func bots_alive() -> int:
	var c := 0
	for w in worms:
		if not w.is_player and w.alive:
			c += 1
	return c


func ranking() -> Array:
	var arr: Array = []
	for w in worms:
		if w.alive and (w != player or player_active):
			arr.append(w)
	arr.sort_custom(func(a: Worm, b: Worm) -> bool: return a.length > b.length)
	return arr


func update(dt: float, t: float) -> void:
	time = t
	for w in worms:
		if not w.alive:
			continue
		if w.is_player and not player_active:
			_autopilot(w)
		w.step(dt)
		if w.landed > 0.0:
			worm_landed.emit(w, w.landed)
		w.compute_segments(t)
		var r := w.radius()
		var mouth := w.pos + w.forward() * (r * 0.7)
		var got: float = food.take_near(mouth, r * 1.7 + 2.6) if not w.is_hidden_underground() else 0.0
		if got > 0.0:
			var gain: float = got * 0.45 / (1.0 + w.length / 260.0)
			w.grow(gain)
			food_eaten.emit(w, got)
	tick_acc += dt
	if tick_acc >= TICK:
		tick_acc = 0.0
		_tick()
	# respawn bots
	for i in range(respawns.size() - 1, -1, -1):
		respawns[i] -= dt
		if respawns[i] <= 0.0:
			respawns.remove_at(i)
			if bots_alive() < bot_target:
				_spawn_bot()
	while bots_alive() + respawns.size() < bot_target:
		respawns.append(rng.randf_range(1.0, 3.0))
	# keep the sand sprinkled with motes
	var deficit: int = food_target - int(food.count)
	for i in mini(3, maxi(0, deficit)):
		food.spawn_random(ARENA_R)


func _tick() -> void:
	_rebuild_grid()
	# bots think on alternating ticks so the work spreads out
	ai_turn += 1
	var n := 0
	for w in worms:
		if not w.alive or w.is_player:
			continue
		n += 1
		if (n + ai_turn) % 3 == 0:
			_ai(w, TICK * 3.0)
	for w in worms.duplicate():
		if not w.alive:
			continue
		if w.is_player and not player_active:
			continue
		_collide(w)


func _rebuild_grid() -> void:
	cell_head.fill(-1)
	ent_n = 0
	slot_worm.clear()
	for w in worms:
		slot_worm.append(w)
	for si in slot_worm.size():
		var w: Worm = slot_worm[si]
		if not w.alive:
			continue
		for k in w.seg_n:
			if ent_n >= ent_next.size():
				var cap := ent_next.size() * 2
				ent_next.resize(cap)
				ent_worm.resize(cap)
				ent_seg.resize(cap)
			var p := w.seg_pos[k]
			var c := _cell(p.x, p.z)
			ent_next[ent_n] = cell_head[c]
			ent_worm[ent_n] = si
			ent_seg[ent_n] = k
			cell_head[c] = ent_n
			ent_n += 1


func _cell(x: float, z: float) -> int:
	var cx := clampi(int(floorf(x / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	var cz := clampi(int(floorf(z / CELL)) + GRID_N / 2, 0, GRID_N - 1)
	return cx * GRID_N + cz


func _collide(w: Worm) -> void:
	var r := w.radius()
	var p := w.pos + w.forward() * (r * 0.8)
	if Vector2(w.pos.x, w.pos.z).length() > ARENA_R:
		kill(w, null, "storm")
		return
	if w.spawn_protect > 0.0 or w.is_hidden_underground():
		return
	var reach := r * 0.6
	var cx := int(floorf(p.x / CELL)) + GRID_N / 2
	var cz := int(floorf(p.z / CELL)) + GRID_N / 2
	for ix in range(cx - 1, cx + 2):
		for iz in range(cz - 1, cz + 2):
			if ix < 0 or iz < 0 or ix >= GRID_N or iz >= GRID_N:
				continue
			var e := cell_head[ix * GRID_N + iz]
			while e >= 0:
				var o: Worm = slot_worm[ent_worm[e]]
				var k := ent_seg[e]
				e = ent_next[e]
				if o == w or not o.alive or o.is_hidden_underground() or o.spawn_protect > 1.5:
					continue
				if o.is_player and not player_active:
					continue
				var sp := o.seg_pos[k]
				var dx := sp.x - p.x
				var dz := sp.z - p.z
				var lim := o.seg_rad[k] * 0.95 + reach
				if dx * dx + dz * dz < lim * lim:
					if k <= 2:
						# head against head: the shorter worm loses
						if w.length > o.length:
							continue
					kill(w, o, "worm")
					return


func kill(victim: Worm, killer: Worm, reason: String) -> void:
	if not victim.alive:
		return
	victim.alive = false
	if killer != null and killer != victim:
		killer.kills += 1
	# the body turns into motes
	var n := victim.seg_n
	var total := victim.length * 0.75
	var drops := clampi(n / 2, 6, 70)
	var each := total / float(drops)
	for j in drops:
		var k := mini(n - 1, int(float(j) / float(drops) * float(n)))
		var q := victim.seg_pos[k]
		var jit := Vector3(rng.randf_range(-1.5, 1.5), 0, rng.randf_range(-1.5, 1.5)) * victim.seg_rad[k]
		food.spawn(q + jit, each / 0.45 * 0.5, 1.7, rng.randi() % 4)
	worm_killed.emit(victim, killer, reason)
	if victim.is_player:
		player_active = false
	else:
		worms.erase(victim)
		worm_removed.emit(victim)
		respawns.append(rng.randf_range(2.5, 6.0))


# --- bots -----------------------------------------------------------------

func _danger(p: Vector3, me: Worm, rad: float) -> float:
	var res := 0.0
	var cx := int(floorf(p.x / CELL)) + GRID_N / 2
	var cz := int(floorf(p.z / CELL)) + GRID_N / 2
	for ix in range(cx - 1, cx + 2):
		for iz in range(cz - 1, cz + 2):
			if ix < 0 or iz < 0 or ix >= GRID_N or iz >= GRID_N:
				continue
			var e := cell_head[ix * GRID_N + iz]
			while e >= 0:
				var o: Worm = slot_worm[ent_worm[e]]
				var k := ent_seg[e]
				e = ent_next[e]
				if o == me or not o.alive or o.is_hidden_underground():
					continue
				var sp := o.seg_pos[k]
				var dx := sp.x - p.x
				var dz := sp.z - p.z
				var lim := o.seg_rad[k] + rad + 3.0
				var d2 := dx * dx + dz * dz
				if d2 < lim * lim:
					res += 1.0 - sqrt(d2) / lim
	var rr := Vector2(p.x, p.z).length()
	if rr > ARENA_R - 25.0:
		res += (rr - (ARENA_R - 25.0)) / 25.0
	return res


func _ai(b: Worm, dt: float) -> void:
	var st: Dictionary = b.ai
	var f := b.forward()
	var r := b.radius()
	var look := 12.0 + b.speed * 0.9
	# 1. danger probes ahead
	var danger := {}
	var best_turn := 0.0
	var forward_danger := 0.0
	var side_danger := [0.0, 0.0]
	var angs := [-0.7, 0.0, 0.7]
	for ai in 3:
		var a: float = b.heading + angs[ai]
		var dir := Vector3(cos(a), 0, sin(a))
		var d := _danger(b.pos + dir * look, b, r) + _danger(b.pos + dir * look * 0.5, b, r) * 1.5
		if ai == 1:
			forward_danger = d
		elif ai == 0:
			side_danger[0] = d
		else:
			side_danger[1] = d
	var steer := 0.0
	var evading := false
	if forward_danger > 0.05 or side_danger[0] > 0.3 or side_danger[1] > 0.3:
		evading = true
		var left: float = side_danger[0]
		var right: float = side_danger[1]
		if forward_danger > 0.05:
			steer = 1.0 if left > right else -1.0
		else:
			steer = 0.8 if left > right else -0.8
		if forward_danger > 0.5 and b.energy > 30.0:
			b.want_surge = true
	else:
		b.want_surge = false
		# 2. goal: hunt, food, or wander
		var goal := Vector3.INF
		st.hunt = maxf(0.0, st.hunt - dt)
		st.cool = maxf(0.0, st.cool - dt)
		if st.aggr > 0.5 and st.cool <= 0.0:
			var prey: Worm = null
			var pd := 90.0
			for o in worms:
				if o == b or not o.alive or o.length > b.length * 1.4 or o.is_hidden_underground():
					continue
				if o.is_player and not player_active:
					continue
				var d := Vector2(o.pos.x - b.pos.x, o.pos.z - b.pos.z).length()
				if d < pd:
					pd = d
					prey = o
			if prey != null:
				st.hunt = 7.0
				st.cool = 14.0
				st.prey = prey
		if st.hunt > 0.0 and st.has("prey") and is_instance_valid(st.prey) and st.prey is Worm and st.prey.alive:
			var prey2: Worm = st.prey
			var dist := Vector2(prey2.pos.x - b.pos.x, prey2.pos.z - b.pos.z).length()
			goal = prey2.pos + prey2.forward() * (dist * 0.45 + 10.0)
			if dist < 60.0 and b.energy > 40.0:
				b.want_surge = true
		else:
			st.retarget -= dt
			var g: Vector3 = st.goal
			if st.retarget <= 0.0 or g == Vector3.INF or Vector2(g.x - b.pos.x, g.z - b.pos.z).length() < r * 2.5:
				st.retarget = 0.45
				g = food.best_near(b.pos, 75.0, f)
				st.goal = g
			goal = g
			if goal != Vector3.INF and b.energy > 70.0 and Vector2(goal.x - b.pos.x, goal.z - b.pos.z).length() > 35.0 and rng.randf() < 0.1:
				b.want_surge = true
		if goal == Vector3.INF:
			st.wander += rng.randf_range(-0.5, 0.5) * dt * 2.0
			var rr := Vector2(b.pos.x, b.pos.z).length()
			if rr > ARENA_R - 110.0:
				st.wander = atan2(-b.pos.z, -b.pos.x)
			goal = b.pos + Vector3(cos(st.wander), 0, sin(st.wander)) * 40.0
		var want := atan2(goal.z - b.pos.z, goal.x - b.pos.x)
		var diff := wrapf(want - b.heading, -PI, PI)
		steer = clampf(diff * 2.4, -1.0, 1.0)
		if absf(diff) > 0.2:
			b.want_surge = false
	b.steer = steer
	b.want_drift = evading
	# a dive when in a real pinch
	if evading and forward_danger > 0.9 and b.dive_cd <= 0.0 and rng.randf() < 0.5:
		b.start_dive()
	if b.energy < 8.0:
		b.want_surge = false


func _autopilot(w: Worm) -> void:
	# Menu: the player's worm wanders and avoids edges so the background stays alive.
	var st := w.ai
	if st.is_empty():
		st["wander"] = w.heading
	var rr := Vector2(w.pos.x, w.pos.z).length()
	if rr > ARENA_R - 130.0:
		st.wander = atan2(-w.pos.z, -w.pos.x)
	else:
		st.wander += 0.25 * sin(time * 0.4) * 0.016
	w.steer = clampf(wrapf(st.wander - w.heading, -PI, PI) * 2.0, -1.0, 1.0)
	w.want_surge = false
