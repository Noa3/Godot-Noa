# Steam-Exportprofil

Projekt > Werkzeuge > Build Profiles... > Abschnitt "Steam" (oder Projekteinstellungen `godot_noa/steam/*`):

- **Create Steam build scripts after desktop exports**: nach einem Export für Windows, Linux oder macOS schreibt der Editor in den Ordner `steam_build` neben dem Export-Ordner:
  - `app_build_<AppID>.vdf`: SteamCMD-Skript mit dem Export-Ordner als Inhalt (`ContentRoot`), eine Depot-Zuordnung für alles darin.
  - `README.txt`: der Aufruf `steamcmd +login <dein Konto> +run_app_build ... +quit`.
- **App ID**: Zahl aus Steamworks. **Depot ID**: leer = App ID + 1 (Valves übliche Zählung).
- Debug-Exporte bekommen zusätzlich `steam_appid.txt` neben die Programmdatei, damit das Spiel auch außerhalb von Steam die App kennt. Release-Exporte nicht (Steam setzt sie selbst). Eine `steam_appid.txt` im Projekt (`res://`) wird nie ins Spiel gepackt.

Keine Anmeldedaten: weder Kontoname noch Passwort noch Token werden gespeichert oder in Dateien geschrieben; SteamCMD fragt beim Hochladen selbst. Die Skripte werden nie in das Godot-Projekt geschrieben (ein Export-Ordner innerhalb des Projekts wird abgelehnt), App- und Depot-ID müssen reine Zahlen sein, Ordnernamen mit Anführungszeichen oder Zeilenumbrüchen werden abgelehnt.

Das Profil ergänzt die Steam-Erweiterung (Paketmanager > Extensions), enthält aber selbst keine Steam-Dateien. Ohne eingeschaltete Option passiert beim Export nichts. Test: `godot --headless --editor --path tools/godot-noa/tests/steam_export` gibt `RESULT: PASS` aus.
