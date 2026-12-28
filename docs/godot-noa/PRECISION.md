# Normale oder doppelte Genauigkeit

Godot rechnet Positionen, Drehungen und Physik mit `float` (32 Bit). Mit `scons precision=double` rechnet es mit 64 Bit. Das ist ein **Build-Schalter**, kein Laufzeit-Schalter: Die Größe von `Vector3`, `Transform3D` und allem, was sie enthält, ändert sich, also braucht ein Double-Spiel einen **Double-Editor und Double-Exportvorlagen**, und jede GDExtension muss ebenfalls mit `precision=double` gebaut sein. Beides gleichzeitig in einer Datei geht nicht.

## Empfehlung

1. **Standard: normale Genauigkeit plus `FloatingOrigin`** (Modul `large_world`, siehe `LARGE_WORLDS.md`). Das deckt Welten bis weit über 100 km ab, ohne Mehrkosten, mit den normalen Vorlagen und allen Erweiterungen von Dritten.
2. **Double nur, wenn eine einzige Physikwelt weit vom Nullpunkt zusammenhängend gebraucht wird und man die Welt nicht verschieben kann.** Typisch: der Server eines Spiels, in dem die Spieler weit auseinander sind (ein Nullpunkt kann nicht für alle nah sein), oder eine Simulation, die über Tausende Kilometer läuft. Der Client des gleichen Spiels bleibt normal (siehe unten, Mischbetrieb).
3. Für Weltraum und sehr Kleines (Käfer in einem Raumschiff) ist `WorldSpace3D` die bessere Antwort als Double: jede Ebene rechnet mit kleinen Zahlen.

| Spiel | Genauigkeit |
|---|---|
| Welt bis etwa 10 km um den Nullpunkt | normal (nichts tun) |
| Große Welt, Spieler bewegt sich weit (100 km und mehr), Physik nur in seiner Nähe | normal + `FloatingOrigin` |
| Weltraum, Planeten, mehrere Maßstäbe | normal + `FloatingOrigin` + `WorldSpace3D` |
| Server mit weit verteilten Spielern in einer Physikwelt | Server double, Clients normal |
| Eine Simulation mit vielen Körpern, die weit weg vom Nullpunkt dauerhaft zusammen laufen muss | double (Editor, Vorlagen, Erweiterungen) |
| Viel Netzverkehr mit Vektoren, Handy, Spiel mit Erweiterungen von Dritten | normal |

## Was Double kostet (gemessen)

Cloud-VM (4 Kerne), beide Vorlagen `template_release` mit **allen** Modulen des Forks (ohne C#), gleicher Code, `tools/godot-noa/precision_bench.sh` (Median beziehungsweise Mittel aus 5 Läufen):

| Messung | normal | double | Unterschied |
|---|---|---|---|
| GDScript: Transform3D- und Vector3-Schleife (300 000 Schritte) | 32,4 ms | 36,3 ms | +12 % |
| GDScript: PackedVector3Array füllen und lesen (2 Mio.) | 73 ms | 80 ms | +10 % |
| GDScript: AABB und Quaternion (200 000) | 22,9 ms | 25,1 ms | +10 % |
| GodotPhysics3D, 600 Körper ohne Schlafen, ein Tick | 5,55 ms | 5,76 ms | +4 % |
| Jolt Physics, 600 Körper ohne Schlafen, ein Tick | 1,74 ms | 2,00 ms | +15 % |
| Speicher: `PackedVector3Array` mit 2 Mio. Punkten | 22,9 MB | 45,8 MB | ×2 |
| Speicher: `Array` mit 1 Mio. Zahlen (Variant wird größer) | 22,9 MB | 38,1 MB | +66 % |
| Speicher: 200 000 `Transform3D` in Variants | 14,6 MB | 27,0 MB | +85 % |
| Speicher: 20 000 `Node3D` | 24,8 MB | 29,6 MB | +19 % |
| Datei der Vorlage | 93,08 MB | 93,77 MB | +0,7 % |
| Netz und Speichern: `var_to_bytes` einer Liste mit Vektoren, Transform, Array | 116 Byte | 196 Byte | +69 % |

Nicht gemessen: Bildzeit auf echter GPU (die Cloud hat nur Software-Vulkan; der Double-Renderer rechnet die Modellmatrizen auf der CPU kamerarelativ, das kostet etwas CPU je sichtbarem Objekt), ein echtes Spiel, Handy.

## Was Double bringt (gemessen)

Ein Körper ohne Schwerkraft und Dämpfung mit 0,2 m/s soll in 698 Ticks 2327 mm fahren (`precision_bench.sh`, Fall `jitter`):

| Abstand vom Nullpunkt | GodotPhysics normal | Jolt normal | beide double |
|---|---|---|---|
| 0 km | 2327 mm | 2327 mm | 2327 mm |
| 100 km | **0 mm** (bleibt stehen) | **0 mm** | 2327 mm |
| 1000 km | **0 mm** | **0 mm** | 2327 mm |

Der Schritt von 3 mm pro Tick geht in normaler Genauigkeit ab 100 km im Rundungsfehler unter. Mit `FloatingOrigin` liegt der Spieler dagegen immer nahe am Nullpunkt und das Problem tritt gar nicht auf. Siehe auch die Messwerte in `LARGE_WORLDS.md` (Schrittweite 1 mm bei 10 km, 8 mm bei 100 km, 62 mm bei 1000 km).

## Laufen unsere Module, Pakete, Shader mit Double?

- **Übersetzen:** Der ganze Fork baut mit `precision=double` ohne Fehler (alle Module außer C#, Forward+, Mobile und Compatibility; 17:45 min auf 4 Kernen, wie normal). Jolt hat `JPH_DOUBLE_PRECISION` schon in seiner SCsub.
- **Eigene Module:** Die Durchsicht der Module im Master (Post-Process, BBMesh, Atmosphäre, Oberflächenschichten, Wetter, Qualitätsstufen, `large_world`) fand nichts, was `Vector3`, `Transform3D` oder `real_t` roh in einen GPU-Puffer kopiert; Push-Konstanten sind `float`, Materialparameter laufen über Variants, die Partikel-Verschiebung der `large_world` benutzt `float[3]`. Neue Module mit eigenen GPU-Puffern müssen darauf achten (kein `memcpy` von `Vector3`).
- **Bild:** Atmosphären-Himmel und `SurfaceLayerMaterial` (Muster nach Weltposition) auf einer 400-m-Fläche, Kamera 1 m weiterbewegt (Forward+, Software-Vulkan, `precision_bench.sh` Fall `render`): normal und double liefern bei 0 km und 100 km **dasselbe Bild** (0 Pixel Unterschied über der Schwelle), bei 1000 km 79 von 64 000 Pixeln (die Weltposition im Shader bleibt `float`; der Double-Renderer macht nur die Matrizen genau, nicht die Muster-Koordinaten). Muster nach Weltposition werden also auch bei Double erst ab etwa 1000 km leicht gestuft; wer dort Muster braucht, nutzt den `shader_parameter` des `FloatingOrigin` (`LARGE_WORLDS.md`).
- **GDScript-Pakete** (Wind, Spline, Decal, Cloth, ...): reines GDScript, rechnet mit `Vector3` und läuft in beiden Bauarten.
- **WorldPosition** hat in beiden Bauarten dasselbe Byteformat (29 Byte). Ein Server mit Double und Clients mit normaler Genauigkeit können sich Positionen schicken.
- **Mischbetrieb im Netz:** Double schreibt `Vector3` und Verwandte mit 64 Bit, beide Bauarten lesen beide Formate (gemessen mit `var_to_bytes` / `bytes_to_var` zwischen den beiden Vorlagen). Double-Server und normale Clients (und umgekehrt) funktionieren, nur die Pakete werden größer (siehe Tabelle).

## Bauen und Ablegen

```
scons platform=linuxbsd target=editor precision=double
scons platform=linuxbsd target=template_debug precision=double
scons platform=linuxbsd target=template_release precision=double
```

Die Dateien heißen `godot.<plattform>.<ziel>.double.<arch>`. Die Versionszeichenfolge enthält `.double` (`4.9.dev.double.custom_build...`), und der Ordner der Exportvorlagen heißt danach (`4.9.dev.double`): ein Double-Editor findet die normalen Vorlagen nie und umgekehrt. Offizielle Vorlagen zum Herunterladen gibt es für Double nicht, sie müssen selbst gebaut werden.

Ein Projekt merkt sich die Wahl: `config/features` enthält `"Double Precision"`, sobald es in einem Double-Editor gespeichert wurde. Ein Editor mit normaler Genauigkeit fragt dann beim Öffnen nach (Projektmanager) und meldet es in der Projektprüfung. Umgekehrt meldet der Double-Editor ein normal gespeichertes Projekt als Info.

## GDExtensions

Eine GDExtension muss in der Genauigkeit des Spiels gebaut sein (godot-cpp: `precision=double`). In der `.gdextension`-Datei trägt der Eintrag dafür das Wort `double`:

```
[libraries]
linux.debug.x86_64 = "bin/libfoo.linux.template_debug.x86_64.so"
linux.debug.double.x86_64 = "bin/libfoo.linux.template_debug.double.x86_64.so"
```

Ein Double-Build nimmt den Eintrag mit `double` (er hat mehr Wörter und gewinnt). Neu: Wählt er einen Eintrag **ohne** `double`, warnt er beim Laden (und der Projektmanager vorher), weil eine normal gebaute Bibliothek dort falsche Größen für `Vector3` usw. annimmt. Ein Build mit normaler Genauigkeit erkennt Erweiterungen, die nur `double`-Einträge haben, und sagt das, statt "keine Bibliothek für diese Plattform" zu melden.

## Selbst messen

```
tools/godot-noa/precision_bench.sh <godot normal> <godot double> [Läufe]
```

Beide Dateien können Editoren oder Exportvorlagen sein (Vorlagen können kein `--path`, das Skript packt das Testprojekt dafür mit `tools/godot-noa/make_test_pck.py` in eine PCK neben eine Kopie der Datei). Das Testprojekt liegt in `tests/large_world/precision_bench`; die Fälle `math`, `memory`, `physics`, `jitter`, `marshal` laufen ohne Fenster, `render` braucht ein Fenster (Xvfb genügt) und `--rendering-method forward_plus`.
