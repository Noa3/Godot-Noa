extends Node
# The game of the NetRollback test: two fighters, integer positions, a seeded random number in the state.
# Everything that matters for the game is in pos, hp, rng and f, and _net_save_state()/_net_load_state() copy exactly that.

var rb: NetRollback
var pos := {}
var hp := {}
var rng := 12345
var f := 0
var ids: Array = []
var played := {}   # frame -> hash of the state after the last time that frame was played

func pressed(id: int, frame: int) -> Dictionary:
	# What a player does in a frame. It depends on nothing else, so the truth can be replayed.
	var k := (frame * 7 + id * 13) / 11
	return {"move": k % 3 - 1, "attack": (frame / 5 + id) % 4 == 0}

func setup(player_ids: Array) -> void:
	ids = player_ids.duplicate()
	ids.sort()
	pos = {}
	hp = {}
	for id in ids:
		pos[id] = 100 + 100 * ids.find(id)
		hp[id] = 1000
	rng = 12345
	f = 0

func step(inputs: Dictionary) -> void:
	for id in ids:
		pos[id] = clampi(pos[id] + int(inputs[id].move) * 3, 0, 300)
	for id in ids:
		if inputs[id].attack:
			for o in ids:
				if o != id and abs(pos[o] - pos[id]) < 40:
					rng = (rng * 1103515245 + 12345) & 0x7fffffff
					hp[o] -= 1 + rng % 3
	f += 1

func _net_gather_input() -> Dictionary:
	# The input pressed now counts input_delay frames later; the replay below knows that.
	var me := multiplayer.get_unique_id() if multiplayer.has_multiplayer_peer() else 1
	return pressed(me, rb.get_frame() if rb.is_running() else 0)

func _net_advance(inputs: Dictionary, _delta: float) -> void:
	step(inputs)
	played[f] = hash([pos, hp, rng])

func _net_save_state() -> Variant:
	return {"pos": pos.duplicate(), "hp": hp.duplicate(), "rng": rng, "f": f}

func _net_load_state(s: Variant) -> void:
	pos = s.pos.duplicate()
	hp = s.hp.duplicate()
	rng = s.rng
	f = s.f

func replay(upto: int) -> int:
	# The whole match again from the pure input function: frame n uses pressed(id, n - delay) (nothing before that).
	var saved: Variant = _net_save_state()
	setup(ids)
	for n in upto:
		var inputs := {}
		for id in ids:
			inputs[id] = pressed(id, n - rb.input_delay) if n >= rb.input_delay else {"move": 0, "attack": false}
		step(inputs)
	var h := hash([pos, hp, rng])
	_net_load_state(saved)
	return h
