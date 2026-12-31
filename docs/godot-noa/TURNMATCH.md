# Turn based multiplayer (module `turn_match`)

Godot's multiplayer sends state and RPCs, and `netcode` smooths real time games. A card or board game needs other things, and none of them exist in Godot or in `netcode`:

| What a turn based game needs | Where it lives |
| --- | --- |
| The server checks every move; a client can never move for someone else | `TurnMatch.submit_move`, the rules are your `TurnRules` script |
| Hidden information (hands, deck order) never reaches the wrong player | `TurnRules._get_view` and the `to`/`public` keys of events |
| An ordered, numbered move log; repeats and stale moves are harmless | `seq`, `expected_seq`, move ids |
| Leave and come back in the middle of a match, also with a new peer id | `TurnSession` (catch-up by events or a full view) |
| Turn timers, time bank, timeout move or forfeit | `turn_time_limit`, `time_bank`, `TurnRules._get_timeout_move` |
| Matches that live for days and survive a server restart | `TurnMatch.to_dict()` / `from_dict()` (store with `SaveSystem`) |
| Spectators and replays | `allow_spectators`, `get_log()`, `replay()` |
| Proof that the shuffle was fair | commitment before, `reveal_seed()` after the match |
| Little traffic and no wasted battery | one small message per move, nothing while idle |

Nothing is active until a game adds a `TurnSession` or creates a `TurnMatch`. A game that does not use the classes does not get the module in a slim export.

## The three classes

* `TurnRules` (you extend it): `_setup`, `_get_active_players`, `_validate_move`, `_apply_move`, `_get_view`, `_get_result`, `_get_timeout_move`. The game state is a plain `Dictionary` that only your rules look at. Use only the `RandomNumberGenerator` you are given (and `TurnMatch.shuffled()`), so a match can be replayed.
* `TurnMatch` (server side, no network code): holds the state, the log and the timers. It also works behind an HTTP server, in a bot, or for an asynchronous game where players come back once a day.
* `TurnSession` (a node): the network side on top of Godot's multiplayer. Same name and path on the server and on every client. Without a peer it is a local host (hot seat, against a bot, a tutorial) with identical code.

## Example: a card duel

The test game `tests/turn_match/duel_rules.gd` (about 70 lines) is a complete rules script: shuffled decks, a hand of three, play a card, draw one, high score wins.

```gdscript
# Server
var match := TurnMatch.new()
match.rules = DuelRules.new()
match.turn_time_limit = 60.0          # seconds per turn
match.time_bank = 120.0               # extra seconds per player, used up as needed
match.start(["alice", "bob"])         # player ids: account names, peer ids, anything but null and -1
$TurnSession.allow_spectators = true
$TurnSession.join_authorizer = func(peer, credentials):
    # Your own login decides who a connection is. null = refused, SPECTATOR = may watch.
    return my_login.player_of(credentials.token)
$TurnSession.host_match(match)

# Client (and the host, for its own seat)
$TurnSession.synced.connect(func(view, seq): show_whole_table(view))
$TurnSession.events_received.connect(func(events, seq): for e in events: animate(e))
$TurnSession.turn_changed.connect(func(active, time_left): update_clock(active, time_left))
$TurnSession.move_rejected.connect(func(id, error, message): shake_card(message))
$TurnSession.join({"token": my_token})
...
$TurnSession.submit_move({"type": "play", "card": 7})
```

### Events and hidden information

`_apply_move` returns what happened as dictionaries. Without a `to` key an event is public. With `to` (a player or an array of players) the event goes in full only to them; everybody else gets the dictionary under `public`, or nothing:

```gdscript
{"type": "draw", "player": p, "card": 7, "to": [p], "public": {"type": "draw", "player": p}}
```

`_get_view(state, viewer)` is what a client gets when it joins or has missed a lot: only what `viewer` may know (`TurnMatch.SPECTATOR` for spectators). **Without `_get_view` nothing is hidden**, so every game with secrets must implement it. The server never sends `get_state()`, `get_log()` or `to_dict()` to a client.

### Reconnecting

The client remembers the last move it saw (`get_last_seq()`). When it connects again, it joins again by itself (`auto_join`) and the server answers with

* nothing new (`current`),
* the events since then (`events`, up to `snapshot_threshold` = 40 moves), or
* a full view (`view`, `synced` signal).

A move that was sent but not answered when the connection broke goes out again after the rejoin. The server recognises it by its move id and answers again without applying it twice; a move made against an older state is refused as `stale` (the player looks again and decides again). ENet gives a reconnecting client a new peer id, so for matches that survive a reconnect use `join_authorizer` to map your own login (a token) to the player id.

### Time

`turn_time_limit` per turn plus a `time_bank` per player: time beyond the limit is taken from the bank. Deadlines are wall clock times (unix seconds), so a saved match keeps running while it is not loaded, and one restored after its deadline times out at once. `TurnSession` polls once a second, and only while a timer exists. For a server with many matches call `TurnMatch.poll()` yourself. A player who runs out of time gets `_get_timeout_move` (pass, play the lowest card) or forfeits if the rules return an empty dictionary. A forfeit is a log entry like a move, so the opponent hears of it as an event. A player who stays away for good runs out of time the same way; there is no separate disconnect rule to learn.

### Long games and restarts

```gdscript
match.move_applied.connect(func(_seq, _player, _events): SaveSystem.save_slot_async("match_" + id, match.to_dict()))
...
var loaded := SaveSystem.load_slot("match_" + id)
var m := TurnMatch.from_dict(loaded.data, DuelRules.new())    # null if the data is damaged
$TurnSession.host_match(m)
```

`to_dict()` is plain data (no objects). It holds secrets: keep it on the server. `from_dict()` checks the data and refuses damaged logs or wrong types instead of trusting them.

### Fairness and replays

At the start the server publishes `get_commitment()`, a hash of the random seed. After the match `reveal_seed()` gives the seed; anyone can check it with `TurnMatch.verify_commitment()` and, if the moves are public, rebuild the match from the public plays (the test does this in a spectator). On the server, `replay()` replays the log from the seed and reports whether the result equals the state, so a state or log edited by hand shows up. It also finds rules that are not deterministic.

## Guarantees and limits

* The author of a move is the seat of the connection. Moves are limited in size (`max_move_bytes`) and rate (`max_moves_per_second`) before the rules see them. The rules still have to check every key and type of a move; a move comes from a client.
* The match state is the server's. A client sees only its view and its events. If your `_get_view` or an event leaks a secret, the engine cannot know; the test game has checks for this that a game can copy.
* Players must not use `null` or the integer `-1` as ids.
* The transport is Godot's multiplayer (reliable, ordered RPCs). Other transports (HTTP polling, a relay service) use `TurnMatch` directly: `submit_move`, `get_sync`, `poll`.
* Not included: matchmaking, lobbies, rankings, rollback or simultaneous real time (that is what `netcode` is for), AI opponents (a bot is a player id that your server code moves with `submit_move`).

## Tests

* `tests/turn_match/run_local.sh GODOT`: rules, hidden information, idempotent moves, stale moves, timers and bank, forfeit, save and restore, tampering, replay and commitment, sync modes, local session.
* `tests/turn_match/run_net.sh GODOT`: one server and four clients over ENet: moves out of turn and a flood are refused, a player drops out on her turn with a move waiting and returns as a new peer, another drops out after his move and catches up with the events he missed, a spectator never receives a hidden card and rebuilds the match from public plays and the revealed seed, a stranger is refused.
