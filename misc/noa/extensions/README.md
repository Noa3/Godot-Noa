# Downloadable extensions (Steam, Discord, Xbox)

Decision: integrations that need a third-party SDK or an account do not go into the editor but come as an extension that the developer loads when needed. Twitch, Kick and OBS are dropped for now. No SDK files are in this repository.

## Steam: GodotSteam

We build no Steam module of our own. The Blazium module `steam` stays out. Instead the existing **GodotSteam GDExtension** is offered.

| Item | State (read from project pages, not tried out) |
|---|---|
| Licence | MIT (Codeberg, file `license.md`) |
| Origin | `codeberg.org/godotsteam/godotsteam`, branch `godot4`, version 4.24. The old GitHub repo is archived. |
| Godot versions | Target 4.4 and newer; the changelog mentions fixes for 4.6 and 4.7. Nothing is documented for 4.9-dev. |
| Steamworks SDK | The zip contains Valve's Steam API libraries (Valve's licence); the consent text says so. The developer needs a Steam developer account. |
| Integration | Copy the GDExtension to `addons/godotsteam/`; no change to the engine |

Flow in GodotN (implemented in the package manager):
1. The developer chooses "GodotSteam" in the extension catalogue (`catalog/steam.json`).
2. A notice names the Steamworks SDK terms; the developer confirms that they accept them themselves.
3. The editor downloads the release from the upstream site onto the developer's machine into `addons/godotsteam/`.
4. The developer gets the SDK themselves and puts the `steam_api` library next to it.

Open and not checked: whether the published binaries load in GodotN 4.9-dev (GDExtensions are built compatible with older versions, but a test with 4.9-dev is missing), the exact names of the release files and whether an own build with `api_version` for 4.9 is needed. The hosts `codeberg.org` and `godotsteam.com` were not reachable from the environment where this was written.

## Discord and Xbox (checked, not downloadable for now)

Both have catalogue files (`discord.json`, `xbox.json`) with a `status`, but they are **not** in `index.json`.

- **Discord:** the Social SDK terms (valid from 2025-03-17) allow use and distribution only embedded in your own application and forbid copying, redistributing and modifying the SDK. An extension with SDK binaries from us would be redistribution. The community wrapper `DiscordGodot/SocialSDK` has only one commit "init" (2026-07), no readable licence and no version information. So it is not included.
- **Xbox:** Microsoft's `XBOX-Godot-Sample` is MIT (wrapper), a GDExtension for GDK, Xbox services and PlayFab, Xbox on PC only, tested by Microsoft with Godot 4.7.1, explicitly sample code without an update cadence. It is published as source only; a finished release to download is not known. To be included once release files exist or a build step is wanted.

## Catalogue format (as in the package manager, `docs/godot-noa/PACKAGES.md`)

`catalog/index.json` lists the entries (`{"entries": ["steam.json"]}`), with one JSON file per entry containing `id`, `name`, `version`, `description`, `install_to` (`res://addons/<folder>`), `download_url` (https only, a fixed link to the zip), `sha256` (hash of the zip file) and `requires_user_consent {title,text}`. Without a valid `sha256` nothing is installed; `release_api` no longer exists. The hash must be computed from the real official file, never guessed.

**State:** `steam.json` is complete (link and sha256 computed from the real file, not unpacked, not executed) and is in `index.json`. Besides the MIT-licensed GodotSteam, the zip contains Valve's `libsteam_api`/`steam_api64` (Valve's Steamworks licence); the consent text says so. The zip has `addons/` at its root; the package manager strips a single top-level folder, here `addons`, which would put the files in the wrong place. To check. The updater in the zip is not activated. Whether the binaries load in GodotN 4.9-dev is **not checked** (PC test).
