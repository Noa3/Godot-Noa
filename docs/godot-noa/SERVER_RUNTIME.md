# Spiele als Server betreiben (Modul `server_runtime`)

Godot kann ein Spiel ohne Grafik starten (`--headless`) und hat einen Export-Modus „Dedicated Server“ (Texturen, Materialien und Meshes werden durch Platzhalter ersetzt, Feature-Tag `dedicated_server`). Was für den Betrieb fehlt, bringt das Singleton `ServerRuntime`: sauberes Beenden, Befehle im Terminal und Einstellungen von außen. Bestehende Projekte ändern sich nicht; ohne `--server` oder `dedicated_server`-Export bleibt alles aus.

## Starten

Ein Export mit dem Feature `dedicated_server` startet die Laufzeit selbst. Sonst reicht `--server` auf der Kommandozeile oder ein Aufruf von `ServerRuntime.start()` im Spiel:

```
./spiel.x86_64 --headless -- --server --port=7777 --max-players=8
```

Im Editor startet sie nicht von selbst.

## Sauber beenden

`SIGTERM` (systemd, Docker), `SIGINT` (Strg+C), `SIGHUP` und unter Windows Strg+C, Strg+Pause und das Schließen des Konsolenfensters:

1. `ServerRuntime.shutdown_requested(reason, exit_code)` wird gesendet. Dort speichern und den Spielern Bescheid geben.
2. Alle Knoten bekommen `NOTIFICATION_WM_CLOSE_REQUEST`, genau wie bei einem geschlossenen Fenster. Spiele, die dort schon speichern, brauchen keine Änderung.
3. Der Baum beendet sich. Braucht das Spiel länger, setzt es `get_tree().auto_accept_quit = false`, arbeitet fertig und ruft selbst `get_tree().quit()`.
4. Nach `shutdown_grace_seconds` (30) wird das Beenden erzwungen (Exit-Code 1). Ein zweites Signal beendet sofort (Exit-Code 130). Normales Beenden hat den Exit-Code 0.

## Befehle im Terminal

Eingebaut: `help`, `status`, `config`, `players`, `kick <peer-id> [Grund]`, `quit` (`stop`, `exit`). Eigene Befehle:

```gdscript
ServerRuntime.register_command("say", func(args): broadcast(" ".join(args)), "Sagt allen etwas.", "say <Text>")
```

Die Funktion bekommt die Wörter nach dem Namen als `PackedStringArray` und gibt optional einen Text zurück. Ein Befehl mit dem Namen eines eingebauten ersetzt diesen (zum Beispiel `kick`, um vorher den Grund zu senden). Leerzeichen in einem Wort mit Anführungszeichen: `say "hallo Welt"`. Ohne Terminal (systemd, Docker ohne `-i`, Standardeingabe `/dev/null`) läuft alles weiter, es kommen nur keine Befehle an. Ein Prozess im Hintergrund eines Terminals liest nie davon (das System würde ihn anhalten). `--no-console` schaltet das Lesen ab. Ein Aufruf aus Skripten: `ServerRuntime.execute("status")`.

## Einstellungen

`ServerRuntime.get_option("port", 7777)` liest in dieser Reihenfolge: Kommandozeile (`--port=7777`, `--port 7777`, `--max-players=8`, `--no-console`), Umgebung (`SERVER_PORT`, Vorsilbe mit `env_prefix` änderbar), Datei, Standardwert. Die Datei ist `server.cfg` neben der Programmdatei, `user://server.cfg` oder `res://server.cfg` (die erste, die es gibt) oder der Pfad aus `--config` / `SERVER_CONFIG`, Abschnitt `[server]`. Der Typ des Standardwerts bestimmt das Lesen (bool, int, float, Text); passt ein Text nicht, gibt es eine Warnung und der Standardwert gilt. Mit `declare_option(name, default, beschreibung)` erscheinen Optionen im Befehl `config` (Werte von Namen mit `password`, `secret` oder `token` werden dort verdeckt).

## Logdatei

`--server-log=<Pfad>` (oder `ServerRuntime.open_log(pfad, format, max_mb, dateien)`) schreibt alles, was die Engine ausgibt (`print()`, Warnungen, Fehler, Skriptfehler), mit Zeit (UTC) und Stufe in eine Datei: `[2026-12-26T07:30:00Z] [INFO] Text` oder mit `--server-log-format=json` je Zeile ein JSON-Objekt (`time`, `level`, `message`, bei Fehlern `fields.where`). Die Datei wird bei `--server-log-max-mb` (10) umbenannt in `<Pfad>.1` (ältere rücken nach, `--server-log-files`, 5), ein neuer Start hebt das Log des letzten Laufs als `.1` auf. `ServerRuntime.log("info", "Spieler beigetreten", {"id": 4})` schreibt eine Zeile mit Zeit und Stufe auf die Konsole und ins Log. Die Konsole der Engine selbst bleibt unverändert (Godots eigene Logdatei `debug/file_logging` läuft weiter, wenn sie an ist).

## Leerlauf

Hat das Spiel einen Multiplayer-Server offen und niemand ist verbunden, wird die Bildrate auf `idle_max_fps` (10, Option `--idle-fps`, 0 = aus) begrenzt. Gemessen (4 Kerne, Dummy-Physik, leere Szene): 0,1 % statt 0,5 % eines Kerns. Der Gewinn ist klein, weil Godot ohne Fenster schon mit etwa 144 Bildern pro Sekunde schläft; er wächst mit der Arbeit, die ein Bild kostet.

## Grenzen

- Windows ist geschrieben, aber nicht gebaut oder getestet. Das Lesen einer Windows-Konsole lässt sich nicht aufwecken; beim Beenden bleibt der Lese-Thread dann liegen, bis der Prozess endet.
- Entfernte Befehle (über das Netz) gibt es noch nicht.
- Schlanke Server-Vorlage, Inhalte weglassen und Beispieldateien (Start-Skript, systemd, Dockerfile) stehen in `SERVER_EXPORT.md`.

## Testen

`tests/server_runtime/run_test.sh <Godot-Programm>` startet ein Testspiel als Server und prüft Signale, Befehle, Einstellungen, erzwungenes Beenden und dass ohne `--server` nichts startet. Einheitstests: `--test --test-case="*ServerRuntime*"`.
