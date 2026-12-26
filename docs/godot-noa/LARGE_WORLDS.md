# Riesige Welten ohne Zittern (Modul `large_world`)

Godot rechnet Positionen mit 32-Bit-Kommazahlen. Diese Zahlen werden weit weg vom Nullpunkt grob. Dann wackeln Meshes, wenn sich die Kamera bewegt, langsame Körper bleiben stehen, und Schüsse treffen daneben. Das Modul `large_world` löst das, ohne dass der Entwickler eine besondere Godot-Version braucht.

## Benutzen

1. Knoten `FloatingOrigin` als Kind des Knotens anlegen, der die Welt enthält (oder `world_root` setzen). Kamera oder Spieler müssen darunter liegen. Mit `target` kann man einen anderen Knoten wählen, sonst gilt die aktive Kamera.
2. Fertig. Entfernt sich das Ziel weiter als `shift_threshold` (Standard 1024 m, je Achse) vom Nullpunkt, wird die ganze Welt um ganze Zellen zurückgeschoben. Der Spieler merkt nichts und die Verschiebung verliert keine Genauigkeit (Zellgröße ist eine Zweierpotenz).
3. Knoten, die stehen bleiben sollen (zum Beispiel ein Himmel, der der Kamera folgt), kommen in die Gruppe `floating_origin_ignore`.
4. Positionen, die ein Skript länger speichert (Wegpunkte, Markierungen), entweder als `WorldPosition` speichern oder das Signal `origin_shifted(shift, cells)` abfragen und `shift` addieren.

Wer nur die Höhe nicht verschoben haben will (Spiel am Boden, Boden bei `y = 0`), schaltet `shift_vertical` aus.

## WorldPosition: exakte Position für alles, was kein Knoten ist

`WorldPosition` hat `space_id`, `cell` (`Vector3i`) und `offset` (`Vector3` innerhalb der Zelle). Die Zellgröße steht in der Projekteinstellung `large_world/cell_size` (Standard 1024, wird auf eine Zweierpotenz gerundet, braucht Neustart). So ist die Position überall gleich genau (unter 0,1 mm), bis zu etwa 2 Milliarden Zellen, also Milliarden Kilometer. Alles geht auch im normalen Single-Precision-Build.

- `FloatingOrigin.to_world_position(local)` und `to_local(world_position)` rechnen zwischen Knotenposition und `WorldPosition` um.
- `relative_to(other)` liefert den exakten Abstand als `Vector3` (in 64 Bit gerechnet), `moved_by(delta)`, `lerp_to`, `distance_to` sind exakt über jede Entfernung.
- `to_bytes()` / `from_bytes()` schreibt 29 Bytes in einem festen Format (erstes Byte = Version) für Netzwerk und Spielstände.
- Gleichheit: `is_equal()` / `is_equal_approx()` (nicht `==`, das vergleicht die Objekte).
- Verschiedene `space_id` lassen sich nicht messen: Fehlermeldung, Ergebnis Null. Das ist der Platz für die verschachtelten Räume mit eigenem Maßstab (siehe unten).

### Mehrspieler

Jeder Spieler hat seinen eigenen Nullpunkt. Über das Netz gehen nur `WorldPosition`-Werte (oder die drei Felder `space_id`, `cell`, `offset`), nie `Vector3` der Welt. Der Empfänger rechnet mit seinem eigenen `FloatingOrigin` in lokale Koordinaten um. Der Server mit weit verteilten Spielern kann nicht für alle nahe am Nullpunkt sein: Empfehlung ist dort die Bauart `precision=double` (nur der Server, die Clients bleiben Single), alternativ je Gebiet eine eigene Physikwelt mit eigenem `FloatingOrigin`.

## Messwerte (Cloud, Software-Vulkan, GodotPhysics)

`tests/large_world/measure_precision.gd` (Rechengenauigkeit und Physik) und `render_jitter.gd` (Bild).

**Rechengenauigkeit** (Kamera und Objekt als 32-Bit-Transform, wie der Renderer sie verrechnet; Spalte 3 ist der größte Fehler beim Bewegen der Kamera in 1-mm-Schritten):

| Abstand vom Nullpunkt | Kleinster Schritt | Größter Fehler (Kamera in 1-mm-Schritten) | Bildfehler bei 2 m, 1080p (Pixel) |
|---|---|---|---|
| 0 m | 0.0 mm | 0.00 mm | 0.0 |
| 1000 m | 0.061 mm | 0.03 mm | 0.0 |
| 10000 m | 0.977 mm | 0.48 mm | 0.2 |
| 100000 m | 7.812 mm | 3.81 mm | 1.3 |
| 1000000 m | 62.5 mm | 31.00 mm | 10.9 |
| 10000000 m | 1000.0 mm | 39.00 mm | 13.7 |

Bei 10 000 km kann sich die Kamera gar nicht mehr in Schritten unter 1 m bewegen, der Fehler in der Tabelle ist dort nur ein Zufallswert.

**Physik** (GodotPhysics, ein Körper mit 0,2 m/s, 2 Sekunden lang; erwartet 400 mm):

| Abstand vom Nullpunkt | Körper bewegt sich um |
|---|---|
| 0 m | 400,0 mm |
| 1 km | 402,8 mm |
| 10 km | 351,6 mm (ruckelt: Schritte zu klein für die Zahl) |
| 100 km | **0,0 mm (bleibt stehen)** |
| 1000 km | 0,0 mm |
| 10 000 km | 0,0 mm |

Ein schräger Strahl (Raycast) traf in diesem Test bis 10 000 km auf den Punkt genau, weil Start und Ziel dort exakt darstellbare Zahlen waren. Das Problem ist also nicht die Strahlberechnung, sondern dass Körper und Ziele nur auf die Zahlengrenzen genau stehen können.

**Bild** (`render_jitter.gd`, Forward+, 640x400, Sichtfeld 5 Grad, Kamera in 0,5-mm-Schritten bewegt, Kante eines Balkens in 2 m Abstand; Nullpunkt = Ergebnis bei 0 km):

![Kante des Balkens beim Bewegen der Kamera, ohne und mit FloatingOrigin](images/large-worlds-jitter.png)

Ohne `FloatingOrigin` springt die Kante bei 100 km in Stufen von 18 Pixeln (alle 8 mm) und steht bei 1000 km ganz still. Mit `FloatingOrigin` ist die Linie bei 10 km, 100 km, 1000 km und 10 000 km gleich der bei 0 km (bis auf ein Pixel).

## Schüsse auf große Entfernung: ProjectileTracer3D

`ProjectileTracer3D` (RefCounted) fliegt ein Geschoss in Teilstrecken durch die Physikwelt. Jede Teilstrecke (höchstens `max_segment_length`, Standard 50 m, und `max_step_time`, Standard 0,1 s) ist ein Strahl von der letzten zur nächsten Position, so kann auch ein Geschoss mit 3000 m/s keine dünne Wand überspringen (getestet mit einer 5-cm-Platte). Schwerkraft und Luftwiderstand (`drag_linear`, `drag_quadratic`) werden mit Runge-Kutta 4 gerechnet. Position, Geschwindigkeit und Zeit stehen in 64 Bit und in absoluten Weltkoordinaten: Mit `origin` (dem `FloatingOrigin`) bleibt das Geschoss richtig, auch wenn die Welt mitten im Flug verschoben wird (getestet). `trace(space, position, velocity)` erledigt einen Schuss sofort; für sichtbare Kugeln `start()` und jedes Physik-Bild `advance(space, delta)`. Das Ergebnis enthält `position` (lokal), `world_position` (exakt), `collider`, `normal`, `time`, `distance`. `exclude` lässt den Schützen aus; um nach einem Treffer durchzuschießen, den Körper eintragen und `advance` noch einmal rufen.

## Mehrspieler: WorldAnchor3D

`WorldAnchor3D` als Kind jedes replizierten Objekts hinzufügen und `space_id`, `cell`, `offset` im `MultiplayerSynchronizer` eintragen. Die Seite mit der Autorität schreibt die exakte Position, alle anderen setzen das Objekt mit ihrem eigenen `FloatingOrigin` an die richtige Stelle (getestet mit zwei Welten mit verschiedenem Nullpunkt). `mode` ist `AUTO`: Autorität sendet, die anderen empfangen. Für Vorhersage und Interpolation liefert `world_position` die `WorldPosition`; der Netcode rechnet damit.

## Doppelte Genauigkeit (`precision=double`)

Godot hat dafür schon eine eigene Bauart: `scons precision=double` (Editor und Exportvorlagen müssen beide so gebaut sein, GDExtensions ebenfalls). Dann sind `Vector3`, `Transform3D`, Physik und Strahlen 64 Bit, und der Renderer rechnet kamerarelativ. Im Cloud-Build des Forks (Forward+, lavapipe, GodotPhysics) gemessen:

- Der Fork baut mit `precision=double` ohne Fehler (geprüft mit den Modulen dieses Tests, nicht mit allen Fork-Modulen).
- `render_jitter.gd` ohne `FloatingOrigin`: die Kante bewegt sich bei 10 km, 100 km, 1000 km und 10 000 km genauso gleichmäßig wie bei 0 km. Der langsame Körper (0,2 m/s) bewegt sich überall um die erwarteten 400 mm.
- `shift_test.gd`, `projectile_test.gd`, `spaces_test.gd` laufen in beiden Bauarten fehlerfrei.
- `WorldPosition` ist in beiden Bauarten gleich: der Offset wird immer auf 32 Bit gerundet, das Byteformat ist gleich, ein Server mit `precision=double` und Clients mit Single können sich Positionen schicken.

Nicht gemessen: Mehrverbrauch an Speicher und Zeit, Verhalten der Shader des Forks (Atmosphäre, Wasser, Gelände) mit Weltpositionen weit weg vom Nullpunkt, Jolt in doppelter Genauigkeit.

Empfehlung: Für Clients reicht `FloatingOrigin` (normale Vorlagen, keine Zusatzkosten). Die Double-Bauart lohnt für den Server eines Spiels, in dem Spieler weit voneinander entfernt sind (ein Nullpunkt kann nicht für alle nah sein), und für Spiele, die sehr große Strecken ohne Teilräume brauchen. Beides lässt sich mischen.

## Verschachtelte Räume: WorldSpace3D

Für Weltraumspiele und sehr kleine Welten gibt es `WorldSpace3D`: ein Raum in einem anderen Raum mit eigener Einheit, zum Beispiel Sonnensystem (Raum 0, 1 Einheit = 1 m), Planet (Raum 1), Raumschiff (Raum 2), Innenraum (Raum 3), Käferwelt (Raum 4, `unit_scale = 0.001`: 1 Einheit = 1 mm des Innenraums). In jedem Raum bleiben die Zahlen klein und normal (eine Tür ist 2 Einheiten hoch), egal wie groß oder klein der Raum von außen ist.

Jeder Raum hat `space_id`, `parent_space_id`, `origin_in_parent` (eine `WorldPosition` im Elternraum) und `unit_scale` (Einheiten des Elternraums je Einheit dieses Raums). Während die Knoten im Baum sind, kennt eine Registry alle Räume. `WorldSpace3D.convert_position(position, to_space)` rechnet eine `WorldPosition` über beliebig viele Ebenen in einen anderen verbundenen Raum um (in 64 Bit, getestet: ein Punkt im Innenraum, der 1,5e11 m vom Sonnenursprung entfernt ist, bleibt bei der Hin- und Rückrechnung auf 1 mm genau, zwei Punkte 1 mm auseinander bleiben 1 mm auseinander); `convert_vector` und `get_relative_scale` rechnen Längen und Richtungen um. Ein `FloatingOrigin` mit der passenden `space_id` hält den Spieler in seinem Raum nahe null.

Was dieser Schritt noch nicht tut: ferne Räume als kleine Kopie zeichnen (wie ein Planet am Himmel) und Inhalte um den Spieler laden und entladen. Der Plan dafür: jeder Raum bekommt eine eigene Physikwelt (SubViewport mit eigener `World3D`), der Raum um den Spieler wird fein geladen, entfernte Räume werden durch einfache Stellvertreter ersetzt und in der Ferne verkleinert über der Kamera gezeichnet. Das Laden übernimmt der Thread „Spielinhalte bei Bedarf nachladen“, die Darstellung der Gelände-/Himmelskörper der Thread zu Gelände und Atmosphäre.

## Was beim Verschieben passiert

- Alle `Node3D` unter der Wurzel (außer in der Ignore-Gruppe) werden um `-Zellen * Zellgröße` verschoben, die Wurzel selbst nicht. `top_level`-Knoten werden einzeln verschoben. Bodys, Areas, Lichter, Meshes, Navigationsregionen laufen so mit; Geschwindigkeiten bleiben, Areas lösen kein Signal aus (getestet).
- Ist die Physik-Interpolation an, wird sie für die verschobenen Knoten zurückgesetzt (sonst würden die Objekte einen Frame lang über die Karte fliegen).
- `Camera3D` und `AudioStreamPlayer3D` setzen beim Zurücksetzen ihre Geschwindigkeitsverfolgung für den Doppler-Effekt zurück (kleine Engine-Änderung, gilt auch für normale Teleports): sonst gäbe es einen Frame mit riesiger Geschwindigkeit.
- Partikel in Weltkoordinaten (`local_coords` aus) werden mitgenommen: `GPUParticles3D.apply_world_shift(offset)` und `CPUParticles3D.apply_world_shift(offset)` (vom `FloatingOrigin` automatisch gerufen). Bei GPU-Partikeln verschiebt der Prozess-Shader alle Partikel einschließlich der Spuren-Plätze (neue Schnittstelle `RenderingServer.particles_shift_world`, Forward+/Mobile in Vulkan getestet, die Compatibility-Variante ist geschrieben, aber noch nicht übersetzt oder getestet); steht ein System still (Pause, `speed_scale` 0), läuft ein eigener Verschiebe-Durchgang ohne Simulation.
- Ein laufendes `NavigationAgent3D` bekommt sein Ziel um die Verschiebung korrigiert (noch nicht getestet).
- Ohne Physik-Interpolation bleiben die Vorwerte der Instanzen unverändert: Kamera und Objekte sind gemeinsam verschoben, die Bewegungsvektoren für TAA sollten damit stimmen (am PC prüfen).
- Das optionale globale Shader-Parameter (`shader_parameter`, ein `vec3`) enthält den Nullpunkt modulo `shader_wrap_size`, damit Muster nach Weltposition (Wolken, Wasser, Rauschen) nicht springen.
- Die Verschiebung läuft im Physik-Tick (Priorität 1000, nach den Knoten, die den Spieler bewegen).

## Grenzen (Stand Stufe 1)

- Eine Verschiebung weckt schlafende Körper und kann in sehr großen Szenen einen Frame lang ruckeln (viele statische Körper).
- SDFGI, Volumennebel mit Zeit-Glättung und Reflexionssonden zeichnen nach dem Verschieben einmal neu. Nicht gemessen (keine GPU in der Cloud).
- Code, der Weltpositionen länger als einen Tick in `Vector3` hält, muss `origin_shifted` auswerten oder `WorldPosition` nehmen.
- Doppelte Genauigkeit und verschachtelte Räume mit eigenem Maßstab folgen in eigenen PRs (siehe unten).

## Bildtests beim Verschieben (Stufe 1b)

`tests/large_world/render_shift.gd` zeichnet eine Szene bei 1,5 km, verschiebt die Welt um eine Zelle und vergleicht die Bilder davor und danach (Forward+, lavapipe, Pixel mit Abweichung über 8/255):

| Fall | ohne Partikel-Schnittstelle | mit |
|---|---|---|
| GPU-Partikel in Weltkoordinaten (eingefroren) | alle Partikel und ihre Schatten weg (3830 Pixel anders) | 0 Pixel an Partikeln, nur Schattenkanten eine Texelbreite versetzt (312 Pixel) |
| GPU-Partikel mit Spuren (Ribbon) | – | Spuren am richtigen Ort, nur Schattenkanten |
| CPU-Partikel | – | am richtigen Ort |
| Laufende Partikel mit Spuren | – | Abweichung nach der Verschiebung genauso groß wie ohne Verschiebung (durch die Bewegung) |
| Volumennebel mit Omni-Licht | – | kein Aufblitzen (0 Pixel über der Schwelle, Rauschen wie im Ruhezustand) |
| TAA | – | kein Geisterbild; Kanten brauchen etwa 40 Bilder, bis das Bild wieder zum Vorher gleicht (Unterschied unter 0,2 von 255 im Mittel) |

Schattenkanten verschieben sich um ein Texel, weil die Schattenkarte an der Weltposition ausgerichtet wird; das ist normal und unabhängig von den Partikeln.

## Plan

1. `WorldPosition`, `FloatingOrigin`, Messungen (PR 210).
2. `ProjectileTracer3D` und `WorldAnchor3D` (dieser PR).
3. Doppelte Genauigkeit geprüft (siehe oben, Dokumentation).
4. `WorldSpace3D`: Umrechnung zwischen verschachtelten Räumen (PR 239).
5. Partikel in Weltkoordinaten, Bildtests beim Verschieben (Stufe 1b, dieser PR). Danach: ferne Räume als kleine Kopie zeichnen, Laden um den Spieler.

## Testen

```
godot --headless --path tests/large_world -s shift_test.gd         # Funktionstest, Exitcode 0 = gut
godot --headless --path tests/large_world -s projectile_test.gd     # Schuss und WorldAnchor3D
godot --headless --path tests/large_world -s spaces_test.gd         # verschachtelte Räume
godot --headless --path tests/large_world -s measure_precision.gd  # Messtabellen
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_jitter.gd -- [--origin] --distances=0,1e4,1e5,1e6
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_shift.gd -- --case=particles|trails|cpu|fog|taa [--noshift] [--live]
```

## Modul entfernen

`scons module_large_world_enabled=no`. Ohne die Knoten `FloatingOrigin` und `WorldPosition` im Projekt lässt ein Export das Modul von selbst weg. Bestehende Projekte ändern sich nicht; nur die zwei kleinen Doppler-Änderungen in `camera_3d.cpp` und `audio_stream_player_3d.cpp` bleiben.
