# Netcode: smooth multiplayer games (module `netcode`)

Godot's multiplayer (`MultiplayerAPI`, `MultiplayerSynchronizer`, `MultiplayerSpawner`, ENet) transmits state reliably but without smoothing: other players' objects jump at the send rate (often 10 to 30 times per second), your own character reacts only after the ping, and hits on the server ignore the delay. The module `modules/netcode` builds on the existing classes in stages. Existing projects do not change; nothing is active until you add a node. If a project uses no class of the module, the slim export leaves it out.

## Stages

| Stage | Content |
| --- | --- |
| 1 | `NetClock` (shared clock and ticks), `NetInterpolator` (show other players' objects smoothly), `NetSnapshotBuffer`, `NetSimulatedPeer` (test a bad connection) |
| 2 | Compact state: `NetBitWriter`/`NetBitReader`, `NetStateSchema` (quantisation, delta), `NetReplicator` (only nearby, only changed, bandwidth limit); exact world positions (`WorldPosition` from `large_world`) |
| 3 | `NetPredictor`: prediction with correction (your own character at once, the server decides, reconciliation by replaying inputs) |
| 4 | `NetLagCompensator`: lag compensation on the server (hits are checked against the state the shooter saw) |
| 5 | `NetRollback`: rollback (optional, for fighting games; all machines play the same game, only inputs travel) |

Turn-based games (card and board games) are not served by this module but by `turn_match`, see [TURNMATCH.md](TURNMATCH.md).

Rules: the server decides; the client's result is never trusted. Positions travel as an exact world position, not as a player's local coordinate (see module `large_world`).

## Stage 1: using it

1. Create a `NetClock` under the root node, on the server and all clients with the same name and path. Without a connection it counts by itself (single player keeps working).
2. On the remote object, add a `NetInterpolator` as a child, enter `properties` (for example `position`, `quaternion`) and set `synchronizer_path` to the `MultiplayerSynchronizer` that replicates these properties. Done: every state that arrives is remembered, and the object is drawn `interpolation_delay` (default 0.1 s) in the past between two states.
3. The owner of the object (multiplayer authority) sees it directly; the node does nothing there (`skip_authority`).

Notes: transmit rotations as `quaternion` or `basis`, not as `rotation` (Euler jumps at the wrap-around). Enter 2D angles in `angle_properties`. `teleport_distance` prevents an object from sliding across the map after a respawn. Delta synchronisation works: properties that the interpolator set itself and that the network did not change keep their last real value.

`NetSimulatedPeer` wraps any `MultiplayerPeer` and delays, loses or duplicates incoming packets (`latency`, `jitter`, `loss`, `duplicate`, a fixed `set_random_seed` for repeatable tests). Reliable packets are never lost; they arrive late, as with a resend; ordered packets stay in order.

## Stage 2: `NetReplicator`

For many objects that change often (players, enemies, projectiles). The server sends each client only what it needs.

1. Create `NetClock` and `NetReplicator` on the server and all clients with the same name and path.
2. Build a `NetStateSchema`: `add_vector3("position", -1000, 1000, 20)`, `add_quaternion("rotation")`, `add_int("health", 0, 100)` ... and set `schema` and `properties` on the replicator (one property name per field, same order, identical on both sides).
3. Register every object on both sides with `register_entity(node)` (the same path gives the same ID; with changing names pass your own ID). A `NetInterpolator` as a child shows the states smoothly (its properties are set).
4. Optionally on the server: `interest_radius` and, per client, `set_peer_view_entity(peer, id)` (the player's own character) or `set_peer_view_position`; `bandwidth_limit` in bytes per second and client.

How it works: every packet has a number; the client acknowledges packets (unreliable, short). For each object the server sends only the fields that have changed by at least one quantisation step relative to the last acknowledged state. If the client lacks the reference state (lost packet, new object), it reports this and receives the full state. Resting objects are repeated only once per second (four times per second while unacknowledged). When leaving range (with 15 % margin so nothing flickers at the edge) the client gets `entity_left`. Damaged or invented packets are discarded; none of them can crash the client. Positions as `WorldPosition` (`add_world_position`) travel exactly (cell as a small integer, offset with e.g. 20 bits).

## Stage 3: `NetPredictor`

For the player's own character: it reacts to inputs at once although the server answers only after the ping. The server still decides; if the client's guess is wrong, it is corrected.

1. Create `NetClock` on the server and clients (`lead_ticks = -1` = automatic).
2. Give the character's script two functions: `_net_gather_input() -> Dictionary` (inputs only, e.g. `{"move": Vector2, "jump": bool}`) and `_net_simulate(input: Dictionary, delta: float)` (moves the character only from input and its own state, without randomness and without the clock; the same function runs on client and server).
3. Create a `NetPredictor` as a child of the character, enter `state_properties` (e.g. `position`, `velocity`) and optionally `visual_path` pointing to a child that carries the graphics (so a correction is smoothed out instead of jumping). The owner is the character's multiplayer authority or `owner_peer`.

Sequence: the client simulates every tick at once and runs ahead of the server by about half the round-trip time (`NetClock.lead_adjust` is tuned automatically from the server's feedback). Per packet it sends the last 6 inputs (unreliable, against loss). The server simulates the character with the owner's inputs (if one is missing, it repeats the last), rejects inputs too far in the future and sends the state back. If the guess deviates by more than `tolerance`, the client applies the server state and replays its inputs since then. Errors up to `snap_distance` glide into place within `correction_smoothing` seconds; larger ones jump. Without a network, as host or in single player, the same simulation runs directly without a detour. Inputs are rounded to the wire format before simulating, otherwise client and server would drift apart.

Measured (`tests/netcode/run_predict.sh`, 60 ticks/s, the character walks on inputs; the server pushes it by 3 at 5 s and by 60 units at 8 s):

| Connection | Corrections | Result |
| --- | --- | --- |
| 0 ms | 2 | steady state exact (deviation under 0.005); the server's interventions (+3 and +60) are corrected; the server misses 0 inputs |
| 50 ms ±10, 5 % loss per side (RTT 150 ms) | 2 | the same, 0 missed inputs |
| 100 ms ±30, 10 % loss per side (RTT 265 ms) | 2 | the same, 1 missed input in 14 s; `lead_adjust` settles at 4 |

On a busy machine (slow frame) several ticks are played in one frame; the clock then shows everyone the newest tick. Whoever needs the tick number (logs, timers, effects) uses `NetPredictor.get_simulating_tick()` (the tick that `_net_gather_input()` or `_net_simulate()` is currently playing, also when replaying after a correction) instead of `NetClock.get_tick()`. `run_predict.sh ... 14 50` makes the server stall for 50 ms once per second: 2 corrections as without the stall, result PASS; with `oldlabels` (log using the clock) FAIL because of a mislabelled tick after every stall.

The "wrong" ticks in the log lie between an intervention of the server and the arrival of the correction at the client (about one round trip), plus a few ticks when the connection starts (the first inputs arrive a few ticks late while the clock is still settling; the client therefore runs 3 ticks further ahead at first, and if the server reports late inputs, the lead grows at once by their lateness instead of by one tick per report). If the owner is not connected, the server simulates nothing and counts nothing as missed.

## Stage 4: `NetLagCompensator`

Without compensation, a shot that was exactly on target in the shooter's picture often misses on the server because the target has moved on. The server therefore remembers where each target was in the last 0.3 s and checks the shot against the moment the shooter saw.

1. Create `NetClock` and `NetLagCompensator` on the server and clients with the same name and path. `view_delay` = the `interpolation_delay` of the `NetInterpolator` (default 0.1 s).
2. Register everything hittable on the server: `lag.add_hitbox(player, "body", NetLagCompensator.SHAPE_CAPSULE, Vector3(0.4, 1.8, 0))`, `add_hitbox(player, "head", SHAPE_SPHERE, Vector3(0.15, 0, 0), Vector3(0, 0.75, 0))`. Sphere, capsule and box are computed (no physics world needed); 2D and 3D work (in 2D the sphere is a circle).
3. When shooting, call `lag.fire(origin, direction)` on the shooter's machine. On the server connect the signal `shot_resolved(peer_id, result)` and apply damage there (`result.valid`, `result.hit`, `result.target`, `result.hitbox`, `result.position`).

The server stays the decider: it never goes back further than `max_rewind` (default 0.3 s; someone with more lag shoots "into the present"), checks that the shot starts near the shooter's own character (`max_origin_distance`; a remote player without a registered character is rejected with `no_shooter`, the host's own shot is not), limits the fire rate (`min_shot_interval`, default 0.01 s; `max_range`) and discards nonsense (NaN, wrong types). For huge and tiny worlds the origin can be a `WorldPosition` and a target can give its `WorldPosition` (`register_target(node, "world_position")`): the distance is then computed exactly from two world positions, and a shot over a very large distance has no rounding error. With `raycast(…, tick)` and `overlap_sphere` you can also run your own checks (explosions, sword swings) in the past.

Measured (`tests/netcode/run_lag.sh`: a bot walks back and forth at up to 240 px/s, circle of radius 20; the client fires every 0.2 s exactly at the shown position, so every shot is a hit in the shooter's eyes; 48 shots):

| Connection | with rewind | without rewind (present) | mean rewind |
| --- | --- | --- | --- |
| 0 ms (RTT 17 ms) | 48 of 48 | 19 | 7 ticks |
| 50 ms ±10, 2 % loss per side (RTT 150 ms) | 48 of 48 | 12 | 11 ticks |
| 100 ms ±30, 5 % loss per side (RTT 270 ms) | 45 of 47 | 10 | 15 ticks (3 shots over the limit, capped at 0.3 s) |

Checked with `large_world` (`tests/netcode/lag_world.gd`, a target 40 million units from the origin, the shooter 300 units beside it): distance 299.0000, difference between two ticks exactly 4.0000; in float32 alone this would not be representable at that distance.

One tick of accuracy: positions are remembered once per tick before the game's physics step.

## Stage 5: `NetRollback` (optional, for fighting games)

For games with few players in which every frame must be exactly the same for everyone and nobody should wait (fighting games, platform brawlers, some sports and racing games). Every machine plays the whole game. Your own input counts at once (after `input_delay`, default 2 frames); the others' inputs are guessed (as last time). When the real input arrives and differs, the game jumps back to the frame with the wrong guess and replays the frames up to now with the right inputs. Only inputs travel (a few bytes per frame, the last 8 in every packet against loss). For shooters with many players, stages 3 and 4 are the right choice.

1. Create `NetClock` (with `lead_ticks = 0`) and `NetRollback` on all machines with the same name and path.
2. Give the node that holds the game four functions: `_net_gather_input() -> Dictionary` (wishes only: bool, int, Vector2 ...), `_net_advance(inputs, delta)` (one frame of the whole game; `inputs` = `{peer_id: Dictionary}`), `_net_save_state()` and `_net_load_state(state)` (everything that counts for the game, as plain data; including the state of the random generator).
3. The host calls `rollback.start()` when everyone is there. On all machines the signal `started` arrives; build the game there (`get_players()` is sorted identically everywhere).

Important: `_net_advance` must be deterministic (same state + same inputs = same next state on every machine): no clock, no `randf()`, only saved state; integers are safest. Every 60 frames (`checksum_interval`) the machines compare a checksum of the confirmed state and report `desync_detected` if one deviates; this exposes a non-deterministic spot immediately during development. If a player is more than `max_rollback_frames` (8) frames behind, the game waits (`is_stalled()`) instead of guessing further. If a player leaves, `player_dropped` is emitted and the game stops. Joining after the start is not possible. Packets go through the host; the delay between two clients is the sum of both connections.

Measured (`tests/netcode/run_rollback.sh`: a small fight, two fighters, integers, a random number in the state; both machines press different keys every frame; at the end a long-confirmed frame is compared with a replay from the inputs alone; 15 s, about 700 frames):

| Connection (per side) | Rollbacks | deepest rollback | waiting frames | checksums | frame = replay |
| --- | --- | --- | --- | --- | --- |
| 0 ms | 0 | 0 | 0 | equal | yes, both machines |
| 50 ms ±10, 5 % loss | 482 | 5 to 6 frames | 0 | equal | yes, both machines |
| 100 ms ±30, 10 % loss | 388 | 8 frames | 10 to 14 | equal | yes, both machines |
| 200 ms ±50, 10 % loss | 226 | 8 frames | 738 (the game waits almost constantly) | equal | yes, both machines |

The higher the ping, the more often and the deeper; from about 130 ms (8 frames) of latency between the players, the game waits, as intended, instead of showing wrong states. The result stays exactly equal on both machines in all cases.

## Huge worlds: every player with their own origin (module `large_world`)

In a huge world each machine shifts its own zero point (`FloatingOrigin`) at its own times so that its numbers stay small. The same `Vector3` then means a different place on every machine. The netcode therefore **never** computes or sends with these local numbers but with the exact `WorldPosition` (cell and offset). The developer does not have to write anything special: if the build contains `large_world`, the following happens by itself.

| Building block | What happens by itself |
| --- | --- |
| `NetPredictor` | The position (`global_position`, or `position_property`) is kept and sent as an exact world position. History, reconciliation and replay run on it, so everything stays right when a machine shifts its origin. `_net_simulate()` runs in a frame around the centre of its own cell (small numbers, identical on every machine): 100 km or 1000 km from the zero point, the character moves as precisely as at the origin. The node is then placed where its own origin sees the place. |
| `NetReplicator` | A field `add_world_position("global_position")` on a `Vector3` property sends the object's exact position (that of the `NetPredictor` on it, otherwise the position from its own zero point). The range (`interest_radius`) is measured exactly. |
| `NetInterpolator` | Shows the received world position in every frame where its own origin sees it. A machine that has just shifted its origin shows the other player at the same place in the world. |
| `NetLagCompensator` | The history of the targets (rewind) consists of exact world positions. `fire(origin, direction)` with a `Vector3` (coordinates of its own machine) turns it into a `WorldPosition` before sending; the server checks the shot there, wherever the machines' origins lie, even with a shift between shot and hit. A server without any `FloatingOrigin` (dedicated server) works just as well. |

This is how a developer sees it (only two things are new): set the start point exactly and convert the result of a shot into local coordinates.

```gdscript
# When the character appears (server and owner): exact, not via position, if far from the zero point
$NetPredictor.set_world_position(WorldPosition.from_doubles(100000.0, 0.0, 0.0))

# Shot: origin and direction as before, in your own coordinates
lag.fire(global_position, direction, 250.0)

# On the server, shot_resolved delivers origin/hit as a WorldPosition; to display on a machine:
var local: Vector3 = floating_origin.to_local(result.position)
```

Applies to `Node3D` characters. Rules: `use_world_position` (default on) must be the same on server and clients; turn `simulate_in_cell_frame` off if `_net_simulate()` depends on things around the character that sit at their place in this machine's world (e.g. collision with `move_and_slide`); the character then computes at its place, and that is exact only near its own origin. Collision and physics over large distances remain a matter of streaming (`WorldStreamer3D`). Rollback (`NetRollback`) with WorldPosition and more than two players is not available yet.

Measured (`tests/netcode/run_large.sh`, cloud, two processes over ENet): player A (host) at +100 km, player B at −100 km from the zero point, each machine shifts its origin every 1.7 s or 2.3 s by one cell (plus the automatic tracking); at 6 s the server puts B next to A; then both shoot at each other every 0.3 s (hit sphere 0.4 m, targets move at 5 to 8 m/s):

| Connection | B's prediction after the meeting | A on B (after the meeting) | Shots with rewind | without rewind |
| --- | --- | --- | --- | --- |
| 50 ms ±10, 2 % loss | largest error 0.10 mm, one correction (the displacement by 204 km) | 95 % under 1 to 5 cm | 84 of 84 | 13 to 14 of 39 |
| 100 ms ±20, 5 % loss | 0.10 mm | 95 % under 32 cm | 82 of 83 | 9 of 38 |
| 50 ms, server without `FloatingOrigin` | 0.10 mm | 95 % under 5 cm | 84 of 84 | 13 to 14 of 39 |

## Getting started: example project and testing a bad connection

- `docs/godot-noa/examples/netcode_arena`: a small game with all building blocks (predicted own character, smooth remote players, hits with lag compensation) in two short scripts, with a README. It also runs without a window as a test (cloud: 25 of 25 shots hit with lag compensation, 15 without, at 50 ms ±10 and 2 % loss).
- A bad connection without code: Project Settings > `netcode/simulation` (`enabled`, `latency_ms`, `jitter_ms`, `loss_percent`, `duplicate_percent`) and, when creating the connection, `multiplayer.multiplayer_peer = NetSimulatedPeer.wrap_with_project_settings(peer)`. It works only in the editor and in debug builds (an exported game ignores it even if the setting stayed on) and prints a warning at start that it is simulating.

## Measurements (two processes, ENet on loopback, server sends 10 Hz, client 60 frames/s)

The object moves on a known curve of the server time; the client logs every frame (`tests/netcode`).

| Connection | Display | Frames without movement | Distance from the target position |
| --- | --- | --- | --- |
| 0 ms | raw | 85 % | 20 px mean |
| 80 ms ±20, 5 % loss (per side) | raw | 85 % | 50 px mean, 90 px (95 %) |
| 80 ms ±20, 5 % loss (per side) | `NetInterpolator`, 0.2 s | 0 % | 6 px mean, 11 px (95 %) |
| 150 ms ±50, 10 % loss (per side) | `NetInterpolator`, 0.25 s | 0 % | 6 px mean, 14 px (95 %) |

Deviation of the client's clock from the server time: 2 to 7 ms (at 200 to 400 ms ping). The distance from the target position is computed against the set delay.

### Stage 2: 60 objects (every second one moves, 20 Hz), one client, ENet on loopback

`tests/netcode/run_repl.sh`. One state: position (Vector2, 16 bits per axis) and health (0 to 100). For comparison: unpacked, about 28 bytes per object and transmission (Variant encoding of Godot's MultiplayerSynchronizer, estimated), so 60 × 20 × 28 ≈ 33 KB/s.

| Connection | Range | Server sends | Error of the displayed position |
| --- | --- | --- | --- |
| 0 ms, no loss | all 60 | 4.0 KB/s | 0.7 px mean |
| 50 ms ±10, 5 % loss per side | 500 px (about 13 of 60 visible) | 0.68 KB/s | 0.7 px mean, 15 px worst case |
| the same, limit 400 B/s | 500 px | 0.24 KB/s | 2.1 px mean |

## Running the tests

    bin/godot.<platform>.editor... --headless --test --test-case="*NetClock*,*NetSnapshotBuffer*,*NetSimulatedPeer*,*NetInterpolator*"
    tests/netcode/run_test.sh <godot-binary> [latency] [jitter] [loss] [raw|interp] [delay] [seconds]
    tests/netcode/run_repl.sh <godot-binary> [latency] [jitter] [loss] [radius] [limit] [seconds]
    tests/netcode/run_predict.sh <godot-binary> [latency] [jitter] [loss] [seconds] [stall_ms] [oldlabels]
    tests/netcode/run_lag.sh <godot-binary> [latency] [jitter] [loss] [seconds]
    tests/netcode/run_kick.sh <godot-binary> [1 = kick the client at once]
    tests/netcode/run_rollback.sh <godot-binary> [latency] [jitter] [loss] [seconds]
    <godot-binary with large_world> --headless --path tests/netcode --script lag_world.gd
    tests/netcode/run_large.sh <godot-binary with large_world> [latency] [jitter] [loss] [seconds] [--noorigin]

`run_predict.sh` evaluates wrong ticks after the two pushes and at the start; small deviations at single places count as explained only if the server reports lost inputs there (one place per lost input, at most 6 units), otherwise FAIL (so a missing `get_simulating_tick()` is still detected, but packet loss no longer makes the test fail by chance).

Builds without 2D or without 3D (`disable_2d=yes`, `disable_3d=yes`) build and link: `NetLagCompensator` takes only the available node kind as a target there. Tested with `disable_3d` (template, link probe) and with `disable_2d`.

## Removing the module

`modules/netcode`. With `module_netcode_enabled=no` it is not in the build.
