# Running games as servers (module `server_runtime`)

Godot can start a game without graphics (`--headless`) and has an export mode "Dedicated Server" (textures, materials and meshes are replaced by placeholders, feature tag `dedicated_server`). What is missing for operation is provided by the singleton `ServerRuntime`: clean shutdown, commands in the terminal and settings from outside. Existing projects do not change; without `--server` or a `dedicated_server` export everything stays off.

## Starting

An export with the feature `dedicated_server` starts the runtime itself. Otherwise `--server` on the command line or a call to `ServerRuntime.start()` in the game is enough:

```
./game.x86_64 --headless -- --server --port=7777 --max-players=8
```

It does not start by itself in the editor.

## Clean shutdown

`SIGTERM` (systemd, Docker), `SIGINT` (Ctrl+C), `SIGHUP`, and on Windows Ctrl+C, Ctrl+Break and closing the console window:

1. `ServerRuntime.shutdown_requested(reason, exit_code)` is sent. Save there and notify the players.
2. All nodes receive `NOTIFICATION_WM_CLOSE_REQUEST`, exactly as for a closed window. Games that already save there need no change.
3. The tree quits. If the game needs longer, it sets `get_tree().auto_accept_quit = false`, finishes its work and calls `get_tree().quit()` itself.
4. After `shutdown_grace_seconds` (30) the shutdown is forced (exit code 1). A second signal quits at once (exit code 130). A normal quit has exit code 0.

## Commands in the terminal

Built in: `help`, `status`, `config`, `players`, `kick <peer-id> [reason]`, `quit` (`stop`, `exit`). Own commands:

```gdscript
ServerRuntime.register_command("say", func(args): broadcast(" ".join(args)), "Says something to everyone.", "say <text>")
```

The function receives the words after the name as a `PackedStringArray` and optionally returns text. A command with the name of a built-in one replaces it (for example `kick`, to send the reason first). Spaces in a word with quotation marks: `say "hello world"`. Without a terminal (systemd, Docker without `-i`, standard input `/dev/null`) everything keeps running; only no commands arrive. A process in the background of a terminal never reads from it (the system would stop it). `--no-console` turns reading off. A call from scripts: `ServerRuntime.execute("status")`.

## Settings

`ServerRuntime.get_option("port", 7777)` reads in this order: command line (`--port=7777`, `--port 7777`, `--max-players=8`, `--no-console`), environment (`SERVER_PORT`, prefix changeable with `env_prefix`), file, default value. The file is `server.cfg` next to the executable, `user://server.cfg` or `res://server.cfg` (the first one that exists) or the path from `--config` / `SERVER_CONFIG`, section `[server]`. The type of the default value decides how it is read (bool, int, float, text); if a text does not fit, there is a warning and the default applies. With `declare_option(name, default, description)` options appear in the `config` command (values of names containing `password`, `secret` or `token` are hidden there).

## Log file

`--server-log=<path>` (or `ServerRuntime.open_log(path, format, max_mb, files)`) writes everything the engine outputs (`print()`, warnings, errors, script errors) with time (UTC) and level to a file: `[2026-12-26T07:30:00Z] [INFO] text` or, with `--server-log-format=json`, one JSON object per line (`time`, `level`, `message`, for errors `fields.where`). At `--server-log-max-mb` (10) the file is renamed to `<path>.1` (older ones move up, `--server-log-files`, 5), and a new start keeps the last run's log as `.1`. `ServerRuntime.log("info", "Player joined", {"id": 4})` writes a line with time and level to the console and the log. The engine's own console stays unchanged (Godot's own log file `debug/file_logging` keeps running if it is on).

## Idle

If the game has a multiplayer server open and nobody is connected, the frame rate is limited to `idle_max_fps` (10, option `--idle-fps`, 0 = off). Measured (4 cores, dummy physics, empty scene): 0.1 % instead of 0.5 % of one core. The gain is small, because Godot without a window already sleeps at about 144 frames per second; it grows with the work a frame costs.

## Limits

- Windows is written but not built or tested. Reading a Windows console cannot be woken; at shutdown the reading thread then stays until the process ends.
- Remote commands (over the network) do not exist yet.
- Slim server template, leaving content out and example files (start script, systemd) are in `SERVER_EXPORT.md`; the container image is in `SERVER_DOCKER.md`.
- `--health-file=<path>` / `SERVER_HEALTH_FILE`: writes the time and the player count to this file every 5 seconds while the main loop runs (for container health checks). Stdout is flushed every frame, so a pipe, a file or `docker logs` shows lines at once.

## Testing

`tests/server_runtime/run_test.sh <Godot executable>` starts a test game as a server and checks signals, commands, settings, forced shutdown and that nothing starts without `--server`. Unit tests: `--test --test-case="*ServerRuntime*"`.
