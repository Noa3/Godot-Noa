# Steam export profile

Project > Tools > Build Profiles... > section "Steam" (or the project settings `godot_noa/steam/*`):

- **Create Steam build scripts after desktop exports**: after an export for Windows, Linux or macOS the editor writes into the folder `steam_build` next to the export folder:
  - `app_build_<AppID>.vdf`: a SteamCMD script with the export folder as content (`ContentRoot`), one depot mapping for everything in it.
  - `README.txt`: the call `steamcmd +login <your account> +run_app_build ... +quit`.
- **App ID**: a number from Steamworks. **Depot ID**: empty = App ID + 1 (Valve's usual numbering).
- Debug exports also get `steam_appid.txt` next to the executable so the game knows its app even outside Steam. Release exports do not (Steam sets it itself). A `steam_appid.txt` in the project (`res://`) is never packed into the game.

No credentials: neither account name nor password nor token is stored or written to files; SteamCMD asks for them itself when uploading. The scripts are never written into the Godot project (an export folder inside the project is rejected), app and depot IDs must be plain numbers, and folder names with quotation marks or line breaks are rejected.

The profile complements the Steam extension (Package Manager > Extensions) but contains no Steam files itself. Without the option enabled nothing happens at export. Test: `godot --headless --editor --path tools/godot-noa/tests/steam_export` prints `RESULT: PASS`.
