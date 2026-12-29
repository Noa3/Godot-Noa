# Riesige Welten ohne Zittern (Modul `large_world`)

Godot rechnet Positionen mit 32-Bit-Kommazahlen. Diese Zahlen werden weit weg vom Nullpunkt grob. Dann wackeln Meshes, wenn sich die Kamera bewegt, langsame Körper bleiben stehen, und Schüsse treffen daneben. Das Modul `large_world` löst das, ohne dass der Entwickler eine besondere Godot-Version braucht.

## Ab welcher Weltgröße braucht man das?

Gemessen im 32-Bit-Build (Zahlen aus den Messwerten unten, Entfernung vom Nullpunkt der Szene, nicht Größe der Karte):

| Entfernung vom Nullpunkt | Schrittweite | Folge |
|---|---|---|
| bis 2 km | unter 0,25 mm | nichts zu sehen, `FloatingOrigin` nicht nötig |
| 2 bis 10 km | bis 1 mm | Meshes und Kamera beginnen bei genauem Hinsehen zu zittern (Kanten, dünne Linien) |
| 10 bis 100 km | 1 bis 8 mm | sichtbares Zittern, langsame Bewegung ruckelt (0,2 m/s: bei 10 km nur noch 352 statt 400 mm in 2 s), Schüsse werden ungenau |
| über 100 km | über 8 mm | langsame Körper (0,2 m/s) bewegen sich gar nicht mehr, Bild springt in Stufen von mehreren Pixeln |

Faustregel: Alles, was der Spieler erreichen kann, liegt innerhalb von 5 km um den Nullpunkt, dann ist nichts nötig. Reicht die Karte weiter als 10 km (Weltraum, riesige Open Worlds, Flugsimulator) oder ist sie klein und sehr genau (Käferwelt mit Millimeterwerten), den `FloatingOrigin` einschalten; er kostet im Normalfall nichts, solange nicht verschoben wird. Der Projekt-Prüfer soll bei Szenen mit Knoten weiter als 8 km vom Nullpunkt ohne `FloatingOrigin` darauf hinweisen (Prüfung `large_world_origin`, siehe `PROJECT_CHECKER.md`).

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

Mehrverbrauch, Jolt in doppelter Genauigkeit, alle Module und die Bildtests in Double sind inzwischen gemessen: siehe `PRECISION.md` (Tempo +4 bis +15 %, Speicher von Vektor-Daten ×2, Jolt und GodotPhysics mit Double bis 1000 km sauber). Nicht gemessen: Bildzeit auf echter GPU.

Empfehlung: Für Clients reicht `FloatingOrigin` (normale Vorlagen, keine Zusatzkosten). Die Double-Bauart lohnt für den Server eines Spiels, in dem Spieler weit voneinander entfernt sind (ein Nullpunkt kann nicht für alle nah sein), und für Spiele, die sehr große Strecken ohne Teilräume brauchen. Beides lässt sich mischen.

## Verschachtelte Räume: WorldSpace3D

Für Weltraumspiele und sehr kleine Welten gibt es `WorldSpace3D`: ein Raum in einem anderen Raum mit eigener Einheit, zum Beispiel Sonnensystem (Raum 0, 1 Einheit = 1 m), Planet (Raum 1), Raumschiff (Raum 2), Innenraum (Raum 3), Käferwelt (Raum 4, `unit_scale = 0.001`: 1 Einheit = 1 mm des Innenraums). In jedem Raum bleiben die Zahlen klein und normal (eine Tür ist 2 Einheiten hoch), egal wie groß oder klein der Raum von außen ist.

Jeder Raum hat `space_id`, `parent_space_id`, `origin_in_parent` (eine `WorldPosition` im Elternraum) und `unit_scale` (Einheiten des Elternraums je Einheit dieses Raums). Während die Knoten im Baum sind, kennt eine Registry alle Räume. `WorldSpace3D.convert_position(position, to_space)` rechnet eine `WorldPosition` über beliebig viele Ebenen in einen anderen verbundenen Raum um (in 64 Bit, getestet: ein Punkt im Innenraum, der 1,5e11 m vom Sonnenursprung entfernt ist, bleibt bei der Hin- und Rückrechnung auf 1 mm genau, zwei Punkte 1 mm auseinander bleiben 1 mm auseinander); `convert_vector` und `get_relative_scale` rechnen Längen und Richtungen um. Ein `FloatingOrigin` mit der passenden `space_id` hält den Spieler in seinem Raum nahe null.

## Ferne Räume zeichnen: WorldSpaceLayer3D

`WorldSpaceLayer3D` (eine `CanvasLayer`) zeichnet einen anderen Raum hinter dem normalen 3D-Bild: ein Planet in 30 000 km Entfernung, eine Miniaturwelt aus der Sicht eines Riesen. Der andere Raum bekommt eine eigene 3D-Welt (eigene `World3D` in einem `SubViewport`); Knoten, die man unter den Layer hängt, ziehen beim Start dorthin um. Eine eigene Kamera folgt der Hauptkamera: ihre Position wird jedes Bild mit `WorldSpace3D.convert_position` in den anderen Raum umgerechnet (in 64 Bit, mit dem absoluten Ort aus dem `FloatingOrigin`, sonst über `source_space_id`). Im fernen Raum bleiben die Zahlen deshalb klein, und das Bild ändert sich nicht, wenn der Nullpunkt verschoben wird. Nahe Objekte verdecken den fernen Raum immer.

Einrichtung: `WorldSpace3D` für den fernen Raum in die Szene, `WorldSpaceLayer3D` mit `space_id` dazu (Layer negativ, Standard -10), Inhalt als Kinder, und im Environment des Hauptbilds den Hintergrund auf „Canvas“ stellen. Mehrere Layer werden nach ihrer Layer-Nummer gezeichnet, der fernste Raum zuerst. Der ferne Raum ist nur Bild, er hat keinen Physikkontakt mit der nahen Welt.

Gemessen (Cloud, lavapipe, Forward+ und Mobile, `tests/large_world/render_layer.gd`): Planet mit 6400 km Radius in 30 000 km Abstand hat die erwartete Größe (10 160 Pixel, Erwartung ca. 9700), wird beim Heranfliegen um 10 000 km 2,4-mal größer (erwartet 2,25), bleibt nach der Verschiebung des Nullpunkts um 9766 Zellen exakt gleich, wird von einem nahen Körper vollständig verdeckt (0 Pixel Durchschlag) und verschwindet bei `enabled = false`.

Was noch fehlt: Inhalte um den Spieler laden und entladen (macht der Thread „Spielinhalte bei Bedarf nachladen“), Entfernungsnebel/Atmosphärenübergang zwischen Layer und Hauptbild und Beleuchtung des fernen Raums durch eine Sonne des nahen Raums (heute eigene Lichter im fernen Raum). Im Editor wird der Layer nicht gerendert (Kinder bleiben dort in der Szene).

## Laden um den Spieler: WorldStreamer3D

`WorldStreamer3D` teilt die Welt in Würfel (`cell_size`) und lädt die Zellen um einen oder mehrere Beobachter im Hintergrund, die nächsten zuerst (`max_concurrent_loads`, `max_instances_per_frame` gegen Ruckler). Zellen im Abstand `load_distance` werden geladen und erst jenseits von `unload_distance` entladen (so flackern Zellen an der Grenze nicht). Mit `proxy_distance` größer als `load_distance` bekommen weiter entfernte Zellen einen billigen Stellvertreter (Stufe 1) und werden beim Näherkommen durch die volle Zelle ersetzt. Eine Zellszene hat ihren Ursprung an der Minimalecke der Zelle und wird unter dem Elternknoten (oder `container`) eingefügt, also bewegt der `FloatingOrigin` sie bei jeder Verschiebung mit; der Streamer rechnet die Platzierung in 64 Bit über `WorldPosition`.

Woher der Inhalt kommt, sagt eine `CellSource`: **Pfad-Schema** (`res://welt/zelle_{x}_{y}_{z}.tscn`, `ResourceLoader` im Hintergrund, braucht kein Paket) oder **Adress-Schema** (`welt/zelle_{x}_{z}_{level}`), das zur Laufzeit den Singleton `ContentPacks` benutzt, falls das Projekt das Modul `content_packs` hat (sonst klare Fehlermeldung, nichts wird geladen). Eine Zelle ohne Datei bleibt leer. Die Schnittstelle zu `ContentPacks` ist nur `has_address`, `load_asset` (Signal `completed`, `succeeded()`, `result`, `cancel()`) und `release`; keines der beiden Module hängt vom anderen ab. Empfehlung für Content Packs: eine Gruppe je Gebiet, nicht je Zelle.

Beobachter: die aktive Kamera (`camera_observer`), Knoten mit `track_node(key, node)` oder Positionen mit `set_observer(key, world_position)`. **Mehrspieler:** Der Server ruft `set_observer(peer_id, world_position)` für jeden Spieler auf (die `WorldPosition` kommt zum Beispiel aus `WorldAnchor3D`), die Vereinigung aller Umgebungen bleibt geladen, `remove_observer` beim Verlassen. Ein Client hat nur seine eigene Kamera. Signale: `cell_loaded`, `cell_unloaded`, `cell_load_failed`.

Gemessen (Cloud, headless, `tests/large_world/stream_test.gd`, 0 Fehler): 16 Zellen im Radius 150 m bei 100-m-Zellen, Hysterese, Vereinigung zweier Beobachter, Stellvertreter und Aufwertung, nach einer Nullpunkt-Verschiebung liegt jede Zelle auf 1 cm genau am absoluten Ort und es werden keine Zellen doppelt geladen, Adress-Schema über einen nachgebauten `ContentPacks` (16 Anfragen, 16 Freigaben). Nicht gemessen: Ladezeit großer Zellen, Zusammenspiel mit dem echten `ContentPacks`, Physik- und Navigationsdaten beim Hinzufügen einer Zelle (der Zellinhalt bringt sie selbst mit).

## Was beim Verschieben passiert

- Alle `Node3D` unter der Wurzel (außer in der Ignore-Gruppe) werden um `-Zellen * Zellgröße` verschoben, die Wurzel selbst nicht. `top_level`-Knoten werden einzeln verschoben. Bodys, Areas, Lichter, Meshes, Navigationsregionen laufen so mit; Geschwindigkeiten bleiben, Areas lösen kein Signal aus (getestet).
- Ist die Physik-Interpolation an, wird sie für die verschobenen Knoten zurückgesetzt (sonst würden die Objekte einen Frame lang über die Karte fliegen).
- `Camera3D` und `AudioStreamPlayer3D` setzen beim Zurücksetzen ihre Geschwindigkeitsverfolgung für den Doppler-Effekt zurück (kleine Engine-Änderung, gilt auch für normale Teleports): sonst gäbe es einen Frame mit riesiger Geschwindigkeit.
- Partikel in Weltkoordinaten (`local_coords` aus) werden mitgenommen: `GPUParticles3D.apply_world_shift(offset)` und `CPUParticles3D.apply_world_shift(offset)` (vom `FloatingOrigin` automatisch gerufen). Bei GPU-Partikeln verschiebt der Prozess-Shader alle Partikel einschließlich der Spuren-Plätze (neue Schnittstelle `RenderingServer.particles_shift_world`, Forward+/Mobile in Vulkan getestet, die Compatibility-Variante ebenfalls (mit Software-GL getestet)); steht ein System still (Pause, `speed_scale` 0), läuft ein eigener Verschiebe-Durchgang ohne Simulation.
- Ein laufendes `NavigationAgent3D` bekommt sein Ziel um die Verschiebung korrigiert (getestet: `tests/large_world/nav_shift_test.gd`, der Agent erreicht sein Ziel wie ohne Verschiebung).
- Ohne Physik-Interpolation bleiben die Vorwerte der Instanzen unverändert: Kamera und Objekte sind gemeinsam verschoben, die Bewegungsvektoren für TAA sollten damit stimmen (am PC prüfen).
- Das optionale globale Shader-Parameter (`shader_parameter`, ein `vec3`) enthält den Nullpunkt modulo `shader_wrap_size`, damit Muster nach Weltposition (Wolken, Wasser, Rauschen) nicht springen.
- Die Verschiebung läuft im Physik-Tick (Priorität 1000, nach den Knoten, die den Spieler bewegen).
- Knoten, die Weltpositionen in Variablen merken (Spuren, Reifenspuren), treten der Gruppe `floating_origin_listener` bei und definieren `apply_world_shift(shift)`; der `FloatingOrigin` ruft es nach jeder Verschiebung auf (Spline Kit und Decal Kit tun das, siehe unten).
- Der Parameter `shader_parameter` wird beim Start angelegt (oder aus den Shader-Globals des Projekts genommen). `SurfaceLayerMaterial` nutzt ihn über `world_origin_parameter` (Rauschen, Welt-Textur und Höhengrenzen springen sonst bei jeder Verschiebung); Test `tests/large_world/render_surface_shift.gd`: mit dem Parameter 0 Pixel Unterschied nach der Verschiebung, ohne ihn 96 797.
- `FogZone3D` und `SmokeCloud3D` treten der Gruppe `floating_origin_listener` bei und lassen ihr Rauschen nach der Verschiebung an derselben Stelle (Uniform `noise_origin`, vorher sprang das Muster: Nebelzone 4335, Rauchwolke 24 954 Pixel Unterschied nach einer Zelle). Bei der Rauchwolke wandern außerdem das Gitter (`grid_origin`, `grid_center`) und das Mesh mit. Test `tests/large_world/render_zones_shift.gd`: 0 Pixel Unterschied in Forward+, Mobile und Compatibility. Das Rauschen wird nach 262 144 m Gesamtverschiebung einmal neu gemischt (damit die Zahlen im Shader klein bleiben).
- `WorldSpaceLayer3D` ist auch in Compatibility geprüft: derselbe Test `render_layer.gd` (12 Prüfungen: Layer-Welt, Verdeckung durch Nahes, Größe, Flug auf den Planeten zu, Verschiebung) läuft in Forward+, Mobile und Compatibility gleich durch. Über 4 km mit Tiefenbereich-Aufteilung siehe `CAMERA_RANGE.md`.
- Noch nicht in master, daher nicht umgesetzt: `BBWater` (Wellenphase und Muster nach `v_world`), `BBTerrain` (Rauschen nach Weltposition) und `BBTerrainFoliage` (Wind nach Weltposition). Beim Einbau dasselbe Muster wie bei `FogZone3D` nehmen: der Knoten tritt `floating_origin_listener` bei, merkt sich in `apply_world_shift(offset)` `noise_origin -= offset` und gibt ihn als Uniform an den Shader, der ihn zur Weltposition addiert (oder den `shader_parameter` des `FloatingOrigin` per `global uniform` lesen).

## Grenzen (Stand Stufe 1)

- Eine Verschiebung weckt schlafende Körper und kann in sehr großen Szenen einen Frame lang ruckeln (viele statische Körper).
- SDFGI, Volumennebel mit Zeit-Glättung und Reflexionssonden zeichnen nach dem Verschieben einmal neu. Nicht gemessen (keine GPU in der Cloud).
- Code, der Weltpositionen länger als einen Tick in `Vector3` hält, muss `origin_shifted` auswerten oder `WorldPosition` nehmen.
- Nicht gemessen: Verhalten der Shader des Forks mit Weltpositionen weit weg vom Nullpunkt, wenn sie den `shader_parameter` nicht nutzen (Stand: nur `SurfaceLayerMaterial` benutzt Weltpositionen im Shader; die Atmosphäre rechnet mit Richtungen und Höhe aus Skriptwerten).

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
5. Partikel in Weltkoordinaten, Bildtests beim Verschieben (Stufe 1b, PR 251, 260).
6. Ferne Räume zeichnen: `WorldSpaceLayer3D` (PR 271).
7. Laden um den Spieler: `WorldStreamer3D` und `CellSource` (PR 276).
8. Spuren der Pakete und Oberflächenschichten überstehen die Verschiebung (Gruppe `floating_origin_listener`, `world_origin_parameter`).

## Testen

```
godot --headless --path tests/large_world -s shift_test.gd         # Funktionstest, Exitcode 0 = gut
godot --headless --path tests/large_world -s projectile_test.gd     # Schuss und WorldAnchor3D
godot --headless --path tests/large_world -s spaces_test.gd         # verschachtelte Räume
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_layer.gd   # ferner Raum als Layer, Exitcode 0 = gut
godot --headless --path tests/large_world -s stream_test.gd         # Laden und Entladen von Zellen
godot --headless --path tests/large_world -s measure_precision.gd  # Messtabellen
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_jitter.gd -- [--origin] --distances=0,1e4,1e5,1e6
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_shift.gd -- --case=particles|trails|cpu|fog|taa [--noshift] [--live]
xvfb-run godot --path tests/large_world --resolution 640x400 -s render_zones_shift.gd   # Nebelzone und Rauchwolke, Exitcode 0 = gut
```

## Modul entfernen

`scons module_large_world_enabled=no`. Ohne die Knoten `FloatingOrigin` und `WorldPosition` im Projekt lässt ein Export das Modul von selbst weg. Bestehende Projekte ändern sich nicht; nur die zwei kleinen Doppler-Änderungen in `camera_3d.cpp` und `audio_stream_player_3d.cpp` bleiben.
