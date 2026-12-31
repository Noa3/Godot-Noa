# Server as a Docker container

A game that players host themselves can leave the export as a ready container image: small, not running as root, with logs on stdout, a health check and a clean stop. The export writes the files; with one more setting it also builds the image. Nothing is ever pushed anywhere.

## One click

Export preset: platform **Linux**, "Export as dedicated server" (see `SERVER_EXPORT.md`; a slim server template makes the image smaller still). In the options, section **Godot Noa**:

| Option | Meaning |
| --- | --- |
| **Server Docker** | `Off` (default), `Write Files`, or `Write Files and Build Image` (runs `docker build` after the export, `podman` if there is no Docker). Off keeps an export exactly as it was: presets saved before this option write no new files (the simple example Dockerfile of the example files stays). |
| Server Docker Image | Name (and tag) of the image. Empty: named after the program. |
| Server Docker Ports | Ports the server listens on, for example `7777/udp, 8080/tcp`. A number alone is UDP. First port becomes `SERVER_PORT`. |
| Server Docker Base | Own base image. Empty (automatic): `busybox:stable-glibc`, or `ubuntu:rolling` if the program needs a newer glibc than that (see below); C# games: `mcr.microsoft.com/dotnet/runtime-deps:10.0-noble`. |

Set the option to `Write Files` (or `Write Files and Build Image`). Next to the program the export writes `Dockerfile`, `.dockerignore`, `docker-compose.yml` and (if missing) `server.cfg`. Existing files are never overwritten, so changes to them stay.

    docker compose up -d --build        # in the export folder
    docker compose logs -f
    docker attach <name>                # terminal commands of ServerRuntime (leave with Ctrl+P, Ctrl+Q)
    docker compose down                 # stops with SIGTERM; the game gets time to save

Without Compose: the `Run:` line at the top of the Dockerfile.

## What is in the image

- **Small:** base 4.4 MB (BusyBox with glibc) plus program and pack, so a slim server template ends at about 34 MB in total (measured below). No shell tools beyond BusyBox, no package manager.
- **Not root:** user 10001. `/data` is the only writable place (a volume): saves (`user://`), the engine log and the health file. The rest can run `--read-only` (the compose file does), with all capabilities dropped and `no-new-privileges`.
- **No secrets inside:** `server.cfg` and `.env` are in `.dockerignore`. Settings are `SERVER_*` environment variables (`SERVER_PORT`, `SERVER_MAX_PLAYERS`, ... see `SERVER_RUNTIME.md`) or a `server.cfg` mounted read-only to `/app/server.cfg`: the compose file has that line commented out (remove the `#`), because Docker Desktop refuses to mount a folder that is not shared with it (Settings > Resources > File sharing; a project outside the shared folders fails with \"mounts denied\"). Without the mount the settings come from the `environment` block of the compose file. A password goes into a `.env` file next to the compose file.
- **Logs on stdout:** `docker logs` shows the lines while the server runs (ServerRuntime flushes stdout every frame; a pipe would otherwise hold them back for minutes). The compose file rotates the Docker log (10 MB, 3 files). The engine's own log file (`debug/file_logging`) is on the volume; `--server-log` works too.
- **Health check:** ServerRuntime writes the time to `/data/.server-health` every 5 seconds from the main loop (option `health_file`). The image check fails when the file is older than 25 seconds: a frozen game shows as `unhealthy`. A crash ends the container, `restart: unless-stopped` starts it again.
- **Stop:** `STOPSIGNAL SIGTERM`. ServerRuntime emits `shutdown_requested`, closes the game cleanly and exits with code 0 (up to 30 s grace). `docker stop` waits only 10 s by default: use `--stop-timeout 45` (the compose file has `stop_grace_period: 45s`).
- **No build step that runs code:** the Dockerfile has only `COPY` and settings, so an arm64 image builds on an x86_64 computer without emulation (`--platform` is set from the program).
- **Processors:** the platform follows the preset ("Architecture" x86_64 or arm64). 32-bit programs get no image.

## Check before the build (glibc)

The program is dynamically linked against the glibc of the computer that built the export template. The small default image has glibc 2.41. The export reads the version the program needs:

- **Automatic (Server Docker Base empty):** a program that needs more than 2.41 (a template built on a rolling distribution such as Arch or CachyOS, glibc 2.44 in December 2026) gets `ubuntu:rolling` as base. The export says so (INFO message); the image is about 130 MB instead of 34 MB (measured with the test game). Cloud check: `ubuntu:rolling`, `fedora:latest` and `archlinux:latest` had glibc 2.44, `debian:testing-slim` 2.43.
- **Own base or C# game:** the export warns before the build if the known default base is too old, and after a build it starts the program once with `--version` inside the image, so a mismatch shows up at export time with the real message from the loader.
- An existing `Dockerfile` is never overwritten. If its base differs from what this export would use, the export warns and tells you to delete it.

A smaller image needs a template built on an older Linux: the templates of a release are (Ubuntu 24.04, glibc 2.39 or older). If you compile the engine yourself, the script builds in a container, with nothing installed on your computer:

    python3 tools/godot-noa/build_slim_template.py --editor <editor> --project <game> --server --container

The build then runs in `ubuntu:22.04` (glibc 2.35; `--container-base` changes it, the source is copied into a Docker volume that later builds reuse) and the script prints which glibc the result needs (tested in the cloud: the template built in `ubuntu:22.04` needs glibc 2.34, the same game exports and runs in the image with all 30 checks passing; the first build of the builder image and the engine takes about 8 minutes). The builder image installs SCons and `zstandard` with pip, so it needs network access the first time. Such a template runs in the image and on every server with that glibc or newer. A base you set yourself needs a `/bin/sh` with `date` and `stat` for the health check.

## C# games

The export of a C# game has a `data_*` folder with the .NET runtime (self-contained). The Dockerfile then uses `runtime-deps` (glibc, libstdc++, ICU; about 120 MB) and `DOTNET_EnableDiagnostics=0` for the read-only file system. Tested in the cloud with a small C# server project (mono server template, .NET 10, self-contained export): image 228 MB (export folder 114 MB), first C# log line after about 0.6 s, idle memory about 41 MB, health `healthy`, `docker stop` ends in 0 s with exit code 0 and the C# code sees the close request, runs as user 10001. The container uses invariant globalization (`Culture` is invariant) although ICU is present. If the C# build of the export fails, no Docker files are written and no image is built (an error says so). A smaller base without shell (`...-noble-chiseled`) works too, but the health check needs a shell: remove the `HEALTHCHECK` line then.

## Podman

If there is no Docker, `podman` builds (with `--format docker`, otherwise the health check would be dropped). **Not tested.** The compose file works with `podman compose`.

## Measured

Cloud VM (4 cores, Docker 29, Linux x86_64), test game `tests/server_runtime` with a slim server template (29.9 MB, built with `disable_3d` and without X11, Wayland, Vulkan and OpenGL). "Plain" is the example Dockerfile that came before (`debian:stable-slim`, `useradd`, user shell).

| | plain (`debian:stable-slim`) | this image (`busybox:stable-glibc`) |
| --- | --- | --- |
| Image size | 109 MB | **34.3 MB** |
| Container start to first log line | 0.39 to 0.46 s | **0.23 to 0.26 s** |
| Memory idle (12 s, no player) | 25.0 to 25.5 MB | 25.0 to 25.2 MB |
| CPU idle | 0.15 to 0.21 % | 0.16 to 0.18 % |

Memory and CPU come from the program, not from the base, and are equal. The size difference is the base (79 MB against 4.4 MB). A default (not slim) template makes the program larger; see `SERVER_EXPORT.md` for that part.

## Test

`tests/server_docker/run_test.sh <editor> <server template>` exports the test game with the option set to build, then starts the image and checks: files, image exists and has no `server.cfg`, runs as 10001, program folder read-only, `/data` writable, live logs, environment setting reaches the game, health turns `healthy`, turns `unhealthy` when the process is stopped with SIGSTOP, `docker stop` ends with exit code 0 and the game sees the stop request. Needs a running Docker (or `DOCKER=podman`).

## Limits

- Not run: Windows or macOS as the export computer (the executable bit of the program must survive the copy into the build context; Docker Desktop is expected to keep it), a real internet game with players, arm64 containers (an arm64 image builds on x86 and has the right architecture, but cannot be started there without qemu), Podman.
- The image holds no TLS certificates or timezone data (BusyBox base). A game that calls HTTPS needs a base with them (`Server Docker Base`).
- Players reach the server only if the UDP/TCP ports are open on the host and forwarded; the container does not do that.
