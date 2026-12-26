# Netcode: flüssige Multiplayer-Spiele (Modul `netcode`)

Godots Multiplayer (`MultiplayerAPI`, `MultiplayerSynchronizer`, `MultiplayerSpawner`, ENet) überträgt Zustände zuverlässig, aber ohne Glättung: Fremde Objekte springen mit der Senderate (oft 10 bis 30 mal pro Sekunde), eigene Spielfiguren reagieren erst nach dem Ping, und Treffer auf dem Server berücksichtigen die Verzögerung nicht. Das Modul `modules/netcode` baut das in Stufen auf den vorhandenen Klassen auf. Bestehende Projekte ändern sich nicht; nichts ist aktiv, bis man einen Knoten hinzufügt. Nutzt ein Projekt keine Klasse des Moduls, lässt es der Slim-Export weg.

## Stufenplan

| Stufe | Inhalt | Stand |
| --- | --- | --- |
| 1 | `NetClock` (gemeinsame Uhr und Ticks), `NetInterpolator` (fremde Objekte glatt zeigen), `NetSnapshotBuffer`, `NetSimulatedPeer` (schlechte Verbindung testen) | dieser PR |
| 2 | Kompakter Zustand: Quantisierung, Delta gegen bestätigten Stand, nur Nahes senden; exakte Weltpositionen (`WorldPosition` aus `large_world`) | geplant |
| 3 | Vorhersage mit Korrektur (eigene Figur sofort, Server entscheidet, Abgleich per Wiederholung der Eingaben) | geplant |
| 4 | Lag-Ausgleich auf dem Server (Treffer gegen den Zustand, den der Schütze gesehen hat) | geplant |
| 5 | Rollback (optional, für Kampfspiele) | geplant |

Regeln: Der Server entscheidet, dem Ergebnis des Clients wird nie vertraut. Positionen reisen als exakte Weltposition, nicht als lokale Koordinate eines Spielers (siehe Modul `large_world`).

## Stufe 1 benutzen

1. `NetClock` unter dem Wurzelknoten anlegen, auf Server und allen Clients mit gleichem Namen und Pfad. Ohne Verbindung zählt er selbst (Einzelspieler geht weiter).
2. Am fremden Objekt einen `NetInterpolator` als Kind anlegen, `properties` eintragen (zum Beispiel `position`, `quaternion`) und `synchronizer_path` auf den `MultiplayerSynchronizer` setzen, der diese Eigenschaften repliziert. Fertig: Jeder angekommene Zustand wird gemerkt, das Objekt wird `interpolation_delay` (Standard 0,1 s) in der Vergangenheit zwischen zwei Zuständen gezeichnet.
3. Der Besitzer des Objekts (Multiplayer-Authority) sieht es direkt, der Knoten tut dort nichts (`skip_authority`).

Hinweise: Drehungen als `quaternion` oder `basis` übertragen, nicht als `rotation` (Euler springt beim Umbruch). 2D-Winkel in `angle_properties` eintragen. `teleport_distance` verhindert, dass ein Objekt nach einem Respawn quer über die Karte gleitet. Delta-Synchronisation geht: Eigenschaften, die der Interpolator selbst gesetzt hat und die das Netz nicht geändert hat, behalten ihren letzten echten Wert.

`NetSimulatedPeer` umhüllt einen beliebigen `MultiplayerPeer` und verzögert, verliert oder verdoppelt ankommende Pakete (`latency`, `jitter`, `loss`, `duplicate`, feste `set_random_seed` für wiederholbare Tests). Zuverlässige Pakete gehen nie verloren, sie kommen verspätet an wie bei einer erneuten Sendung; geordnete Pakete bleiben in Reihenfolge.

## Gemessen (zwei Prozesse, ENet auf Loopback, Server sendet 10 Hz, Client 60 Bilder/s)

Das Objekt bewegt sich auf einer bekannten Kurve der Serverzeit; der Client protokolliert jedes Bild (`tests/netcode`).

| Verbindung | Anzeige | Bilder ohne Bewegung | Abstand vom Sollort |
| --- | --- | --- | --- |
| 0 ms | roh | 85 % | 20 px Mittel |
| 80 ms ±20, 5 % Verlust (je Seite) | roh | 85 % | 50 px Mittel, 90 px (95 %) |
| 80 ms ±20, 5 % Verlust (je Seite) | `NetInterpolator`, 0,2 s | 0 % | 6 px Mittel, 11 px (95 %) |
| 150 ms ±50, 10 % Verlust (je Seite) | `NetInterpolator`, 0,25 s | 0 % | 6 px Mittel, 14 px (95 %) |

Abweichung der Uhr des Clients von der Serverzeit: 2 bis 7 ms (bei 200 bis 400 ms Ping). Der Abstand vom Sollort ist gegen den eingestellten Rückstand gerechnet.

## Test selbst ausführen

    bin/godot.<plattform>.editor... --headless --test --test-case="*NetClock*,*NetSnapshotBuffer*,*NetSimulatedPeer*,*NetInterpolator*"
    tests/netcode/run_test.sh <godot-binary> [latency] [jitter] [loss] [raw|interp] [delay] [seconds]

## Modul entfernen

`modules/netcode`. Mit `module_netcode_enabled=no` ist es nicht im Build.
