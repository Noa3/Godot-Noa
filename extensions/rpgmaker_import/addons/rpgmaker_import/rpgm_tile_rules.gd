@tool
class_name RpgmTileRules
extends RefCounted
## Eigene Umsetzung der Kachel-ID-Aufteilung und der Autotile-Formen von RPG Maker MV/MZ.
## Quelle ist das dokumentierte Dateiformat (Karten-JSON, Tileset-Bilder); es wird kein Code
## aus RPG Maker verwendet. Die Formnummern (0..47) stehen so in den Kartendaten.

const ID_B := 0
const ID_C := 256
const ID_D := 512
const ID_E := 768
const ID_A5 := 1536
const ID_A1 := 2048
const ID_A2 := 2816
const ID_A3 := 4352
const ID_A4 := 5888
const ID_END := 8192

const FLAG_ABOVE_PLAYER := 0x10  # "Stern": wird ueber Figuren gezeichnet

enum Mode { NORMAL, FLOOR, WALL, WATERFALL }

static func is_autotile(id: int) -> bool:
	return id >= ID_A1 and id < ID_END

static func is_a5(id: int) -> bool:
	return id >= ID_A5 and id < ID_A1

static func autotile_kind(id: int) -> int:
	return (id - ID_A1) / 48

static func autotile_shape(id: int) -> int:
	return (id - ID_A1) % 48

## Liefert { "sheet": int (Index in tilesetNames), "mode": Mode, "x": int, "y": int } in Kacheln
## fuer eine nicht-Autotile-Kachel (B..E, A5) oder fuer den Startpunkt eines Autotiles.
static func locate(id: int) -> Dictionary:
	if id >= ID_A1:
		var kind := autotile_kind(id)
		if id < ID_A2:
			return _locate_a1(kind)
		if id < ID_A3:
			var k2 := kind - 16
			return {"sheet": 1, "mode": Mode.FLOOR, "x": (k2 % 8) * 2, "y": (k2 / 8) * 3}
		if id < ID_A4:
			var k3 := kind - 32
			return {"sheet": 2, "mode": Mode.WALL, "x": (k3 % 8) * 2, "y": (k3 / 8) * 2}
		var k4 := kind - 80
		var row := k4 / 8
		var by := (row / 2) * 5 + (row % 2) * 3
		return {"sheet": 3, "mode": Mode.FLOOR if row % 2 == 0 else Mode.WALL, "x": (k4 % 8) * 2, "y": by}
	if id >= ID_A5:
		var i5 := id - ID_A5
		return {"sheet": 4, "mode": Mode.NORMAL, "x": i5 % 8, "y": i5 / 8}
	var i := id % 256
	return {
		"sheet": 5 + id / 256, "mode": Mode.NORMAL,
		"x": ((i >> 7) & 1) * 8 + (i & 7), "y": (i >> 3) & 15,
	}

static func _locate_a1(kind: int) -> Dictionary:
	# Wasser-Autotiles; Animationsbilder werden nicht verwendet (erstes Bild).
	if kind == 0:
		return {"sheet": 0, "mode": Mode.FLOOR, "x": 0, "y": 0}
	if kind == 1:
		return {"sheet": 0, "mode": Mode.FLOOR, "x": 0, "y": 3}
	if kind == 2:
		return {"sheet": 0, "mode": Mode.FLOOR, "x": 6, "y": 0}
	if kind == 3:
		return {"sheet": 0, "mode": Mode.FLOOR, "x": 6, "y": 3}
	var tx := kind % 8
	var ty := kind / 8
	var bx := (tx / 4) * 8
	var by := ty * 6 + (tx / 2) % 2 * 3
	if kind % 2 == 0:
		return {"sheet": 0, "mode": Mode.FLOOR, "x": bx, "y": by}
	return {"sheet": 0, "mode": Mode.WATERFALL, "x": bx + 6, "y": by}

## Die vier Viertelkacheln (oben links, oben rechts, unten links, unten rechts) einer Form
## als Position im Viertelraster (Spalte, Zeile) des Autotile-Bildes.
static func quarters(mode: int, shape: int) -> Array[Vector2i]:
	match mode:
		Mode.FLOOR:
			return _floor_quarters(shape)
		Mode.WALL:
			return _wall_quarters(shape)
		Mode.WATERFALL:
			return _waterfall_quarters(shape)
	return [Vector2i.ZERO, Vector2i(1, 0), Vector2i(0, 1), Vector2i(1, 1)]

static func _floor_decode(shape: int) -> Dictionary:
	# Offene Seiten (dort grenzt kein gleiches Tile an) und offene Innenecken.
	var d := {"L": false, "T": false, "R": false, "B": false,
		"TL": false, "TR": false, "BR": false, "BL": false, "island": false}
	if shape < 16:
		d.TL = shape & 1 != 0
		d.TR = shape & 2 != 0
		d.BR = shape & 4 != 0
		d.BL = shape & 8 != 0
	elif shape < 20:
		d.L = true
		d.TR = (shape - 16) & 1 != 0
		d.BR = (shape - 16) & 2 != 0
	elif shape < 24:
		d.T = true
		d.BR = (shape - 20) & 1 != 0
		d.BL = (shape - 20) & 2 != 0
	elif shape < 28:
		d.R = true
		d.BL = (shape - 24) & 1 != 0
		d.TL = (shape - 24) & 2 != 0
	elif shape < 32:
		d.B = true
		d.TL = (shape - 28) & 1 != 0
		d.TR = (shape - 28) & 2 != 0
	else:
		match shape:
			32: d.L = true; d.R = true
			33: d.T = true; d.B = true
			34, 35: d.L = true; d.T = true; d.BR = shape == 35
			36, 37: d.T = true; d.R = true; d.BL = shape == 37
			38, 39: d.R = true; d.B = true; d.TL = shape == 39
			40, 41: d.B = true; d.L = true; d.TR = shape == 41
			42: d.L = true; d.T = true; d.R = true
			43: d.L = true; d.T = true; d.B = true
			44: d.R = true; d.B = true; d.L = true
			45: d.T = true; d.R = true; d.B = true
			46: d.L = true; d.T = true; d.R = true; d.B = true
			_: d.island = true
	return d

static func _floor_quarters(shape: int) -> Array[Vector2i]:
	var d := _floor_decode(shape)
	var out: Array[Vector2i] = []
	for q in 4:
		var right := q % 2 == 1
		var bottom := q >= 2
		if d.island:
			out.append(Vector2i(1 if right else 0, 1 if bottom else 0))
			continue
		var h_open: bool = d.R if right else d.L
		var v_open: bool = d.B if bottom else d.T
		var diag: bool = d[("B" if bottom else "T") + ("R" if right else "L")]
		var c := 3 if right else 0
		if h_open and v_open:
			out.append(Vector2i(c, 5 if bottom else 2))
		elif h_open:
			out.append(Vector2i(c, 3 if bottom else 4))
		elif v_open:
			out.append(Vector2i(1 if right else 2, 5 if bottom else 2))
		elif diag:
			out.append(Vector2i(3 if right else 2, 1 if bottom else 0))
		else:
			out.append(Vector2i(1 if right else 2, 3 if bottom else 4))
	return out

static func _wall_quarters(shape: int) -> Array[Vector2i]:
	# Bits: 1 links offen, 2 oben offen, 4 rechts offen, 8 unten offen.
	var out: Array[Vector2i] = []
	for q in 4:
		var right := q % 2 == 1
		var bottom := q >= 2
		var h_open := (shape & 4 != 0) if right else (shape & 1 != 0)
		var v_open := (shape & 8 != 0) if bottom else (shape & 2 != 0)
		var x := (3 if right else 0) if h_open else (1 if right else 2)
		var y := (3 if bottom else 0) if v_open else (1 if bottom else 2)
		out.append(Vector2i(x, y))
	return out

static func _waterfall_quarters(shape: int) -> Array[Vector2i]:
	# Bits: 1 links offen, 2 rechts offen.
	var out: Array[Vector2i] = []
	for q in 4:
		var right := q % 2 == 1
		var bottom := q >= 2
		var open := (shape & 2 != 0) if right else (shape & 1 != 0)
		var x := (3 if right else 0) if open else (1 if right else 2)
		out.append(Vector2i(x, 1 if bottom else 0))
	return out
