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

## Schlechte Verbindung testen

Ohne Code zu ändern: Project Settings > `netcode/simulation`: `enabled` einschalten, `latency_ms`, `jitter_ms`, `loss_percent` setzen. Die Verbindung wird in `main.gd` mit `NetSimulatedPeer.wrap_with_project_settings(peer)` erzeugt; das wirkt nur im Editor und in Debug-Builds, ein exportiertes Spiel ignoriert es. Auf der Kommandozeile geht auch `-- --latency=80 --jitter=20 --loss=5`.

Gemessen (Cloud, 50 ms ±10 Verzögerung und 2 % Verlust je Seite, 25 Schüsse eines Bots auf die gezeigte Position des Hosts): mit Lag-Ausgleich 25 von 25 Treffern, ohne 15.

## Für das eigene Spiel

- Kopiere `player.gd` (die beiden Funktionen `_net_gather_input` und `_net_simulate`) und die Zeilen in `_build_net_nodes()` und `_spawn_player()`; mehr braucht ein Spiel mit vorhergesagter eigener Figur nicht.
- Der Beispielcode hat bewusst keine Menüs, keine Lobby und keine Szenendateien außer der Startszene.
