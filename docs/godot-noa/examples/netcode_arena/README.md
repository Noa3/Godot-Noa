# Netcode Arena (Beispielprojekt)

Das kleinste Spiel, das das ganze Modul `netcode` benutzt: eine Arena, in der mehrere Spieler laufen und aufeinander schießen. Die Logik steht in zwei kurzen Dateien, `main.gd` (Netz, Spawnen, Schießen) und `player.gd` (zwei Funktionen: Eingabe lesen, einen Schritt simulieren).

| Baustein | Wofür |
| --- | --- |
| `NetClock` | gemeinsame Uhr (60 Ticks pro Sekunde wie die Physik) |
| `NetPredictor` | die eigene Figur reagiert sofort, der Server entscheidet und korrigiert |
| `NetReplicator` | der Server schickt die Positionen aller Spieler, klein und nur das Geänderte |
| `NetInterpolator` | die anderen Spieler bewegen sich glatt |
| `NetLagCompensator` | ein Schuss trifft, was der Schütze gesehen hat |

## Starten

1. Projekt `docs/godot-noa/examples/netcode_arena` im Editor öffnen.
2. Zwei Instanzen starten (Debug > Run Multiple Instances). In der einen "Host", in der anderen "Join 127.0.0.1" drücken.
3. Pfeiltasten bewegen die Figur (grün), die linke Maustaste schießt. Treffer ziehen dem anderen Spieler Lebenspunkte ab (Balken über der Figur).

Ohne Fenster (zum Prüfen): `godot --headless --path . -- --host --bot --seconds=16` und `godot --headless --path . -- --join=127.0.0.1 --bot --seconds=14`; der Host schreibt am Ende, wie viele Schüsse mit und ohne Lag-Ausgleich getroffen hätten.

## Wenn die Verbindung endet

`main.gd` zeigt, wie man die drei Fälle richtig behandelt (die meisten Beispiele vergessen sie, und dann melden Aufrufe wie `multiplayer.get_unique_id()` Fehler, sobald der Host weg ist):

| Signal | Bedeutung | Im Beispiel |
| --- | --- | --- |
| `connection_failed` | Der Host war nicht zu erreichen (ENet gibt nach etwa 30 s auf) | Meldung, zurück zum Startbildschirm |
| `server_disconnected` | Der Host hat das Spiel verlassen | Meldung, zurück zum Startbildschirm |
| `peer_disconnected` | Ein anderer Spieler ist gegangen | seine Figur wird entfernt |

`_end_session()` setzt `multiplayer.multiplayer_peer = null`, gibt Uhr, Replikator, Lag-Ausgleich und alle Figuren frei und zeigt Host/Join wieder an; `_start_session()` baut für jedes Spiel alles neu auf, damit man ohne Neustart erneut beitreten kann. `_my_id()` gibt 0 zurück, solange keine Verbindung besteht.

## Schlechte Verbindung testen

Ohne Code zu ändern: Project Settings > `netcode/simulation`: `enabled` einschalten, `latency_ms`, `jitter_ms`, `loss_percent` setzen. Die Verbindung wird in `main.gd` mit `NetSimulatedPeer.wrap_with_project_settings(peer)` erzeugt; das wirkt nur im Editor und in Debug-Builds, ein exportiertes Spiel ignoriert es. Auf der Kommandozeile geht auch `-- --latency=80 --jitter=20 --loss=5`.

Gemessen (Cloud, 50 ms ±10 Verzögerung und 2 % Verlust je Seite, 25 Schüsse eines Bots auf die gezeigte Position des Hosts): mit Lag-Ausgleich 25 von 25 Treffern, ohne 15.

## Für das eigene Spiel

- Kopiere `player.gd` (die beiden Funktionen `_net_gather_input` und `_net_simulate`) und die Zeilen in `_build_net_nodes()` und `_spawn_player()`; mehr braucht ein Spiel mit vorhergesagter eigener Figur nicht.
- Der Beispielcode hat bewusst keine Menüs, keine Lobby und keine Szenendateien außer der Startszene.
