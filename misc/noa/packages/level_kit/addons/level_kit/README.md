# Level Kit

Level direkt im Editor aufbauen, wie mit Unitys ProBuilder: Wände, Türen, Treppen und Bögen als **bearbeitbare Polygonnetze**, ohne Blender. Das fertige Ergebnis ist ein gewöhnliches Mesh mit Lightmap-UVs und Kollision. Das Spiel braucht von diesem Paket **nichts**.

Nur GDScript, läuft in jedem Build von Godot-Noa. Eigener Code. Frei lizenzierte Projekte mit ähnlichem Ziel (Cyclops Level Builder, godot-ply, CSG Blockout, alle MIT) wurden nur auf ihre Funktionen hin angesehen, nichts daraus ist übernommen.

## Installieren

1. Im Paketmanager **Level Kit** wählen (Ordner `res://addons/level_kit`).
2. Unter Projekt > Projekteinstellungen > Plugins **Level Kit** einschalten.
3. Projekt > Werkzeuge > **Level Kit** > *New Box* (oder Stairs, Arch, Doorway, ...) legt einen `LevelBlock3D` in die Szene.

## Was es kann

**Formen** (`LevelShapes`): Box, Plane, Ramp, Stairs (Stufenzahl), Arch (Rundbogen mit Segmenten), Doorway, Cylinder und Prism (Seitenzahl), dazu `extrude_outline` für jeden eigenen Umriss. Der Ursprung liegt in der Mitte des Bodens.

**Bearbeiten** (`LevelOps`, alles bleibt geschlossen, wenn das Netz geschlossen war):

| Funktion | Wirkung |
| --- | --- |
| `extrude(m, faces, offset)` | Flächen herausziehen oder eindrücken, Seitenwände entstehen. Zusammenhängende Flächen bewegen sich als ein Block. |
| `inset(m, faces, amount)` | Fläche nach innen verkleinern, Ring dazwischen. Mit `extrude` ergibt das Fenster und Nischen. |
| `loop_cut(m, a, b, t)` | Schnitt rund um eine Quad-Reihe, bei Bruchteil `t` der Kante. Nachbarn, die keine Vierecke sind, bekommen den Punkt mit, es gibt keine Löcher. |
| `bevel_edge(m, a, b, width)` / `bevel_edges` | Kante abfasen, auch an Ecken mit mehr als drei Flächen. |
| `subdivide(m, faces)` | Fläche in je ein Viereck pro Ecke teilen. |
| `weld(m, distance)` | Punkte zusammenfassen, zusammengefallene Flächen entfernen. |
| `flip_faces`, `delete_faces`, `translate_vertices` | Fläche umdrehen, löschen, Punkte verschieben. |

**Textur pro Fläche** (`LevelUV`): Verschiebung, Wiederholungen pro Meter (negativ spiegelt), Drehung, Anpassen auf die Fläche (`fit`), Übernehmen von einer anderen Fläche. Zwei Arten: an den Weltachsen ausgerichtet (Wände stehen aufrecht, Böden laufen entlang X und Z) oder an der längsten Kante der Fläche. Die Koordinaten kommen aus der Ebene der Fläche selbst, ein Nachbarpunkt zieht sie nicht mit.

**Materialien und Glättung**: jede Fläche hat einen Material-Platz (`materials` am Block) und eine Glättungsgruppe (0 = flach, gleiche Zahl = weich, wie bei der Rundung des Bogens und beim Zylinder).

**Kollision** (`LevelBuild.Collision`): keine, Trimesh oder konvexe Hülle.

## Backen: das fertige Level

`LevelBlock3D` speichert sein Mesh mit der Szene, das Spiel baut nichts neu. Nur die Kollision entsteht beim Laden. Für ein fertiges Level: Projekt > Werkzeuge > Level Kit > **Bake Selected Blocks** oder **Bake All Blocks in Scene**. Jeder Block wird zu

- einem `MeshInstance3D` mit demselben Namen, Platz und denselben Materialien und **Lightmap-UVs (UV2)**,
- einem `StaticBody3D` mit einem `CollisionShape3D`, wenn der Block Kollision hatte,

ohne Skript. Eigene Unterknoten des Blocks wandern mit. Das Backen lässt sich mit Strg+Z zurücknehmen. Beim Export warnt das Paket, wenn eine Szene noch bearbeitbare Blöcke enthält (sie laufen, ziehen aber die Skripte des Pakets ins Spiel).

## Im Code

```gdscript
var wall := LevelShapes.box(Vector3(6, 3, 0.4))
var front := 0                                    # Fläche 0 ist die Vorderseite (+Z)
LevelOps.inset(wall, [front], 0.5)
LevelOps.extrude(wall, [front], Vector3(0, 0, -0.2))   # Nische
var block := LevelBlock3D.new()
block.level_mesh = wall
add_child(block)
```

## Demo und Tests

`demo/level_demo.tscn` baut eine kleine Halle nur aus Blöcken (Bogen, Tür, Treppe, Rampe, Säule, Pfeiler mit Schnitt und Fase, Plattform mit Nische). Taste **B** backt alles in gewöhnliche Knoten.

```bash
godot --headless --path misc/noa/packages/level_kit -s tests/run.gd
```

Die Prüfungen rechnen die Rauminhalte der Formen und nach jeder Bearbeitung nach, prüfen, dass jedes Netz geschlossen bleibt, die Dreiecke konkaver Flächen richtig herum laufen, die UVs nicht gespiegelt sind und der gebackene Knoten kein Skript hat.

## Grenzen

- Flächen müssen eben sein, Rundungen entstehen aus vielen kleinen Flächen.
- Abfasen mehrerer Kanten, die sich eine Ecke teilen, geschieht nacheinander: eine Kante, die der erste Schritt aufgebraucht hat, wird übersprungen.
- Zahl der Punkte, Kanten und Flächen ist nicht begrenzt, sehr große Blöcke (zehntausende Flächen) werden bei jeder Änderung ganz neu gebaut.
- Die Bedienung im 3D-Editor mit Auswählen und Ziehen von Punkten, Kanten und Flächen kommt in einem eigenen Schritt.
