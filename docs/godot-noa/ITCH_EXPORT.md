# itch.io export profile

Project > Tools > Build Profiles... > section "itch.io" (or the project settings `godot_noa/itch/*`).
It publishes a finished release export on your itch.io page with itch.io's own upload program,
[butler](https://itch.io/docs/butler/) (MIT). butler uploads only the parts of a build that changed.

## Steps

1. Export the game with a **release** preset (Web: file name `index.html`). The editor remembers the last export of every
   platform, in `.godot/godot_noa_itch_exports.json` (not part of the project files, never exported).
2. Build Profiles > itch.io > **Page**: `user/game`, the way it appears in the page address (`user.itch.io/game`).
   **Version** is optional; empty lets itch.io count up.
3. **Install butler...** (only shown when butler is not found): downloads butler once for the editor (extension
   catalog entry `butler`, pinned version, sha256 checked, about 10 MB). Alternatives: butler on the `PATH`, or the editor
   setting `export/godot_noa/butler_path`.
4. **Log in...** runs `butler login`: the browser opens, you allow butler there. The editor shows butler's output.
5. **Upload to itch.io...** lists every selected build (platform, channel, folder, number of files, size) together with the
   page and version. Nothing is sent before **Upload** is pressed there. "Dry run" lets butler check the upload and send nothing.

## Channels

| Export platform | Channel | What is pushed |
| --- | --- | --- |
| Windows | `windows` | the export folder |
| Linux | `linux` | the export folder |
| macOS | `osx` | the exported `.zip` (butler pushes its contents) |
| Web | `html5` | the export folder (needs `index.html` in it) |
| Android | `android` | the export folder (needs an APK; an `.aab` is refused) |

Channel names can be changed in `godot_noa/itch/channel_<platform>`. itch.io decides the platform from words in the channel
name. **First time only**: on the itch.io "Edit game" page the Web channel has to be marked "This file will be played in the
browser" (and the page set to HTML); butler cannot do that. The Web export of GodotN does not need SharedArrayBuffer
unless the project uses threads; if it does, switch "SharedArrayBuffer support" on for the page.

Keep one export folder per platform: a folder with a Windows and a Linux build in it would push both to both channels.

## What is never done

- **No login data is handled by the editor.** butler keeps the login in its own file (`~/.config/itch/butler_creds`, on macOS
  `~/Library/Application Support/itch/butler_creds`) or reads the `BUTLER_API_KEY` environment variable. The editor only
  looks whether that file exists, never reads it, never passes it on a command line, and removes the value of
  `BUTLER_API_KEY` from any text it shows. The project settings hold only the page name, the version text and the channel names.
- Debug exports are refused. A folder with a `project.godot` in it is refused. Nothing is uploaded without the confirmation.
- butler is not part of an exported game and not stored in the repository; it is downloaded from `broth.itch.zone` and
  checked against the sha256 in `misc/noa/extensions/catalog/butler.json` (broth publishes no checksums, the values were
  computed from the pinned 15.32.0 files). To update: change the version in the URLs and recompute the hashes.

## From a script

`godot --headless --export-release "Web" build/web/index.html` then
`butler push --fix-permissions build/web user/game:html5` does the same without the editor.

## Test

`BUTLER_TEST_PATH=<butler> godot --headless --editor --path tools/godot-noa/tests/itch_export` prints `RESULT: PASS`.
It checks the name rules, the export checks, the command line, the remembered exports, the redaction and runs the upload
dialog against the real butler with `--dry-run` (no account, nothing sent). A real upload needs an itch.io account and was not done.
