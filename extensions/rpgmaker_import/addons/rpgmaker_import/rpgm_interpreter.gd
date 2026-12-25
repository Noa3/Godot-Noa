extends RefCounted
## Fuehrt RPG-Maker-Eventbefehle (MV/MZ-Codes) aus. Unterstuetzt wird eine Kernmenge:
## Text, Auswahl, Bedingungen, Schleifen, Marken, Schalter, Variablen, Selbstschalter, Gold,
## Items/Waffen/Ruestungen, Kartenwechsel, Warten, Gemeinsame Events, Ereignis loeschen,
## Event versetzen, BGM/BGS/SE. Alles andere wird einmal pro Code gemeldet und uebersprungen.

const State = preload("rpgm_state.gd")

## Codes, die ohne Wirkung bleiben duerfen (Kommentare, reine Effekte).
const IGNORED := [108, 408, 211, 212, 213, 216, 217, 221, 222, 223, 224, 225, 232, 233, 234, 235, 236,
	261, 282, 283, 284, 285, 351, 352, 354, 132, 133, 134, 135, 136, 137, 138, 139, 140]

static var reported: Dictionary = {}

var map: Node  # rpgm_map.gd
var ui: Node   # rpgm_message.gd
var stopped: bool = false

func _init(p_map: Node, p_ui: Node) -> void:
	map = p_map
	ui = p_ui

func run(list: Array, event: Node = null, depth: int = 0) -> void:
	var i := 0
	while i < list.size() and not stopped:
		var cmd: Dictionary = list[i]
		var code: int = int(cmd.get("code", 0))
		var indent: int = int(cmd.get("indent", 0))
		var p: Array = cmd.get("parameters", [])
		match code:
			0, 108, 408:
				pass
			101, 105:
				var follow := 401 if code == 101 else 405
				var lines: Array = []
				while i + 1 < list.size() and int(list[i + 1].get("code", 0)) == follow:
					i += 1
					lines.append(str(list[i].parameters[0]))
				await ui.show_text("\n".join(PackedStringArray(lines)), int(p[3]) if p.size() > 3 and code == 101 else 2)
			102:
				var choices: Array = p[0]
				var cancel: int = int(p[1]) if p.size() > 1 else -1
				var n: int = await ui.show_choices(choices, cancel)
				var j := _find_where(list, i + 1, indent, func(c: Dictionary) -> bool:
					var cc: int = int(c.get("code", 0))
					return (cc == 402 and int(c.parameters[0]) == n) or (cc == 403 and n == -2) or cc == 404)
				i = j if j >= 0 else list.size()
			402, 403:
				i = _find(list, i + 1, indent, [404])
			111:
				if not _condition(p, event):
					var j := _find(list, i + 1, indent, [411, 412])
					i = j if j >= 0 else list.size()
			411:
				i = _find(list, i + 1, indent, [412])
			112, 412, 404, 401, 405, 118:
				pass
			413:
				# Schleife von vorn: passendes 112 auf gleicher Einrueckung suchen.
				var j := i - 1
				while j >= 0 and not (int(list[j].get("code", 0)) == 112 and int(list[j].get("indent", 0)) == indent):
					j -= 1
				i = j
			113:
				var j := i + 1
				while j < list.size() and not (int(list[j].get("code", 0)) == 413 and int(list[j].get("indent", 0)) < indent):
					j += 1
				i = j
			115:
				return
			117:
				var common: Dictionary = State.table_entry("CommonEvents", int(p[0]))
				if depth < 20 and not common.is_empty():
					await run(common.get("list", []), event, depth + 1)
			119:
				var target := str(p[0])
				for j in list.size():
					if int(list[j].get("code", 0)) == 118 and str(list[j].parameters[0]) == target:
						i = j
						break
			121:
				for id in range(int(p[0]), int(p[1]) + 1):
					State.set_switch(id, int(p[2]) == 0)
				map.refresh_events()
			122:
				_control_variables(p)
				map.refresh_events()
			123:
				if event != null:
					State.set_self_switch(int(map.map_id), int(event.event_id), str(p[0]), int(p[1]) == 0)
					map.refresh_events()
			125:
				State.gold = maxi(0, State.gold + _amount(p[0], p[1], p[2]))
			126:
				State.change_items("item", int(p[0]), _amount(p[1], p[2], p[3]))
			127:
				State.change_items("weapon", int(p[0]), _amount(p[1], p[2], p[3]))
			128:
				State.change_items("armor", int(p[0]), _amount(p[1], p[2], p[3]))
			129:
				var actor_id := int(p[0])
				if int(p[1]) == 0 and not actor_id in State.party:
					State.party.append(actor_id)
				elif int(p[1]) == 1:
					State.party.erase(actor_id)
			201:
				var map_id: int = int(p[1]) if int(p[0]) == 0 else State.get_var(int(p[1]))
				var x: int = int(p[2]) if int(p[0]) == 0 else State.get_var(int(p[2]))
				var y: int = int(p[3]) if int(p[0]) == 0 else State.get_var(int(p[3]))
				var dir: int = int(p[4]) if p.size() > 4 else 0
				map.transfer_player(map_id, x, y, dir)
				stopped = true
				return
			203:
				var target_ev: Node = _character(int(p[0]), event)
				if target_ev != null and int(p[1]) == 0:
					target_ev.set_tile_pos(int(p[2]), int(p[3]))
					if int(p[4]) != 0:
						target_ev.set_direction(int(p[4]))
			214:
				if event != null:
					event.erased = true
					map.refresh_events()
			230:
				await map.get_tree().create_timer(float(p[0]) / 60.0).timeout
			241:
				map.play_audio("bgm", p[0])
			242, 246:
				map.stop_audio("bgm" if code == 242 else "bgs")
			245:
				map.play_audio("bgs", p[0])
			250:
				map.play_audio("se", p[0])
			_:
				if not code in IGNORED:
					_report(code)
		i += 1

func _report(code: int) -> void:
	if not reported.has(code):
		reported[code] = true
		push_warning("RPG-Maker-Import: Eventbefehl %d wird noch nicht unterstuetzt und uebersprungen." % code)

func _find(list: Array, from: int, indent: int, codes: Array) -> int:
	return _find_where(list, from, indent, func(c: Dictionary) -> bool: return int(c.get("code", 0)) in codes)

func _find_where(list: Array, from: int, indent: int, pred: Callable) -> int:
	for j in range(from, list.size()):
		var c: Dictionary = list[j]
		if int(c.get("indent", 0)) == indent and pred.call(c):
			return j
	return -1

func _amount(op: int, operand_type: int, value: int) -> int:
	var v: int = value if operand_type == 0 else State.get_var(value)
	return -v if op == 1 else v

func _character(id: int, event: Node) -> Node:
	if id == -1:
		return map.player
	if id == 0:
		return event
	return map.get_event(id)

func _condition(p: Array, event: Node) -> bool:
	match int(p[0]):
		0:
			return State.get_switch(int(p[1])) == (int(p[2]) == 0)
		1:
			var a: int = State.get_var(int(p[1]))
			var b: int = int(p[3]) if int(p[2]) == 0 else State.get_var(int(p[3]))
			match int(p[4]):
				0: return a == b
				1: return a >= b
				2: return a <= b
				3: return a > b
				4: return a < b
				5: return a != b
		2:
			if event == null:
				return false
			return State.get_self_switch(int(map.map_id), int(event.event_id), str(p[1])) == (int(p[2]) == 0)
		4:
			return int(p[1]) in State.party if int(p[2]) == 0 else false
		6:
			var ch: Node = _character(int(p[1]), event)
			return ch != null and ch.direction == int(p[2])
		7:
			var v: int = int(p[1])
			match int(p[2]):
				0: return State.gold >= v
				1: return State.gold <= v
				2: return State.gold < v
		8:
			return State.item_count("item", int(p[1])) > 0
		9:
			return State.item_count("weapon", int(p[1])) > 0
		10:
			return State.item_count("armor", int(p[1])) > 0
		11:
			return Input.is_action_pressed({"ok": "ui_accept", "cancel": "ui_cancel", "down": "ui_down",
				"left": "ui_left", "right": "ui_right", "up": "ui_up"}.get(str(p[1]), "ui_accept"))
	_report(1110 + int(p[0]))
	return false

func _control_variables(p: Array) -> void:
	var op_type: int = int(p[3])
	var value: int = 0
	match op_type:
		0:
			value = int(p[4])
		1:
			value = State.get_var(int(p[4]))
		2:
			value = randi_range(int(p[4]), maxi(int(p[4]), int(p[5])))
		3:
			value = _game_data(p)
		_:
			_report(1220 + op_type)
	for id in range(int(p[0]), int(p[1]) + 1):
		var cur: int = State.get_var(id)
		var res: int = cur
		match int(p[2]):
			0: res = value
			1: res = cur + value
			2: res = cur - value
			3: res = cur * value
			4: res = cur / value if value != 0 else cur
			5: res = cur % value if value != 0 else cur
		State.set_var(id, res)

func _game_data(p: Array) -> int:
	match int(p[4]):
		0: return State.item_count("item", int(p[5]))
		1: return State.item_count("weapon", int(p[5]))
		2: return State.item_count("armor", int(p[5]))
		7:
			match int(p[5]):
				0: return int(map.map_id)
				1: return State.party.size()
				2: return State.gold
	_report(1230 + int(p[4]))
	return 0
