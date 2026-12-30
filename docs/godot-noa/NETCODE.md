# Netcode: flüssige Multiplayer-Spiele (Modul `netcode`)

Godots Multiplayer (`MultiplayerAPI`, `MultiplayerSynchronizer`, `MultiplayerSpawner`, ENet) überträgt Zustände zuverlässig, aber ohne Glättung: Fremde Objekte springen mit der Senderate (oft 10 bis 30 mal pro Sekunde), eigene Spielfiguren reagieren erst nach dem Ping, und Treffer auf dem Server berücksichtigen die Verzögerung nicht. Das Modul `modules/netcode` baut das in Stufen auf den vorhandenen Klassen auf. Bestehende Projekte ändern sich nicht; nichts ist aktiv, bis man einen Knoten hinzufügt. Nutzt ein Projekt keine Klasse des Moduls, lässt es der Slim-Export weg.

## Stufenplan

| Stufe | Inhalt | Stand |
| --- | --- | --- |
| 1 | `NetClock` (gemeinsame Uhr und Ticks), `NetInterpolator` (fremde Objekte glatt zeigen), `NetSnapshotBuffer`, `NetSimulatedPeer` (schlechte Verbindung testen) | dieser PR |
| 2 | Kompakter Zustand: `NetBitWriter`/`NetBitReader`, `NetStateSchema` (Quantisierung, Delta), `NetReplicator` (nur Nahes, nur Geändertes, Bandbreitenlimit); exakte Weltpositionen (`WorldPosition` aus `large_world`) | Stufe 2 (PR auf Stufe 1 gestapelt) |
| 3 | `NetPredictor`: Vorhersage mit Korrektur (eigene Figur sofort, Server entscheidet, Abgleich per Wiederholung der Eingaben) | Stufe 3 (PR auf Stufe 2 gestapelt) |
| 4 | `NetLagCompensator`: Lag-Ausgleich auf dem Server (Treffer gegen den Zustand, den der Schütze gesehen hat) | Stufe 4 (PR auf Stufe 3 gestapelt) |
| 5 | `NetRollback`: Rollback (optional, für Kampfspiele; alle Rechner spielen dasselbe Spiel, nur Eingaben reisen) | Stufe 5 (PR auf dem Beispiel-PR gestapelt) |

Für rundenbasierte Spiele (Karten- und Brettspiele) ist nicht dieses Modul gedacht, sondern `turn_match`, siehe [TURNMATCH.md](TURNMATCH.md).

Regeln: Der Server entscheidet, dem Ergebnis des Clients wird nie vertraut. Positionen reisen als exakte Weltposition, nicht als lokale Koordinate eines Spielers (siehe Modul `large_world`).

## Stufe 1 benutzen

1. `NetClock` unter dem Wurzelknoten anlegen, auf Server und allen Clients mit gleichem Namen und Pfad. Ohne Verbindung zählt er selbst (Einzelspieler geht weiter).
2. Am fremden Objekt einen `NetInterpolator` als Kind anlegen, `properties` eintragen (zum Beispiel `position`, `quaternion`) und `synchronizer_path` auf den `MultiplayerSynchronizer` setzen, der diese Eigenschaften repliziert. Fertig: Jeder angekommene Zustand wird gemerkt, das Objekt wird `interpolation_delay` (Standard 0,1 s) in der Vergangenheit zwischen zwei Zuständen gezeichnet.
3. Der Besitzer des Objekts (Multiplayer-Authority) sieht es direkt, der Knoten tut dort nichts (`skip_authority`).

Hinweise: Drehungen als `quaternion` oder `basis` übertragen, nicht als `rotation` (Euler springt beim Umbruch). 2D-Winkel in `angle_properties` eintragen. `teleport_distance` verhindert, dass ein Objekt nach einem Respawn quer über die Karte gleitet. Delta-Synchronisation geht: Eigenschaften, die der Interpolator selbst gesetzt hat und die das Netz nicht geändert hat, behalten ihren letzten echten Wert.

`NetSimulatedPeer` umhüllt einen beliebigen `MultiplayerPeer` und verzögert, verliert oder verdoppelt ankommende Pakete (`latency`, `jitter`, `loss`, `duplicate`, feste `set_random_seed` für wiederholbare Tests). Zuverlässige Pakete gehen nie verloren, sie kommen verspätet an wie bei einer erneuten Sendung; geordnete Pakete bleiben in Reihenfolge.

## Stufe 2 benutzen: `NetReplicator`

Für viele Objekte, die sich oft ändern (Spieler, Gegner, Geschosse). Der Server sendet jedem Client nur, was er braucht.

1. `NetClock` und `NetReplicator` auf Server und allen Clients mit gleichem Namen und Pfad anlegen.
2. `NetStateSchema` bauen: `add_vector3("position", -1000, 1000, 20)`, `add_quaternion("rotation")`, `add_int("health", 0, 100)` ... und im Replicator `schema` und `properties` setzen (ein Eigenschaftsname je Feld, gleiche Reihenfolge, auf beiden Seiten gleich).
3. Jedes Objekt auf beiden Seiten mit `register_entity(node)` anmelden (gleicher Pfad gibt dieselbe ID; bei wechselnden Namen eigene ID übergeben). Ein `NetInterpolator` als Kind zeigt die Zustände glatt (seine Eigenschaften werden gesetzt).
4. Optional auf dem Server: `interest_radius` und je Client `set_peer_view_entity(peer, id)` (die eigene Figur) oder `set_peer_view_position`; `bandwidth_limit` in Bytes pro Sekunde und Client.

Wie es funktioniert: Jedes Paket hat eine Nummer; der Client bestätigt Pakete (unzuverlässig, kurz). Der Server sendet je Objekt nur die Felder, die sich gegenüber dem zuletzt bestätigten Stand um mindestens einen Quantisierungsschritt geändert haben. Fehlt dem Client der Bezugsstand (verlorenes Paket, Objekt neu), meldet er das und bekommt den vollen Stand. Ruhende Objekte werden nur noch einmal pro Sekunde wiederholt (bei unbestätigtem Stand viermal pro Sekunde). Beim Verlassen der Reichweite (mit 15 % Spielraum, damit nichts am Rand flackert) bekommt der Client `entity_left`. Defekte oder erfundene Pakete werden verworfen, nichts davon kann den Client zum Absturz bringen. Positionen als `WorldPosition` (`add_world_position`) laufen exakt über den Draht (Zelle als kleine Ganzzahl, Versatz mit z. B. 20 Bit).

## Stufe 3 benutzen: `NetPredictor`

Für die eigene Spielfigur: Sie reagiert sofort auf Eingaben, obwohl der Server erst nach dem Ping antwortet. Der Server entscheidet trotzdem; stimmt die Vermutung des Clients nicht, wird korrigiert.

1. `NetClock` auf Server und Clients anlegen (`lead_ticks = -1` = automatisch).
2. Dem Skript der Figur zwei Funktionen geben: `_net_gather_input() -> Dictionary` (nur die Eingaben, z. B. `{"move": Vector2, "jump": bool}`) und `_net_simulate(input: Dictionary, delta: float)` (bewegt die Figur nur anhand von Eingabe und eigenem Zustand, ohne Zufall und ohne Uhrzeit; dieselbe Funktion läuft auf Client und Server).
3. Einen `NetPredictor` als Kind der Figur anlegen, `state_properties` eintragen (z. B. `position`, `velocity`) und optional `visual_path` auf ein Kind, das die Grafik trägt (damit eine Korrektur weich ausgeglichen wird statt zu springen). Besitzer ist die Multiplayer-Autorität der Figur oder `owner_peer`.

Ablauf: Der Client simuliert jeden Tick sofort und läuft dem Server um etwa die halbe Laufzeit voraus (`NetClock.lead_adjust` wird anhand der Rückmeldung des Servers selbst nachgeführt). Er sendet je Paket die letzten 6 Eingaben (unzuverlässig, gegen Verlust). Der Server simuliert die Figur mit den Eingaben des Besitzers (fehlt eine, wiederholt er die letzte), lehnt Eingaben zu weit in der Zukunft ab und schickt den Zustand zurück. Weicht die Vermutung um mehr als `tolerance` ab, setzt der Client den Serverzustand ein und spielt seine Eingaben seit damals erneut ab. Fehler bis `snap_distance` gleitet das Bild in `correction_smoothing` Sekunden zurecht, größere springen. Ohne Netzwerk, als Host oder im Einzelspiel läuft dieselbe Simulation direkt ohne Umweg. Die Eingaben werden vor dem Simulieren auf das Draht-Format gerundet, sonst würde Client und Server auseinanderlaufen.

Gemessen (`tests/netcode/run_predict.sh`, 60 Ticks/s, Figur läuft nach Eingaben; der Server schiebt sie bei 5 s um 3 und bei 8 s um 60 Einheiten):

| Verbindung | Korrekturen | Ergebnis |
| --- | --- | --- |
| 0 ms | 2 | Dauerbetrieb exakt (Abweichung unter 0,005); Eingriffe des Servers (+3 und +60) werden korrigiert; der Server verpasst 0 Eingaben |
| 50 ms ±10, 5 % Verlust je Seite (RTT 150 ms) | 2 | dasselbe, 0 verpasste Eingaben |
| 100 ms ±30, 10 % Verlust je Seite (RTT 265 ms) | 2 | dasselbe, 1 verpasste Eingabe in 14 s; `lead_adjust` stellt sich auf 4 |

Auf einem ausgelasteten Rechner (langsames Bild) werden mehrere Ticks in einem Bild gespielt; die Uhr zeigt dann für alle den neuesten Tick. Wer die Tick-Nummer braucht (Protokoll, Zeitgeber, Effekte), nimmt `NetPredictor.get_simulating_tick()` (der Tick, den `_net_gather_input()` oder `_net_simulate()` gerade spielt, auch beim Neuspielen nach einer Korrektur) statt `NetClock.get_tick()`. `run_predict.sh ... 14 50` lässt den Server einmal pro Sekunde 50 ms stehen: 2 Korrekturen wie ohne Pause, Ergebnis PASS; mit `oldlabels` (Protokoll mit der Uhr) FAIL wegen eines falsch beschrifteten Ticks nach jeder Pause.

Die "falschen" Ticks im Protokoll liegen zwischen einem Eingriff des Servers und dem Eintreffen der Korrektur beim Client (etwa eine Laufzeit), dazu ein paar Ticks beim Start der Verbindung (die ersten Eingaben kommen, solange die Uhr sich noch einstellt, ein paar Ticks zu spät; der Client läuft darum anfangs 3 Ticks weiter voraus und meldet der Server verspätete Eingaben, wächst der Vorsprung sofort um deren Verspätung statt um einen Tick je Meldung). Ist der Besitzer nicht verbunden, simuliert der Server nichts und zählt nichts als verpasst.

## Stufe 4 benutzen: `NetLagCompensator`

Ohne Ausgleich trifft ein Schuss, der auf dem Bild des Schützen genau saß, auf dem Server oft daneben, weil das Ziel schon weitergelaufen ist. Der Server merkt sich deshalb, wo jedes Ziel in den letzten 0,3 s war, und prüft den Schuss gegen den Moment, den der Schütze gesehen hat.

1. `NetClock` und `NetLagCompensator` auf Server und Clients mit gleichem Namen und Pfad anlegen. `view_delay` = `interpolation_delay` der `NetInterpolator` (Standard 0,1 s).
2. Auf dem Server alles trefferfähige anmelden: `lag.add_hitbox(spieler, "body", NetLagCompensator.SHAPE_CAPSULE, Vector3(0.4, 1.8, 0))`, `add_hitbox(spieler, "kopf", SHAPE_SPHERE, Vector3(0.15, 0, 0), Vector3(0, 0.75, 0))`. Kugel, Kapsel und Box werden gerechnet (keine Physikwelt nötig); 2D und 3D gehen (in 2D ist die Kugel ein Kreis).
3. Beim Schießen auf dem Rechner des Schützen `lag.fire(ursprung, richtung)` aufrufen. Auf dem Server das Signal `shot_resolved(peer_id, result)` verbinden und dort Schaden verteilen (`result.valid`, `result.hit`, `result.target`, `result.hitbox`, `result.position`).

Der Server bleibt der Entscheider: Er geht nie weiter zurück als `max_rewind` (Standard 0,3 s; wer mehr Lag hat, schießt "in die Gegenwart"), prüft, dass der Schuss nahe der eigenen Figur des Schützen beginnt (`max_origin_distance`; ein Mitspieler ohne registrierte Figur wird mit `no_shooter` abgewiesen, der eigene Schuss des Hosts nicht), begrenzt die Schussfolge (`min_shot_interval`, Standard 0,01 s; `max_range`) und verwirft Unsinn (NaN, falsche Typen). Für riesige und winzige Welten kann der Ursprung eine `WorldPosition` sein und ein Ziel seine `WorldPosition` angeben (`register_target(node, "world_position")`): Der Abstand wird dann exakt aus zwei Weltpositionen gerechnet, ein Schuss über sehr große Entfernung hat keinen Rundungsfehler. Mit `raycast(…, tick)` und `overlap_sphere` lassen sich auch eigene Prüfungen (Explosionen, Schwertschlag) in der Vergangenheit machen.

Gemessen (`tests/netcode/run_lag.sh`: ein Bot läuft mit bis zu 240 px/s hin und her, Kreis mit Radius 20; der Client schießt alle 0,2 s genau auf die gezeigte Position, also im Auge des Schützen jedes Mal ein Treffer; 48 Schüsse):

| Verbindung | mit Rewind | ohne Rewind (Gegenwart) | mittlerer Rewind |
| --- | --- | --- | --- |
| 0 ms (RTT 17 ms) | 48 von 48 | 19 | 7 Ticks |
| 50 ms ±10, 2 % Verlust je Seite (RTT 150 ms) | 48 von 48 | 12 | 11 Ticks |
| 100 ms ±30, 5 % Verlust je Seite (RTT 270 ms) | 45 von 47 | 10 | 15 Ticks (3 Schüsse über dem Limit, auf 0,3 s gekappt) |

Mit `large_world` (PR 210) geprüft (`tests/netcode/lag_world.gd`, ein Ziel 40 Millionen Einheiten vom Ursprung, Schütze 300 Einheiten daneben): Abstand 299,0000, Unterschied zwischen zwei Ticks genau 4,0000; in float32 allein wäre das bei dieser Entfernung nicht darstellbar.

Ein Tick Genauigkeit: Die Positionen werden einmal je Tick vor dem Physikschritt des Spiels gemerkt.

## Stufe 5 benutzen: `NetRollback` (optional, für Kampfspiele)

Für Spiele mit wenigen Spielern, in denen jedes Bild für alle exakt gleich sein muss und niemand warten soll (Kampfspiele, Plattform-Kämpfer, manche Sport- und Rennspiele). Jeder Rechner spielt das ganze Spiel. Die eigene Eingabe zählt sofort (nach `input_delay`, Standard 2 Bilder), die Eingaben der anderen werden geraten (wie zuletzt). Kommt die echte Eingabe an und weicht ab, springt das Spiel zum Bild mit dem falschen Tipp zurück und spielt die Bilder bis jetzt mit den richtigen Eingaben neu. Es reisen nur Eingaben (wenige Bytes je Bild, die letzten 8 in jedem Paket gegen Verlust). Für Shooter mit vielen Spielern sind Stufe 3 und 4 die richtige Wahl.

1. `NetClock` (mit `lead_ticks = 0`) und `NetRollback` auf allen Rechnern mit gleichem Namen und Pfad anlegen.
2. Dem Knoten mit dem Spiel vier Funktionen geben: `_net_gather_input() -> Dictionary` (nur Wünsche: bool, int, Vector2 ...), `_net_advance(inputs, delta)` (ein Bild des ganzen Spiels; `inputs` = `{peer_id: Dictionary}`), `_net_save_state()` und `_net_load_state(state)` (alles, was für das Spiel zählt, als einfache Daten; auch den Zustand des Zufallsgenerators).
3. Der Host ruft `rollback.start()` auf, wenn alle da sind. Auf allen Rechnern kommt das Signal `started`; dort das Spiel aufbauen (`get_players()` ist auf allen gleich sortiert).

Wichtig: `_net_advance` muss deterministisch sein (gleicher Zustand + gleiche Eingaben = gleicher nächster Zustand auf jedem Rechner): keine Uhr, kein `randf()`, nur gespeicherter Zustand; ganze Zahlen sind am sichersten. Alle 60 Bilder (`checksum_interval`) vergleichen die Rechner eine Prüfsumme des bestätigten Zustands und melden `desync_detected`, wenn ein Rechner abweicht; so zeigt sich beim Entwickeln eine nicht deterministische Stelle sofort. Ist ein Spieler mehr als `max_rollback_frames` (8) Bilder zurück, wartet das Spiel (`is_stalled()`), statt weiter zu raten. Verlässt ein Spieler das Spiel, kommt `player_dropped` und das Spiel hält an. Mitspielen nach dem Start geht nicht. Die Pakete laufen über den Host, die Verzögerung zwischen zwei Clients ist die Summe beider Verbindungen.

Gemessen (`tests/netcode/run_rollback.sh`: kleiner Kampf, zwei Kämpfer, ganze Zahlen, Zufallszahl im Zustand; beide Rechner drücken jedes Bild andere Tasten; am Ende wird ein längst bestätigtes Bild mit einem Neuspiel allein aus den Eingaben verglichen, 15 s, rund 700 Bilder):

| Verbindung (je Seite) | Rollbacks | tiefster Rollback | wartende Bilder | Prüfsummen | Bild = Neuspiel |
| --- | --- | --- | --- | --- | --- |
| 0 ms | 0 | 0 | 0 | gleich | ja, beide Rechner |
| 50 ms ±10, 5 % Verlust | 482 | 5 bis 6 Bilder | 0 | gleich | ja, beide Rechner |
| 100 ms ±30, 10 % Verlust | 388 | 8 Bilder | 10 bis 14 | gleich | ja, beide Rechner |
| 200 ms ±50, 10 % Verlust | 226 | 8 Bilder | 738 (Spiel wartet fast dauernd) | gleich | ja, beide Rechner |

Je höher der Ping, desto öfter und tiefer; ab etwa 130 ms (8 Bilder) Laufzeit zwischen den Spielern wartet das Spiel, wie gewollt, statt falsche Zustände zu zeigen. Das Ergebnis bleibt in allen Fällen auf beiden Rechnern exakt gleich.

## Riesige Welten: jeder Spieler mit eigenem Ursprung (Modul `large_world`)

In einer riesigen Welt verschiebt jeder Rechner seinen eigenen Nullpunkt (`FloatingOrigin`) zu eigenen Zeiten, damit seine Zahlen klein bleiben. Dasselbe `Vector3` bedeutet dann auf jedem Rechner einen anderen Ort. Der Netcode rechnet und sendet deshalb **nie** mit diesen lokalen Zahlen, sondern mit der exakten `WorldPosition` (Zelle und Versatz). Der Entwickler muss dafür nichts Besonderes schreiben: Enthält der Build `large_world`, passiert Folgendes von selbst.

| Baustein | Was von selbst geschieht |
| --- | --- |
| `NetPredictor` | Die Position (`global_position`, bzw. `position_property`) wird als exakte Weltposition geführt und gesendet. Verlauf, Abgleich und Replay laufen darauf, deshalb bleibt alles richtig, wenn ein Rechner seinen Ursprung verschiebt. `_net_simulate()` läuft in einem Rahmen um die Mitte der eigenen Zelle (kleine Zahlen, auf jedem Rechner gleich): 100 km oder 1000 km vom Nullpunkt bewegt sich die Figur so genau wie am Ursprung. Der Knoten wird danach dorthin gesetzt, wo der eigene Ursprung den Ort sieht. |
| `NetReplicator` | Ein Feld `add_world_position("global_position")` auf einer `Vector3`-Eigenschaft sendet die exakte Position des Objekts (die des `NetPredictor` darauf, sonst die Position vom eigenen Nullpunkt aus). Sichtweite (`interest_radius`) wird exakt gemessen. |
| `NetInterpolator` | Zeigt die empfangene Weltposition in jedem Bild dort, wo der eigene Ursprung sie sieht. Ein Rechner, der seinen Ursprung gerade verschoben hat, zeigt den anderen Spieler am selben Ort der Welt. |
| `NetLagCompensator` | Der Verlauf der Ziele (Rewind) besteht aus exakten Weltpositionen. `fire(origin, direction)` mit einem `Vector3` (Koordinaten des eigenen Rechners) macht daraus vor dem Senden eine `WorldPosition`; der Server prüft den Schuss dort, egal wie die Ursprünge der Rechner liegen, auch mit Verschiebung zwischen Schuss und Treffer. Ein Server ganz ohne `FloatingOrigin` (Dedicated Server) funktioniert ebenso. |

So sieht ein Entwickler das (nur zwei Dinge sind neu): den Startpunkt exakt setzen und das Ergebnis eines Schusses in lokale Koordinaten umrechnen.

```gdscript
# Beim Erscheinen der Figur (Server und Besitzer): exakt, nicht per position, wenn weit vom Nullpunkt
$NetPredictor.set_world_position(WorldPosition.from_doubles(100000.0, 0.0, 0.0))

# Schuss: Ursprung und Richtung wie bisher in den eigenen Koordinaten
lag.fire(global_position, direction, 250.0)

# Auf dem Server liefert shot_resolved Ursprung/Treffer als WorldPosition; auf einem Rechner anzeigen:
var local: Vector3 = floating_origin.to_local(result.position)
```

Gilt für `Node3D`-Figuren. Regeln: `use_world_position` (Standard an) muss auf Server und Clients gleich sein; `simulate_in_cell_frame` abschalten, wenn `_net_simulate()` von Dingen um die Figur abhängt, die an ihrem Platz in der Welt dieses Rechners stehen (z. B. Kollision mit `move_and_slide`); dann rechnet die Figur an ihrem Platz, und das ist nur nahe am eigenen Ursprung exakt. Kollision und Physik über große Entfernungen sind weiter Sache des Streamings (`WorldStreamer3D`). Rollback (`NetRollback`) mit WorldPosition und mehr als zwei Spielern folgt später.

Gemessen (`tests/netcode/run_large.sh`, Cloud, zwei Prozesse über ENet): Spieler A (Host) bei +100 km, Spieler B bei −100 km vom Nullpunkt, jeder Rechner verschiebt seinen Ursprung alle 1,7 s bzw. 2,3 s um eine Zelle (dazu das automatische Nachführen), bei 6 s setzt der Server B neben A, danach schießen beide alle 0,3 s aufeinander (Trefferkugel 0,4 m, Ziele bewegen sich um 5 bis 8 m/s):

| Verbindung | Vorhersage von B nach dem Treffen | A auf B (nach dem Treffen) | Schüsse mit Rewind | ohne Rewind |
| --- | --- | --- | --- | --- |
| 50 ms ±10, 2 % Verlust | größter Fehler 0,10 mm, eine Korrektur (die Versetzung um 204 km) | 95 % unter 1 bis 5 cm | 84 von 84 | 13 bis 14 von 39 |
| 100 ms ±20, 5 % Verlust | 0,10 mm | 95 % unter 32 cm | 82 von 83 | 9 von 38 |
| 50 ms, Server ohne `FloatingOrigin` | 0,10 mm | 95 % unter 5 cm | 84 von 84 | 13 bis 14 von 39 |

## Einfach anfangen: Beispielprojekt und schlechte Verbindung testen

- `docs/godot-noa/examples/netcode_arena`: ein kleines Spiel mit allen Bausteinen (vorhergesagte eigene Figur, glatte Fremde, Treffer mit Lag-Ausgleich) in zwei kurzen Skripten, mit README. Auch ohne Fenster als Test lauffähig (Cloud: 25 von 25 Schüssen treffen mit Lag-Ausgleich, 15 ohne, bei 50 ms ±10 und 2 % Verlust).
- Schlechte Verbindung ohne Code: Project Settings > `netcode/simulation` (`enabled`, `latency_ms`, `jitter_ms`, `loss_percent`, `duplicate_percent`) und beim Erzeugen der Verbindung `multiplayer.multiplayer_peer = NetSimulatedPeer.wrap_with_project_settings(peer)`. Wirkt nur im Editor und in Debug-Builds (ein exportiertes Spiel ignoriert es, auch wenn die Einstellung an blieb) und meldet beim Start eine Warnung, dass simuliert wird.

## Gemessen (zwei Prozesse, ENet auf Loopback, Server sendet 10 Hz, Client 60 Bilder/s)

Das Objekt bewegt sich auf einer bekannten Kurve der Serverzeit; der Client protokolliert jedes Bild (`tests/netcode`).

| Verbindung | Anzeige | Bilder ohne Bewegung | Abstand vom Sollort |
| --- | --- | --- | --- |
| 0 ms | roh | 85 % | 20 px Mittel |
| 80 ms ±20, 5 % Verlust (je Seite) | roh | 85 % | 50 px Mittel, 90 px (95 %) |
| 80 ms ±20, 5 % Verlust (je Seite) | `NetInterpolator`, 0,2 s | 0 % | 6 px Mittel, 11 px (95 %) |
| 150 ms ±50, 10 % Verlust (je Seite) | `NetInterpolator`, 0,25 s | 0 % | 6 px Mittel, 14 px (95 %) |

Abweichung der Uhr des Clients von der Serverzeit: 2 bis 7 ms (bei 200 bis 400 ms Ping). Der Abstand vom Sollort ist gegen den eingestellten Rückstand gerechnet.

### Stufe 2: 60 Objekte (jedes zweite bewegt sich, 20 Hz), ein Client, ENet auf Loopback

`tests/netcode/run_repl.sh`. Ein Zustand: Position (Vector2, 16 Bit je Achse) und Leben (0 bis 100). Vergleich: ungepackt sind es etwa 28 Byte je Objekt und Sendung (Variant-Kodierung von Godots MultiplayerSynchronizer, geschätzt), also 60 × 20 × 28 ≈ 33 KB/s.

| Verbindung | Reichweite | Server sendet | Fehler der angezeigten Position |
| --- | --- | --- | --- |
| 0 ms, ohne Verlust | alle 60 | 4,0 KB/s | 0,7 px Mittel |
| 50 ms ±10, 5 % Verlust je Seite | 500 px (etwa 13 von 60 sichtbar) | 0,68 KB/s | 0,7 px Mittel, 15 px schlimmster Fall |
| dasselbe, Limit 400 B/s | 500 px | 0,24 KB/s | 2,1 px Mittel |

## Test selbst ausführen

    bin/godot.<plattform>.editor... --headless --test --test-case="*NetClock*,*NetSnapshotBuffer*,*NetSimulatedPeer*,*NetInterpolator*"
    tests/netcode/run_test.sh <godot-binary> [latency] [jitter] [loss] [raw|interp] [delay] [seconds]
    tests/netcode/run_repl.sh <godot-binary> [latency] [jitter] [loss] [radius] [limit] [seconds]
    tests/netcode/run_predict.sh <godot-binary> [latency] [jitter] [loss] [seconds] [stall_ms] [oldlabels]
    tests/netcode/run_lag.sh <godot-binary> [latency] [jitter] [loss] [seconds]
    tests/netcode/run_kick.sh <godot-binary> [1 = Client sofort rauswerfen]
    tests/netcode/run_rollback.sh <godot-binary> [latency] [jitter] [loss] [seconds]
    <godot-binary mit large_world> --headless --path tests/netcode --script lag_world.gd
    tests/netcode/run_large.sh <godot-binary mit large_world> [latency] [jitter] [loss] [seconds] [--noorigin]

`run_predict.sh` wertet falsche Ticks nach den zwei Schüben und beim Start aus; kleine Abweichungen an einzelnen Stellen gelten nur als erklärt, wenn der Server dort verlorene Eingaben meldet (je verlorene Eingabe eine Stelle, höchstens 6 Einheiten), sonst FAIL (so wird das Fehlen von `get_simulating_tick()` weiter erkannt, aber ein Paketverlust lässt den Test nicht mehr zufällig scheitern).

Builds ohne 2D oder ohne 3D (`disable_2d=yes`, `disable_3d=yes`) bauen und linken: `NetLagCompensator` nimmt dort nur die vorhandene Knotenart als Ziel. Mit `disable_3d` getestet (Template, Linkprobe) und mit `disable_2d`.

## Modul entfernen

`modules/netcode`. Mit `module_netcode_enabled=no` ist es nicht im Build.
