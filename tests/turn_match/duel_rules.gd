extends TurnRules
# A tiny card game used by the tests and by docs/godot-noa/TURNMATCH.md.
# Every player has a shuffled deck of ten cards (1..10) and a hand of three. On your turn you play one card from your
# hand: its value is added to your score, and you draw the next card of your deck. When all hands are empty the higher
# score wins. The deck order and the cards in a hand are hidden from everybody else.
#
# State: {"order": [players], "turn": int, "decks": {p: [..]}, "hands": {p: [..]}, "score": {p: int}}

func _setup(players: Array, options: Dictionary, rng: RandomNumberGenerator) -> Dictionary:
	var state := {"order": players.duplicate(), "turn": 0, "decks": {}, "hands": {}, "score": {}, "options": options}
	for p in players:
		var deck := TurnMatch.shuffled(range(1, 11), rng)
		var hand := []
		for i in 3:
			hand.append(deck.pop_back())
		state.decks[p] = deck
		state.hands[p] = hand
		state.score[p] = 0
	return state

func _get_active_players(state: Dictionary) -> Array:
	return [state.order[state.turn % state.order.size()]]

func _validate_move(state: Dictionary, player, move: Dictionary) -> String:
	if move.get("type") != "play":
		return "unknown move type"
	if not (move.get("card") is int) or not state.hands[player].has(move.card):
		return "that card is not in your hand"
	return ""

func _apply_move(state: Dictionary, player, move: Dictionary, _rng: RandomNumberGenerator) -> Array:
	var events := [{"type": "play", "player": player, "card": move.card}]
	state.hands[player].erase(move.card)
	state.score[player] += move.card
	if not state.decks[player].is_empty():
		var drawn = state.decks[player].pop_back()
		state.hands[player].append(drawn)
		# The drawing player sees the card; everybody else only sees that a card was drawn.
		events.append({"type": "draw", "player": player, "card": drawn, "to": [player], "public": {"type": "draw", "player": player}})
	state.turn += 1
	return events

func _get_view(state: Dictionary, viewer) -> Dictionary:
	var hand_sizes := {}
	var deck_sizes := {}
	for p in state.order:
		hand_sizes[p] = state.hands[p].size()
		deck_sizes[p] = state.decks[p].size()
	return {
		"hand": state.hands[viewer].duplicate() if state.hands.has(viewer) else [],
		"hand_sizes": hand_sizes,
		"deck_sizes": deck_sizes,
		"score": state.score.duplicate(),
		"turn": state.turn,
	}

func _get_result(state: Dictionary) -> Dictionary:
	for p in state.order:
		if not state.hands[p].is_empty():
			return {}
	var a = state.order[0]
	var b = state.order[1]
	if state.score[a] == state.score[b]:
		return {"winner": null, "score": state.score.duplicate()}
	return {"winner": a if state.score[a] > state.score[b] else b, "score": state.score.duplicate()}

func _get_timeout_move(state: Dictionary, player) -> Dictionary:
	if state.options.get("forfeit_on_timeout", false):
		return {}
	var hand: Array = state.hands[player]
	return {"type": "play", "card": hand.min()}
