# Cloth Kit

Stoff für Fahnen, Umhänge, Vorhänge und Tischdecken. Optionales Paket für Godot-Noa, nur GDScript, kein fremder Code. Es baut auf dem Soft Body der Physik-Engine auf (`SoftBody3D` mit Jolt), den Godot-Noa schon mitbringt: Das Paket nimmt einem die Arbeit drumherum ab (Netz erzeugen, Kante festhalten, Wind, Figuren, Kosten im Griff halten).

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Cloth Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/cloth_kit`.
2. **Projekt > Projekteinstellungen > Plugins > Cloth Kit** einschalten. Das macht nur die Einstellungen unter *Noa > Cloth* sichtbar. Die Knoten laufen auch ohne.
3. **Projekt > Projekteinstellungen > Physik > 3D > Physik-Engine** auf **Jolt Physics** stellen. Mit Godot Physics ist der Soft Body deutlich schwächer, der Knoten warnt dann.

Demo: `res://addons/cloth_kit/demo/cloth_demo.tscn` (Fahne am Mast, Figur mit Umhang, Vorhang, Tischdecke; Tasten 1 bis 4 Qualität, W Wind, Pfeile drehen den Wind, Leertaste lässt die Figur gehen).

## Der Knoten ClothPatch3D

Ein Stück Stoff. Er ist ein `SoftBody3D`, baut sein Netz selbst und hält eine Kante fest.

| Einstellung | Bedeutung |
| --- | --- |
| `shape` | `FLAG` (Mast links, zeigt nach +X), `CAPE` (kann um die Schultern gebogen und unten schmaler sein), `CURTAIN` (hängt vom Ursprung nach unten), `SHEET` (liegt flach und fällt) |
| `size`, `curve_degrees`, `bottom_width` | Maße in Metern, Biegung um die Senkrechte, Breite unten im Verhältnis zu oben |
| `pin_edge` | Welche Kante gehalten wird: `TOP`, `LEFT`, `RIGHT`, `BOTTOM`, `TOP_CORNERS`, `NONE` (der Stoff fällt) |
| `pin_target` | Der Knoten, dem die gehaltene Kante folgt: Mast, `BoneAttachment3D` an der Schulter, Tür. Leer = der Elternknoten. Ein SoftBody3D folgt seinem Elternknoten nicht von selbst, das erledigt dieses Feld |
| `fabric` | `SILK`, `COTTON`, `CANVAS`, `LEATHER` (Gewicht je Quadratmeter, Steifigkeit, Dämpfung, Luftwiderstand), `CUSTOM` lässt die Werte des SoftBody3D in Ruhe |
| `weight_scale`, `color`, `material` | Schwerer oder leichter, einfache Farbe oder eigenes Material (UV von 0 bis 1 über den ganzen Stoff) |
| `use_wind`, `wind_scale`, `turbulence`, `streaming` | Wind an/aus, wie stark er an diesem Stoff zieht, wie sehr Richtung und Stärke schwanken, wie stark er den Stoff mitnimmt (Fahne: 0,6; ein schwerer Vorhang hinterm Fenster: `wind_scale` 0,2) |
| `quality` | `INHERIT` (Projektqualität, die der Spieler ändern kann) oder eine feste Stufe |
| `priority`, `always_active`, `sleep_distance_scale`, `offscreen_grace` | Wer bei Platzmangel gewinnt, ob er nie schläft, Faktor auf die Schlaf-Entfernung, Sekunden, die er nach dem Verlassen des Bildes weiterläuft |

Aus dem Code: `rebuild()` (neu aufbauen, der Stoff beginnt wieder in Ruhe), `sleep()`/`wake()` (schlafen legen oder wecken; der Stoff bleibt in der letzten Pose stehen und kostet nichts), `get_point_position(i)`, `get_world_center()`.

Kleiner Stolperstein: Ein SoftBody3D setzt sich im Spiel selbst auf den Ursprung der Welt, `global_position` des Knotens ist dann null. `get_world_center()` gibt die Mitte des Stoffs zurück.

## Wind

Der Wind kommt aus zwei Quellen, die sich addieren: dem **Wind Kit** (wenn es installiert ist und ein `WindSystem` läuft, mit seinen Böenbändern) und `ClothSettings.manual_wind` (ein Vektor in m/s, den das Spiel selbst setzt). Der Stoff wird auf zwei Wegen bewegt: Jolt drückt auf die Fläche (je nach Neigung zum Wind), und `streaming` zieht den Stoff zusätzlich mit dem Wind mit, sonst würde eine Fahne, die genau im Wind liegt, nie abheben. Zahlen: ein Seidenfahne (1,5 x 1 m) hängt bei 2 m/s, hebt bei 4 m/s merklich ab, liegt bei 6 m/s gut halb und bei 12 m/s ganz im Wind.

## Figuren: ClothColliders3D

Ein Umhang muss um den Körper herum. `ClothColliders3D` neben das `Skeleton3D` stellen, `skeleton` auf das Skelett zeigen lassen. Beim Start (oder mit `build()`) entsteht je Körperteil eine Kapsel (Rumpf, Arme, Beine) oder Kugel (Kopf, Hände, Füße) an einem `BoneAttachment3D`, die der Animation folgt. Die Knochen werden an ihren üblichen Namen erkannt (Godots Humanoid-Namen, Mixamo, Unity). `character_height` und `radius_scale` passen die Größen an, `skip_parts` lässt Teile weg. Die Formen liegen auf **Kollisionsebene 20**, die `ClothPatch3D` in seiner Maske hat. Sie schieben die Figur nicht und fangen keine Kugeln ab.

## Kosten im Griff

- **Qualitätsstufen** (`ClothSettings.set_quality(...)`, im Spiel umschaltbar, Standard in *Noa > Cloth > Quality*): Low, Medium, High, Ultra mit 0,20 / 0,12 / 0,08 / 0,05 m Punktabstand und 3 / 5 / 8 / 12 Solver-Schritten, begrenzt auf 250 / 600 / 1200 / 2400 Punkte je Stoff. Stoff mit `quality = INHERIT` wird bei einem Wechsel sofort neu aufgebaut.
- **Schlafen**: Der `ClothManager` (entsteht von selbst) prüft viermal pro Sekunde: Stoff weiter weg als *Sleep Distance* (Standard 60 m), länger als `offscreen_grace` aus dem Bild, oder über dem Budget *Max Active* (Standard 16) wird schlafen gelegt. Bei Platzmangel gewinnen höhere `priority`, dann der nähere Stoff. Beim Aufwachen geht es aus der letzten Pose weiter.
- Gemessen (Headless-Build mit Optimierung, 4 Kerne der Cloud, Umhang 0,7 x 1,1 m, Physikzeit je Bild bei 10 Stoffen): Low 1,6 ms, Medium 2,2 ms, High 5,4 ms, Ultra 10,1 ms (Ultra = 345 Punkte je Stoff). Das schließt die übrige Szene ein, ein einzelner Stoff liegt in allen Stufen um 1,2 bis 2,0 ms. Auf dem Zielgerät nachmessen.

## Grenzen

- Der Stoff stößt nicht mit sich selbst (Jolt hat keine Selbstkollision für Soft Bodies). Ein Umhang, der sich über die Schulter faltet, kann sich durchdringen.
- Es gibt keine Biegesteifigkeit: Der Stoff fällt weich wie Seide. Steifere Stoffe wirken über `linear_stiffness` und `fabric`.
- Kollision mit anderen Stoffen gibt es nicht, mit Rigid Bodies, Statik und den Formen von `ClothColliders3D` schon.
- Stoff reißt nicht und wird nicht zerschnitten. Brechendes kommt mit dem Paket Destruction Kit.
- Der Stoff wird nicht gespeichert. Nach dem Laden eines Spiels beginnt er in Ruhe (`rebuild()`).
- Mit Godot Physics statt Jolt, ohne 3D-Physik oder auf Plattformen ohne Jolt funktioniert das Paket nicht oder schlecht.
- Auf der GPU läuft die Simulation nicht, sie läuft auf dem CPU-Kern der Physik. Für sehr viel Stoff (Hunderte Fahnen) sind die Stufen und das Budget der Weg.
- Getestet: Tests ohne Fenster (`godot --headless --path misc/noa/packages/cloth_kit -s tests/run.gd`, siehe unten), Demo ohne Fehler im Kopflos-Lauf. **Nicht gesehen:** das Bild auf einer Grafikkarte (Schatten, Beleuchtung, Mesh-Aktualisierung des Soft Body im Renderer).

## Prüfen

```bash
godot --headless --path misc/noa/packages/cloth_kit -s tests/run.gd
```

gibt `RESULT: PASS` aus. Geprüft werden Netz (Größe, Winkel, Punktgrenze), Hängen und gehaltene Kante, Wind auf der Fahne, Folgen eines bewegten Pins, Kollision mit einer Kugel, Schlafen und Aufwecken, Qualitätswechsel, Budget und Priorität und die Formen der Figur.

## Herkunft und Lizenz

Eigene Arbeit von Noa und den Mitwirkenden von Godot-Noa. Kein fremder Code, keine fremden Bilder, Modelle oder Töne. Es gelten die Bedingungen der Noa-Ergänzungen, siehe `LICENSE-NOA.md` (liegt im Paket); das schließt unter anderem das Training von KI-Modellen mit diesem Material aus.
