# Netcode Arena (example project)

The smallest game that uses the whole `netcode` module: an arena in which several players run around and shoot each other. The logic is in two short files, `main.gd` (network, spawning, shooting) and `player.gd` (two functions: read input, simulate one step).

| Building block | Purpose |
| --- | --- |
| `NetClock` | shared clock (60 ticks per second, like physics) |
| `NetPredictor` | your own character reacts at once; the server decides and corrects |
| `NetReplicator` | the server sends the positions of all players, compactly and only what changed |
| `NetInterpolator` | the other players move smoothly |
| `NetLagCompensator` | a shot hits what the shooter saw |

## Starting

1. Open the project `docs/godot-noa/examples/netcode_arena` in the editor.
2. Start two instances (Debug > Run Multiple Instances). In one press "Host", in the other "Join 127.0.0.1".
3. Arrow keys move the character (green), the left mouse button shoots. Hits take health from the other player (bar above the character).

Without a window (for checking): `godot --headless --path . -- --host --bot --seconds=16` and `godot --headless --path . -- --join=127.0.0.1 --bot --seconds=14`; at the end the host prints how many shots would have hit with and without lag compensation.

## When the connection ends

`main.gd` shows how to handle the three cases correctly (most examples forget them, and then calls such as `multiplayer.get_unique_id()` report errors as soon as the host is gone):

| Signal | Meaning | In the example |
| --- | --- | --- |
| `connection_failed` | the host could not be reached (ENet gives up after about 30 s) | message, back to the start screen |
| `server_disconnected` | the host left the game | message, back to the start screen |
| `peer_disconnected` | another player left | their character is removed |

`_end_session()` sets `multiplayer.multiplayer_peer = null`, frees the clock, replicator, lag compensator and all characters, and shows Host/Join again; `_start_session()` rebuilds everything for each game so you can join again without a restart. `_my_id()` returns 0 while there is no connection.

## Testing a bad connection

Without changing code: Project Settings > `netcode/simulation`: turn on `enabled`, set `latency_ms`, `jitter_ms`, `loss_percent`. The connection is created in `main.gd` with `NetSimulatedPeer.wrap_with_project_settings(peer)`; this works only in the editor and in debug builds, an exported game ignores it. On the command line `-- --latency=80 --jitter=20 --loss=5` also works.

Measured (cloud, 50 ms ±10 delay and 2 % loss per side, 25 shots from a bot at the host's displayed position): with lag compensation 25 of 25 hits, without 15.

## For your own game

- Copy `player.gd` (the two functions `_net_gather_input` and `_net_simulate`) and the lines in `_build_net_nodes()` and `_spawn_player()`; a game with a predicted own character needs nothing more.
- The example code deliberately has no menus, no lobby and no scene files except the start scene.
