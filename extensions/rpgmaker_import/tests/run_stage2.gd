extends SceneTree
## Stufe 2: Kollision, Spielerfigur und Eventbefehle. Setzt voraus, dass run_tests.gd vorher lief
## (erzeugt res://rpgmaker_import/TestGame). Aufruf wie bei check_sprite.gd.

const State = preload("res://rpgmaker_import/TestGame/runtime/rpgm_state.gd")
const Interpreter = preload("res://rpgmaker_import/TestGame/runtime/rpgm_interpreter.gd")

var failures := 0

func check(cond: bool, what: String) -> void:
	print("  ", "ok   " if cond else "FAIL ", what)
	if not cond:
		failures += 1

func cmd(code: int, params: Array = [], indent: int = 0) -> Dictionary:
	return {"code": code, "indent": indent, "parameters": params}

func _initialize() -> void:
	State.reset()
	var scene := load("res://rpgmaker_import/TestGame/maps/Map001_Dorf.tscn") as PackedScene
	var map := scene.instantiate()
	get_root().add_child(map)
	await process_frame
	var player: Node = map.player
	check(player != null, "Spielerfigur erzeugt")
	check(State.player_map == 1 and State.party == [1], "Neues Spiel: Startkarte und Gruppe aus System.json")
	check(player.tile_x == 1 and player.tile_y == 1, "Spieler steht auf der Startposition (1,1)")

	print("Kollision")
	# (0,0) hat Flags 0x0f: von allen Seiten gesperrt. (1,1) -> links (0,1) ist begehbar (B-Kachel 5 mit Stern-Flag).
	check(not map.can_pass(1, 0, 4, player), "von (1,0) nach links in gesperrte Kachel (0,0): blockiert")
	check(not map.can_pass(0, 1, 8, player), "von (0,1) nach oben in (0,0): blockiert")
	check(map.can_pass(1, 1, 4, player), "von (1,1) nach links (0,1): frei")
	check(not map.can_pass(0, 0, 2, player) , "aus gesperrter Kachel heraus: blockiert")
	check(not map.can_pass(0, 1, 4, player), "Kartenrand links: blockiert")
	check(not map.can_pass(3, 3, 6, player), "Kartenrand rechts: blockiert")
	var ev: Node = map.get_event(1)
	check(ev != null and not ev.active_page.is_empty(), "Event 1 hat eine aktive Seite")
	check(not map.can_pass(2, 2, 8, player), "Event (2,1) versperrt den Weg von (2,2) nach oben")

	print("Spieler")
	check(player.try_move(2), "Spieler geht nach unten")
	check(player.tile_y == 2 and player.is_moving(), "Zielkachel (1,2), in Bewegung")
	for i in 90:
		await process_frame
	check(not player.is_moving() and player.position == Vector2(48, 96), "Bewegung beendet an der Kachelposition")
	check(State.player_y == 2, "Position im Spielstand")

	print("Event per Aktionstaste")
	player.set_tile_pos(2, 2)
	player.direction = 8
	map.message.auto_accept = true
	await map.interact(player)
	check(map.message.shown == ["Hallo!"], "Text 'Hallo!' angezeigt: " + str(map.message.shown))
	check(ev.direction == 2, "Event dreht sich zum Spieler")

	print("Interpreter")
	var ui: Node = map.message
	ui.shown.clear()
	var ip := Interpreter.new(map, ui)
	State.set_var(3, 4)
	var list := [
		cmd(121, [1, 2, 0]),                                  # Schalter 1-2 EIN
		cmd(122, [5, 5, 0, 0, 10]),                           # V5 = 10
		cmd(122, [5, 5, 1, 1, 3]),                            # V5 += V3 (4) -> 14
		cmd(111, [1, 5, 0, 14, 0]),                           # wenn V5 == 14
		cmd(101, ["", 0, 0, 2]), cmd(401, ["V5 ist \\V[5]"], 0),
		cmd(411, [], 0),
		cmd(101, ["", 0, 0, 2]), cmd(401, ["falsch"], 0),
		cmd(412, [], 0),
		cmd(102, [["Ja", "Nein"], 1]),                        # Auswahl: auto_choice 0
		cmd(402, [0, "Ja"], 0), cmd(121, [10, 10, 0], 1),
		cmd(402, [1, "Nein"], 0), cmd(121, [11, 11, 0], 1),
		cmd(404, [], 0),
		cmd(125, [0, 0, 100]),                                # Gold +100
		cmd(126, [3, 0, 0, 2]),                               # Item 3 +2
		cmd(126, [3, 1, 0, 1]),                               # Item 3 -1
		cmd(112, []),                                         # Schleife
		cmd(122, [6, 6, 1, 0, 1], 1),                         # V6 += 1
		cmd(111, [1, 6, 0, 3, 1], 1),                         # wenn V6 >= 3
		cmd(113, [], 2),                                      # Schleife verlassen
		cmd(412, [], 1),
		cmd(413, []),
		cmd(118, ["ende"]),
		cmd(0),
	]
	await ip.run(list, ev)
	check(State.get_switch(1) and State.get_switch(2), "Schalter 1 und 2 an")
	check(State.get_var(5) == 14, "Variable 5 = 14")
	check(ui.shown[0] == "V5 ist 14", "Textcode \\V[5] ersetzt: " + str(ui.shown))
	check(not ("falsch" in ui.shown), "Falscher Zweig uebersprungen")
	check(State.get_switch(10) and not State.get_switch(11), "Auswahl 'Ja' gewaehlt, 'Nein' uebersprungen")
	check(State.gold == 100, "Gold 100")
	check(State.item_count("item", 3) == 1, "Item 3 x1")
	check(State.get_var(6) == 3, "Schleife lief 3x und wurde verlassen")

	print("Selbstschalter und Seiten")
	var sw_list := [cmd(123, ["A", 0])]
	await ip.run(sw_list, ev)
	check(State.get_self_switch(1, 1, "A"), "Selbstschalter A gesetzt")

	print("Kartenwechsel und Event loeschen")
	var moved := []
	map.transfer_hook = func(m: int, x: int, y: int, d: int) -> void: moved.append([m, x, y, d])
	await ip.run([cmd(201, [0, 7, 3, 2, 8, 0]), cmd(121, [20, 20, 0])], ev)
	check(moved == [[7, 3, 2, 8]] and State.player_map == 7 and not State.get_switch(20), "Kartenwechsel merkt Ziel und stoppt den Ablauf")
	ip = Interpreter.new(map, ui)
	await ip.run([cmd(214)], ev)
	check(ev.erased and ev.active_page.is_empty(), "Event geloescht")

	print("Ergebnis: ", failures, " Fehler")
	quit(1 if failures > 0 else 0)
