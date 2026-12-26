# VFX-Graph-Blöcke als Knoten im Shader-Editor

Stand: PR 4 der Unity-Partikel-Reihe (Schritt 2 der VFX-Graph-Studie, siehe `VFX_GRAPH_STUDIE.md`).
Der Partikel-Graph ist der vorhandene VisualShader im Partikel-Modus. Die Blöcke sind normale
Knoten und stehen im Suchfenster unter **Particles → VFX Blocks → Initialize / Update**. Namen und
Anschlüsse folgen den Blöcken im Unity-Handbuch (Kontexte Initialize und Update), damit Unity-Nutzer
sie wiederfinden.

## Die zehn Blöcke

| Gruppe | Knoten (Klasse) | Ausgänge |
|---|---|---|
| Initialize | Set Position (Sphere), (Cone), (Box), (Circle) | `position`, `direction` |
| Initialize | Velocity from Direction & Speed (Spherical) | `velocity` |
| Update | Conform to Sphere | `velocity` |
| Update | Collision (Plane), Collision (Sphere) | `velocity`, `collided` |
| Update | Kill (Sphere), Kill (Box) | `alive` |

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
  Schritt hinter die Fläche führen würde. Bei sehr großem Schritt kann ein Partikel kurz eintauchen.
- **Kill = `alive` an den Anschluss Active.** `alive` ist `false`, solange das Partikel in der Form
  liegt (oder außerhalb, wenn `inverted` an ist). Der Active-Anschluss tötet das Partikel in Godot.
- **Conform to Sphere ist eine eigene Näherung.** Das Unity-Handbuch nennt die Formel nicht, die
  Parameter (Radius, Anzieh- und Haftgeschwindigkeit, Haftdistanz) tragen dieselben Namen.
- **Kegelachse +Y, Kreisscheibe in der XZ-Ebene.** Die Achsen sind anders als bei den
  Emissionsformen des Prozessmaterials (dort −Z nach dem Importer-Spiegel), weil der Graph im
  Partikelraum arbeitet.

## Test

`tests/vfx_blocks` baut vier Partikel-Shader aus den Knoten und misst die Ausdehnung der Wolke im
Bild (Vulkan, lavapipe): Kugel + Kugel-Geschwindigkeit, Kegel mit Aufwärtsgeschwindigkeit, Aufprall
auf eine Ebene bei y = −1 (unterster Punkt −1,02 m) und ein Kill-Kasten (Wolke 2,1 m breit bei
2 m Kasten). Aufruf: `godot --path tests/vfx_blocks -- --out=/tmp/vfx_blocks.png`, am Ende steht
`VFX BLOCKS TEST PASSED`. Bild: `/mnt/project-files/unity-particles/vfx-bloecke-vulkan-lavapipe.png`.

## Nicht gebaut

- Spawn-Kontext (Rate, Burst, Schleifen): kommt über `ParticleSystem3D` (nächster Schritt), kein eigener
  Tab im Shader-Editor.
- Weitere Blöcke (Turbulence, Gravity, Force, Set Color over Life, Output-Kontexte): gleiche Tabelle,
  erst nach Rückmeldung zu diesen zehn.
- Strips (Trails als eigener Kontext): später.
