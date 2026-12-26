# Physik prüfen und verbessern

Stand 2026-12-26. Messwerkzeug: `tools/godot-noa/bench/physics` (GDScript, ohne Fenster, ohne GPU).

    python3 tools/godot-noa/bench/physics/run.py <godot-editor-build> [--dims 3d,2d] [--engines "Jolt Physics,GodotPhysics3D"] [--scenarios stack,pile] [--setting physics/2d/solver/solver_iterations=32]

Jeder Lauf ist ein eigener Prozess mit `--headless --fixed-fps 60` (die Simulation wartet nicht auf die Uhr). Alle Szenen stehen in `bench3d.gd` und `bench2d.gd`, die Ausgabe sind Zeilen `RESULT <name> <werte>`. Ein optimierter Editor-Build (`optimize=speed`) ist nötig, sonst misst man den Interpreter.

## Messwerte (4 Kerne, Cloud, 60 Ticks pro Sekunde)

Alle Zeiten in Millisekunden pro Physik-Tick (Aufruf von `physics_frame` zu `physics_frame`).

| Szene | Jolt (3D) | Godot Physics 3D | Godot Physics 2D |
|---|---|---|---|
| Turm aus 10 Kisten, 10 s: seitlicher Versatz / Einsinken | 5,3 cm / 1,2 cm | 7,6 cm / 9,3 cm | 1,6 px / 2,8 px (100 px = 1 m) |
| Pyramide aus 78 Kisten, Spitze (Soll 11,50) | 11,494 | 11,394 | 1147,05 (Soll 1150) |
| 1000 Kisten und Kugeln in einem Behälter | 3,5 ms, 0 verloren | 8,0 ms, 11 verloren | 10,3 ms, 16 verloren |
| 6000 Kisten im Behälter | 42 ms | 180 ms | nicht gemessen |
| Kette aus 30 Gliedern (Pin-Gelenk), größte Lücke | 17 cm (Glied 50 cm) | 154 cm | 57 px (Glied 50 px) |
| Gewicht 10:1 auf leichten Kisten / 100:1 | hält / fällt um | hält / fällt um | hält / fällt um |
| Ball rollt über 100 aneinandergelegte Kisten, höchster Hüpfer | 1,3 cm | 6,9 cm | 3,0 px |
| Charakter über aneinandergelegte Kisten | kein Haken | kein Haken | kein Haken |
| 20 000 Strahlen gegen 2000 Kisten | 1,3 µs | 3,4 µs | 8,5 µs |
| 5000 Kugel-Bewegungstests (`cast_motion`) | 8 µs | 14 µs | 126 µs |
| 5000 Überlappungstests (`intersect_shape`) | 10 µs | 7 µs | 39 µs |
| Zweimal derselbe Lauf (Prüfsumme der Endpositionen) | gleich | gleich | gleich |

Ohne CCD durchschlagen kleine schnelle Körper dünne Wände in allen Engines (Kugel 0,1 m, ab 30 m/s). Mit CCD hielt jede Engine, in 2D erst nach dem Fix unten.

## Befunde

1. **2D: `continuous_cd = Cast Shape` ließ schnelle Körper durch dünne Wände** (6 von 10 Bällen bei 1500 px/s, 8 von 10 bei 6000 px/s). Der Modus erzeugte Kontakte am Ende der Bewegung, die verfehlt wurden oder falsch herum zeigten. Behoben: dynamische Körper ziehen die ganze Form entlang der Bewegung, suchen den ersten Berührpunkt und kürzen die Geschwindigkeit wie im Strahl-Modus. Test: `tools/godot-noa/tests/physics_2d_ccd`.
2. **Jolt: höchstens 10 240 Körper.** Ab dem 10 241. Körper gibt es nur eine Fehlermeldung, der Körper wird nicht simuliert (er steht still in der Luft). Mehr Spielraum kostet kaum etwas: 65 536 Körper, 262 144 Paare und 102 400 Kontakte brauchen 4 MB mehr Speicher.
3. **2D-Gelenke sind weich und bei schweren Enden instabil:** die schwingende Kette streckt sich auf mehr als die doppelte Länge. Mit 32 statt 16 Löser-Durchläufen sind es 7,8 px, mit 64 nur 4,8 px, aber die Kosten steigen für alle Körper (1000er-Haufen 10 ms, 13 ms, 18 ms). Szene `hang` (Kette hängt senkrecht, Ende 20 mal schwerer): schon mit den Standardwerten faltet sich die Kette zusammen oder schleudert das Ende 6000 px weit weg (mittlere Lücke 15 px statt 0). Versucht und verworfen: zusätzliche Durchläufe nur für Gelenke (0 bis 32), andere Korrekturstärke (0,05 bis 0,4): das Ergebnis springt chaotisch zwischen stabil und explodierend, auch bei gleichmäßigen Ketten wurde es nicht besser. Ursache ist vermutlich, dass der Gelenk-Löser die Positionskorrektur als echte Geschwindigkeit einbringt (Energie). Die Abhilfe braucht zwei Dinge zugleich, beide jetzt als Option (PR 479, `physics/2d/solver/stable_joints`, Standard aus): Positionskorrektur über Pseudo-Geschwindigkeiten (Split-Impuls) und mindestens zwei Unterschritte pro Physikschritt, die nur laufen, solange ein aktiver Körper ein Gelenk hat. Allein hilft keines: nur Unterschritte retten die schwingende Kette (57 px auf 4 px), aber nicht das schwere Ende (auch bei 480 Hz chaotisch); nur Split-Impuls rettet das schwere Ende, lässt die schwingende Kette aber explodieren. Zusammen: schwingende Kette 0,96 px, hängende Kette mit schwerem Ende 0,04 px Lücke und Ende bei 1475,9 von 1475 px. Kosten: 1000er-Haufen 7,1 ms ohne und 19,5 ms mit zwei Unterschritten, ohne Gelenke in der Szene unverändert (gleiche Prüfsumme). Test: `tools/godot-noa/tests/physics_2d_joints`. Damit ist für Gelenke keine zweite 2D-Engine nötig.
4. **Tempo:** Jolt ist 2 bis 5 mal schneller als Godot Physics 3D. Godot Physics 2D braucht für 1000 Körper 10 ms und ist damit die langsamste der drei. Aufteilung eines Schritts im 1000er-Haufen (Cloud, µs): Kräfte plus Broadphase 1100 bis 1700, Inseln 400 bis 500, Kontakte vorbereiten 800 bis 1000, Löser 2000 bis 3000 (ein Haufen ist eine Insel, also ein Thread), Geschwindigkeiten und Schlaf 300. Pro Schritt entstehen und verschwinden 900 bis 1550 Paare bei rund 5450 Paaren; das ändert sich nicht, wenn die Paar-Erweiterung des BVH auf 2, 5 oder 10 px gesetzt wird. Ein Gewinn ohne geänderte Ergebnisse ist ohne Profiler mit Symbolen (`perf record` am PC) nicht sichtbar; kleine Umbauten in `solve` bringen nach Schätzung unter 10 %.
5. **Stabilität:** Jolt hält Türme und Pyramiden ruhig, schläft ein und ist reproduzierbar. Ein schwerer Körper (100:1) auf leichten reißt in allen Engines den Turm um.
6. Gelenke: Jolt unterstützt weniger Einstellungen als Godot Physics (zum Beispiel Weichheit, Dämpfung und Rückfederung bei Pin, Hinge, Slider, 6DOF), Godot gibt dafür Warnungen aus.

## Lücken gegenüber Unity (am Code geprüft)

- **2D-Gelenke:** Godot hat nur Pin (mit Grenzen und Motor), Groove und gedämpfte Feder. Unity kennt zusätzlich Distance, Fixed, Friction, Relative, Slider, Target und Wheel.
- **2D-Effektoren:** Area, Buoyancy, Platform, Point und Surface Effector gibt es nicht.
- **Unity-Aufrufe:** `Physics.RaycastAll`, `SphereCast`, `OverlapSphere`/`OverlapBox`, `CheckSphere`, `ClosestPoint` und `ComputePenetration` gibt es nur als `intersect_ray` mit Schleife oder als Anfrage-Objekte.
- **Unity-Import:** der Importer übernimmt von Rigidbody nur Masse, Dämpfung, Schwerkraft und Kinematik; Constraints, Interpolation, Kollisionsmodus, Physic Materials, Trigger je Collider, Gelenke, CharacterController, WheelCollider und die ganze 2D-Physik fehlen.
- **Fahrzeuge:** `VehicleBody3D` hat ein einfaches Reifenmodell (keine Reibungskurven wie Unitys WheelCollider).
- **Debug:** kein Fenster, das Kontakte, Schlafzustand und Grenzen der Körper zeigt (Unitys Physics Debugger).

## Nicht hier

- Genauigkeit normal oder doppelt (`precision=double`): Thread "Riesige und winzige Welten ohne Zittern", `LARGE_WORLDS.md`.
- Interpolation zwischen Physik und Bild und eigene Threads: Thread "Physik und Rendering sauber trennen".
- Viele Kerne für die Physik: `MULTICORE.md`-Thread (Worker-Pool, Jolt-Einreihung).
- Stoff, weiche Körper, Flüssigkeiten, Zerstörung: eigene Pakete.
