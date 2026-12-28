# VFX-Graph-Blöcke als Knoten im Shader-Editor

Stand: PR 4 der Unity-Partikel-Reihe (Schritt 2 der VFX-Graph-Studie, siehe `VFX_GRAPH_STUDIE.md`).
Der Partikel-Graph ist der vorhandene VisualShader im Partikel-Modus. Die Blöcke sind normale
Knoten und stehen im Suchfenster unter **Particles → VFX Blocks → Initialize / Update**. Namen und
Anschlüsse folgen den Blöcken im Unity-Handbuch (Kontexte Initialize und Update), damit Unity-Nutzer
sie wiederfinden.

## Die Blöcke (zehn aus PR 327, sieben dazu)

| Gruppe | Knoten (Klasse) | Ausgänge |
|---|---|---|
| Initialize | Set Position (Sphere), (Cone), (Box), (Circle) | `position`, `direction` |
| Initialize | Velocity from Direction & Speed (Spherical) | `velocity` |
| Update | Conform to Sphere | `velocity` |
| Update | Collision (Plane), Collision (Sphere) | `velocity`, `collided` |
| Update | Kill (Sphere), Kill (Box) | `alive` |
| Update | Gravity, Linear Drag | `velocity` |
| Update | Turbulence | `velocity` |
| Update | Update Age | `age` (0 bis 1), `alive` |
| Update | Set Color / Size / Alpha over Life | `color`, `size`, `alpha` |

Klassen heißen `VisualShaderNodeVFX<Name>`, Basis ist `VisualShaderNodeVFXBlock`. Die Knoten sind
tabellengetrieben (eine Tabelle mit Anschlüssen und GLSL-Text je Block), ein weiterer Block ist
etwa 20 Zeilen.

## Was anders ist als in Unity

- **Ein Knoten liefert einen Wert, er setzt kein Attribut.** Unity-Blöcke schreiben ein Attribut mit
  Composition (Set, Add, Multiply, Blend). Hier verbindet man den Ausgang mit dem Eingang des
  Partikel-Ausgangsknotens (Start oder Process) oder rechnet vorher mit Mathe-Knoten. Add und Multiply
  sind also Mathe-Knoten, kein Schalter am Block.
- **Unverbundene Anschlüsse mit Eigenwert.** Bei `position` und `velocity` der Update-Blöcke
  gilt, solange nichts angeschlossen ist, Position und Geschwindigkeit des Partikels. Der angezeigte
  Standardwert (0) ist in diesem Fall ohne Wirkung.
- **Raum.** Der Shader rechnet im Weltraum, solange `local_coords` aus ist. Mittelpunkt, Ebene und
  Kasten der Update-Blöcke stehen dann in Weltkoordinaten. Die Initialize-Blöcke liefern Werte relativ
  zum Emitter.
- **Kollision ändert nur die Geschwindigkeit.** Der Prozess-Ausgang von Godot hat keinen Anschluss
  für die Position, deshalb gibt es keine Korrektur der Position. Es wird gespiegelt, sobald der nächste
  Schritt hinter die Fläche führen würde. Bei einem großen Zeitschritt prallt das Partikel dadurch etwas früher ab (Abstand bis Geschwindigkeit mal Schritt), es taucht aber nicht in die Fläche ein: gemessen mit Schritten von 0,25 s lag der tiefste Punkt bei −0,88 m statt −1 m (`blocks_test`, Fall „0.25 s steps“). Ein Partikel, das schon hinter der Fläche entsteht, wird nach vorn durchgelassen.
- **Kill = `alive` an den Anschluss Active.** `alive` ist `false`, solange das Partikel in der Form
  liegt (oder außerhalb, wenn `inverted` an ist). Der Active-Anschluss tötet das Partikel in Godot.
- **Conform to Sphere ist eine eigene Näherung.** Das Unity-Handbuch nennt die Formel nicht, die
  Parameter (Radius, Anzieh- und Haftgeschwindigkeit, Haftdistanz) tragen dieselben Namen.
- **Kegelachse +Y, Kreisscheibe in der XZ-Ebene.** Die Achsen sind anders als bei den
  Emissionsformen des Prozessmaterials (dort −Z nach dem Importer-Spiegel), weil der Graph im
  Partikelraum arbeitet.

## Kräfte und Verlauf über die Lebensdauer

- **Gravity** addiert `force` (Standard 0, −9,81, 0) mal Zeitschritt zur Geschwindigkeit. **Linear Drag** bremst mit `drag_coefficient` je Sekunde (ohne die Option „Use Particle Size“ aus Unity).
- **Turbulence** schiebt mit einem Rauschfeld (Value-Noise, 1 bis 4 Oktaven; `intensity`, `drag`, `frequency`, `roughness`, `lacunarity`, `evolution_speed`). Die Formel ist eine eigene Näherung, Unity veröffentlicht sie nicht. Die Hilfsfunktionen kommen einmal je Shader (`__vfx_turbulence`).
- **Update Age** zählt das Alter in `CUSTOM.y` (0 bis 1 über die Lebensdauer) und gibt `alive` für den Active-Anschluss aus (Age Particles und Reap Particles in Unity). Der Kanal `CUSTOM.y` ist damit belegt. Die Over-Life-Blöcke lesen ihn, solange `age` nichts angeschlossen hat; besser ist es, den Ausgang `age` anzuschließen.
- **Set Color / Size / Alpha over Life** mischen von einem Start- zu einem Endwert, `curve_power` biegt die Mischung. Statt einer Kurve oder eines Verlaufs als Resource gibt es also zwei Werte und einen Exponenten; wer mehr braucht, nimmt den Ausgang von Update Age und die vorhandenen Kurven- oder Verlaufsknoten.
- **Scale-Anschluss im Process-Ausgang:** Set Size over Life wird an `Scale` des Process-Ausgangs gehängt. Dieser Anschluss setzt die Position des Partikels auf 0, solange die Korrektur aus PR 123 nicht in master ist (Partikel erscheinen dann am Ursprung der Welt). Der Test überspringt diesen Fall ohne die Korrektur und meldet ihn.

## Test

`tests/vfx_blocks` baut fünf Partikel-Shader aus den Knoten und misst die Ausdehnung der Wolke im
Bild (Vulkan, lavapipe): Kugel + Kugel-Geschwindigkeit, Kegel mit Aufwärtsgeschwindigkeit, Aufprall
auf eine Ebene bei y = −1 (unterster Punkt −1,02 m) und ein Kill-Kasten (Wolke 2,1 m breit bei
2 m Kasten). Aufruf: `godot --path tests/vfx_blocks -- --out=/tmp/vfx_blocks.png`, am Ende steht
`VFX BLOCKS TEST PASSED`. Bild: `/mnt/project-files/unity-particles/vfx-bloecke-vulkan-lavapipe.png`.

`blocks2_test` (`--main-scene res://blocks2_test.tscn`) prüft die neuen Blöcke: Gravity (Wolke bleibt unter 1 m), Linear Drag (hält bei etwa 1,3 m statt bei 7,5 m), Turbulence (Streuung in alle Richtungen), Size over Life mit Update Age (Fläche nach der halben Zeit unter 60 %, danach nichts mehr; mit der Korrektur aus PR 123 gemessen: 3625, 1135, 0 Pixel) und Color/Alpha over Life (Rot fällt von 0,98 auf 0,60). Bild: `/mnt/project-files/unity-particles/vfx-bloecke-2-vulkan-lavapipe.png`.

## Nicht gebaut

- Spawn-Kontext (Rate, Burst, Schleifen): kommt über `ParticleSystem3D` (nächster Schritt), kein eigener
  Tab im Shader-Editor.
- Weitere Blöcke (Force mit Feldern, Vector-Field-Kraft, Output-Kontexte, Orient): gleiche Tabelle, bei Bedarf.
- Strips: nicht neu gebaut, siehe `VFX_GRAPH_STUDIE.md` (Abschnitt Strips und Import).

**Unabhängig von Fenstergröße und Bildrate:** beide Tests zeichnen in einen eigenen `SubViewport` fester Größe, die Partikel laufen mit festem Schritt (`fixed_fps` 60), und die Grenzen sind Schranken, die aus den Zahlen des Falls folgen (Tempo mal Lebensdauer, Größe des Kastens), keine Messwerte eines Bildes. Die Ausdehnung einer Wolke ist die Vereinigung aller Bilder zwischen 2,0 und 3,5 s. Geprüft in Fenstern von 800x600 und 1024x768.
