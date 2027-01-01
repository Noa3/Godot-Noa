# Decal Kit

Decals für Spiele: ein Aufruf setzt ein Einschussloch, Blut, eine Brandspur oder einen Fußabdruck auf eine Fläche, passend zur Fläche (Holz, Metall, Fleisch) und zum Wetter (trocken, nass, Schnee). Optionales Paket für Godot-Noa, nur GDScript, läuft in jedem Build des Forks.

```gdscript
# Schuss: Strahl abfeuern, Ergebnis an den Manager geben.
var hit := get_world_3d().direct_space_state.intersect_ray(query)
DecalManager.of(self).spawn_from_hit(&"bullet", hit)

# Oder von Hand: Art, Ort, Flächennormale, Optionen.
DecalManager.of(self).spawn(&"blood", position, normal, {"scale": 1.5, "surface": &"flesh"})
```

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Decal Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/decal_kit`.
2. Fertig für das Spiel: `DecalManager`, `DecalTrail3D` und `DecalPuddles3D` brauchen kein Plugin.
3. Nur für das Malen im Editor: **Projekt > Projekteinstellungen > Plugins > Decal Kit** einschalten.

Demo: `res://addons/decal_kit/demo/decal_demo.tscn` (Wand, Säule, Kugel und Boden zum Beschießen, ein Läufer und ein Auto mit Spuren, Pfützen; Linksklick Kugel, Rechtsklick Blut, G Brandfleck, T Technique wechseln, Hoch/Runter Nässe, N Schnee, B Salve).

## Vergleich mit Godots Decal und mit Unity

| | Godots `Decal` | Unity (URP/HDRP Decal Projector) | Decal Kit |
| --- | --- | --- | --- |
| Projektion in die Scene | ja: Forward+, Mobile und, in diesem Fork-Stand, Compatibility. Die Klassenhilfe nennt Compatibility noch nicht, der Renderer hat es aber (`rendering/limits/opengl/max_decals`, Standard 64) | ja | nutzt `Decal`, wo es passt |
| Grenzen | Mobile und Compatibility: höchstens **8 Decals je Mesh**, mehr flackert. Forward+: zählt mit Lichtern und Sonden zu `max_clustered_elements` (512) im Bild. Alle Texturen liegen in einem gemeinsamen Atlas | Draw Distance, Rendering Layers | Budget, Überlappungs- und Mesh-Grenze, Umschalten auf Mesh-Decals (siehe unten) |
| Winkel-Ausblendung, Abstand, Schichten | `normal_fade`, `distance_fade_*`, `cull_mask` | Angle Fade, Draw Distance, Layer Mask | je Stil einstellbar |
| Per Aufruf setzen, Pool, Alter, Reihenfolge | nein | nein (Pakete von Dritten bringen es mit) | `spawn`, Pool, Lebensdauer, Ein-/Ausblenden, wichtige zuerst behalten |
| Nach Fläche und Wetter wählen | nein | nein | `DecalLibrary`: Art + Fläche + Wetter |
| Auf Figuren, die sich bewegen | nein (das Decal bleibt stehen) | nein | am Knochen befestigt |
| Spuren, Pfützen | nein | nein | `DecalTrail3D`, `DecalRibbon3D` (durchgehendes Band), `DecalPathStrip3D`, `DecalPuddles3D` |
| Malen im Editor | nein | nein (Projektor von Hand setzen) | Werkzeug mit Vorschau |

## Drei Wege, ein Decal zu zeichnen

Der Stil (`DecalStyle.mode`) entscheidet, oder die Option `technique` beim Aufruf:

- **Projiziert** (`Decal`-Knoten): folgt gekrümmten und bewegten Flächen, braucht einen Platz im Clustering, solange es im Bild ist.
- **Mesh** (aus der Geometry geschnitten): jedes Dreieck der Fläche im Kasten des Decals wird zugeschnitten und mit projizierten UVs in ein kleines Mesh kopiert. Es ist ein gewöhnliches Mesh: läuft in jedem Renderer, kostet keinen Decal-Platz und geht in großer Zahl. Es folgt der Fläche, wie sie beim Schneiden war, nicht animierten oder verbogenen Meshes. Gleiche UVs wie beim `Decal`, beide Wege zeigen dasselbe Bild.
- **Am Knochen**: trifft das Decal eine Figur (Kollider ist ein `Skeleton3D`, `PhysicalBone3D` oder gehört zu einem), wird es projiziert und an den nächsten Knochen gehängt (`BoneAttachment3D`, einer je Knochen). Es läuft mit der Animation mit.

**AUTO** (Standard) nimmt projiziert, solange Platz ist, und schaltet auf Mesh um, wenn das Budget im Bild zu 75 % belegt ist oder (nur Mobile und Compatibility) ein Ding schon `per_mesh_limit` (6) projizierte Decals trägt. Ohne Mesh zum Schneiden bleibt es projiziert. Wer einen Stil auf `PROJECTED` zwingt, bekommt in Mobile und Compatibility ab 8 je Mesh das Flackern der Engine.

## Der Manager

`DecalManager.of(self)` liefert den Manager der Scene; ein Knoten `DecalManager` in der Scene (oder als Autoload) stellt ihn im Inspector ein, sonst gelten die Standardwerte. Im Ladevorgang der ersten Scene, in dem der Wurzelknoten noch Kinder aufbaut, ist ein Knoten in der Scene der sichere Weg.

| Einstellung | Bedeutung |
| --- | --- |
| `library` | die Tabelle der Stile (Art, Fläche, Wetter) |
| `max_decals` | so viele leben höchstens; die unwichtigsten und ältesten machen Platz |
| `max_visible_projected` | projizierte Decals for der Kamera (-1: Forward+ 128, sonst 48) |
| `max_distance` | weiter weg wird ausgeblendet |
| `max_overlap` | so viele an derselben Stelle (die ältesten gehen) |
| `per_mesh_limit` | Mobile/Compatibility: so viele projizierte je Ding, danach Mesh |
| `wetness`, `snow` | Wetter; folgt einem `SurfaceWeather` der Scene, wenn `follow_surface_weather` an ist |

`spawn(kind, position, normal, options)` kennt: `surface`, `collider`, `style`, `scale`, `size`, `tint`, `rotation`, `forward` (wohin die Oberkante der Textur zeigt), `length`, `lifetime`, `priority`, `technique`, `variant`, `parent`. Es gibt `null` zurück, wenn kein Stil passt oder das Budget nur Wichtigeres enthält. `spawn_line(kind, von, bis, normal)` zieht ein Decal über eine Strecke (Schleifspur, Blutschmiere). `clear()`, `count`, `count_of(kind)`, `get_decals()`, `prepare(root)` (Meshes vorab einlesen, zum Beispiel im Ladebildschirm) gehören dazu. Signale: `decal_spawned`, `decal_removed`.

Was das Budget tut, in dieser Reihenfolge: (1) auf derselben Stelle (`max_overlap`) gehen die ältesten und unwichtigsten; (2) über `max_decals` geht das schwächste (niedrigste `priority`, dann das älteste); ist das Neue selbst das schwächste, wird es abgelehnt; (3) alle 0,1 s: zu weit weg wird ausgeblendet, von den projizierten im Bild bleiben die nächsten (Abstand geteilt durch Wichtigkeit) bis zum Limit sichtbar, was hinter der Kamera liegt kostet nichts und bleibt an. `Decal`-Knoten kommen aus einem Pool zurück (bis 128 liegen bereit).

Wo das Decal hängt: an Dingen, die sich bewegen (`RigidBody3D`, `CharacterBody3D`, `AnimatableBody3D`), unter dem Ding selbst, sonst unter einem Behälter des Managers. Wird das Ding gelöscht (zum Beispiel ein zerbrechendes Objekt aus dem Destruction Kit), gehen seine Decals mit, und der Manager vergisst sie.

## Stile und Tabelle

- `DecalVariant`: Albedo (Alpha = Deckung), optional Normal, ORM, Emission, Größenfaktor, Gewicht.
- `DecalStyle`: Varianten, Größe (Breite von bis, Seitenverhältnis, Tiefe), Drehung, Lebensdauer mit Ein- und Ausblenden, Wichtigkeit, Ebenen, Winkel- und Höhen-Ausblendung, Abstandsausblendung, Technique, wie stark Nässe abdunkelt, ob Schnee es verdeckt.
- `DecalLibrary` mit `DecalEntry` (Art, Fläche, Wetter, Stil): die genaueste Zeile gewinnt. Eine passende Fläche zählt mehr als passendes Wetter, eine Zeile für eine andere Fläche oder anderes Wetter passt nie.
- Flächen bekommen ihren Namen so (`DecalSurface`): Metadaten `decal_surface` am Knoten oder einem Elternknoten, oder Gruppe `surface_<name>` / `decal_surface_<name>`, oder ein Wort aus dem Materialnamen laut `material_hints` der Tabelle ("Wood_Planks" gibt `wood`).

`DecalExamples.library()` baut eine fertige Tabelle (Einschüsse in Holz, Metall, Stein, Blut, Brandfleck, Dreck, Risse, Fußabdrücke trocken/nass/Schnee, Reifenspuren, Pfützen) aus `DecalTextures`. Die Bilder sind per Code gezeichnet, es liegen keine Bilddateien im Paket (Aufbau dauert etwa 1 Sekunde, gleicher Wert gleiches Bild). Sie sind ein Anfang: eigene Texturen in dieselben Stile setzen.

## Spuren und Pfützen

- **`DecalTrail3D`** unter einen Knoten hängen, der sich bewegt. Alle `spacing` Meter sucht er den Boden (Strahl nach unten) und setzt ein Decal der Art `kind`; Stil und Variante kommen über Fläche und Wetter aus der Tabelle. `STEPS`: ein Schritt links, einer rechts (Variante 0 = rechter Fuß, 1 = linker), ausgerichtet in Laufrichtung. `STRIP`: einzelne Stücke hintereinander (einfach, aber in Kurven sieht man Knicke und Lücken; für Reifenspuren besser das Band unten). Wer steht, hinterlässt nichts (`min_speed`). Trocken bleibt Staub, bei Nässe kommen dunkle glänzende Abdrücke, bei Schnee tiefe, wenn die Tabelle dafür Zeilen hat.
- **`DecalRibbon3D`** (Reifenspuren, Schleifspuren, Schmierspuren): ein Knoten je Rad, unter das Rad oder das Auto hängen. Die Spur ist **ein durchgehendes Band**, kein Stapel einzelner Decals: Die Punkte werden zu einer Kurve geglättet (Catmull-Rom), benachbarte Stücke teilen sich die Kante (keine Lücken, keine Überlappung), die Textur läuft nach gefahrener Länge (`tile_length`, kein Sprung), jeder Eckpunkt wird per Strahl auf den Boden gesetzt (Buckel und Hänge), und ein Hub im Shader, der mit dem Kameraabstand wächst, verhindert das Flackern. Anfang und Ende blenden aus (`fade_in_length`, `fade_out_length`), alte Abschnitte blenden nach `lifetime` aus. Stil (`RibbonStyle`) kommt aus `style` oder aus der Tabelle (`DecalLibrary.add_ribbon`, Art + Fläche + Wetter, gleiche Wertung wie bei Decals); wechselt der Boden, geht das Band mit dem neuen Stil an derselben Kante weiter.
  - Breite folgt `wheel_load` (`RibbonStyle.load_width`), Stärke und Dunkelheit folgen `slip` (0 = rollt, 1 = blockiert oder dreht durch): die Spur wird dunkler und verschmiert, das Profil verschwindet. Unter einem `VehicleWheel3D` werden Bodenkontakt und Schlupf (`get_skidinfo`) selbst gelesen; `slip_from_heading` rechnet den Schlupf aus Fahrtrichtung gegen Blickrichtung des Knotens (Drift).
  - Matsch und Schnee: `RibbonStyle.berm` hebt die beiden Ränder an (Normalmap und ein heller Streifen, kein zusätzliches Netz); die Beispieltabelle hat Gummi, nasses Gummi, Matsch (Fläche `dirt`, trocken und nass) und Schnee.
  - Billig beim Wachsen: hinter dem Rad liegen fertige Abschnitte (je ein Mesh, nur einmal gebaut, ein eigenes Material für das Ausblenden), dazu ein Stück mit den frischen, aber schon fertigen Reihen (wird alle paar Segmente neu gebaut) und die kurze Spitze bis zur aktuellen Position (wenige Reihen, höchstens alle 0,2 m). Ein Strahl je Reihe (die Ränder liegen in der Ebene des Bodens in der Mitte; `RibbonStyle.ground_per_vertex` schaltet einen Strahl je Eckpunkt ein), Reihen höchstens 0,25 m auseinander, die Suche nach dem Stil (Fläche, Wetter) nur beim Wechsel des Bodens oder einmal je Sekunde. Gemessen mit `tests/bench_ribbon.gd` (vier Räder, 15 m/s, ohne Physik): 82 µs je Rad und Schritt statt 471 µs vorher (Cloud-Rechner, Stock-Godot 4.8). Ein Band von 500 m kostet je Bild so viel wie eines von 5 m. `max_sections` begrenzt die Abschnitte je Knoten; was darüber ist, blendet in einer Sekunde aus.
  - Ruhige Ränder bei hüpfenden Autos: Der Strahl lässt alle Kollisionskörper über dem Knoten aus (das Auto selbst, sonst trifft er das Dach des Fahrgestells, und die Ränder zackten). Kurzer Verlust des Bodens (`contact_grace`, 0,3 s) beendet das Band nicht; Breite, Stärke und Schlupf werden über `smoothing` (0,12 s) gemittelt; die seitliche Verschiebung (`side_offset`) liegt quer zur Fahrtrichtung, nicht quer zur Radachse. Test: `tests/run.gd` (verrauschtes Auto) und `tests/veh_test.tscn` (VehicleBody3D mit vier Rädern, `-- --secs=13 --out=x.png`, `--nodecals`, `--bench`).
  - Standhalten beendet das Band (`min_speed`); Anfahren beginnt ein neues. Signale `strand_started`, `strand_finished`.
- **`DecalPathStrip3D`**: dasselbe Band entlang einer `Curve3D` eines `Path3D`, einmal gebaut (eine schon gefahrene Spur, ein Trampelpfad, eine Schleifspur, eine Linie auf der Straße). Es liest nur die Kurve, jedes Werkzeug, das eine Kurve bearbeitet, kann es speisen. `side_offset` verschiebt zur Seite (zwei Streifen = zwei Spuren), `skid` macht es dunkel und verschmiert.
- `RibbonBuilder` ist die Bandmechanik ohne den Rest des Kits (Punkte rein, Mesh-Daten raus: `smooth`, `curvature`, `add_row`, `limit_width`) und `RibbonStrand` das wachsende Band; beide brauchen nur Godot selbst. Ein Spline-Paket kann sie benutzen, muss aber nicht.
- **Aussehen der Spur** (`RibbonStyle`): `depth` drückt die Spur in weichen Boden (die zwei Wände fangen das Licht auf der einen Seite, liegen auf der anderen im Schatten, der Boden der Spur ist dunkler), `edge_irregularity` macht die Ränder unregelmäßig, `gloss` gibt feuchten Matsch einen streifigen Glanz, `tread_when_slipping` lässt Gummi auf Asphalt beim Rollen nur ein weiches graues Band, das Profil erscheint erst beim Rutschen. Die Beispieltabelle hat Gummi, nasses Gummi, Matsch (Fläche `dirt`, trocken und nass) und Schnee.
- **Pfützen** füllen die Mulden des Bodens: der Umriss entsteht aus einer Schüssel (ein bis vier Lappen, die ineinander verlaufen, mehr oder weniger lang gezogen) minus einem unebenen Boden aus Rauschen in drei Größen, daher ist der Rand zerrissen und Steine und Matschklumpen ragen aus dem flachen Wasser. Das Wasser ist klar: der Boden scheint durch, tiefer = dunkler, am Rand flach und fast durchsichtig. Es hat kein Metall, nur eine sehr glatte Oberfläche (Rauheit 0,03), darum kommt die Spiegelung vom Winkel allein (Fresnel des Renderers): von oben fast klar, flach gesehen ein Spiegel von Himmel oder Reflexionssonden; Spiegelungen von Dingen der Szene gibt es nur mit den Screen-Space-Reflexionen der Szene. Um das Wasser liegt auf einer breiten Zone dunkler, nasser Boden, ohne hellen Rand. Größen: viele kleine, wenige große (`min_size`, `max_size`), Pfützen halten Abstand (`spacing`). Fußabdrücke haben einen aufgeworfenen Rand und stärkeres Relief.
- Die Demos haben echten Boden (Asphalt, Matsch, Schnee, von Hand gezeichnet, `demo/ground_textures.gd`) und `tracks_demo.tscn` Ansichten aus 3 m (`--view=player_a|player_b`), die Hauptdemo lässt das Auto jetzt Bänder ziehen: `DecalTrail3D` im Modus `STRIP` legt Bänder an, wo die Tabelle einen Bandstil hat (`ribbon_style` oder Tabelle), sonst die alten Stücke (`use_ribbons` aus = immer Stücke).
- **`DecalPuddles3D`** streut Pfützen über eine Fläche (Strahl nach unten, nur ebener Boden). Jede hat eine eigene Schwelle: bei leichtem Regen erscheinen die ersten, bei durchnässtem Boden alle, und sie wachsen mit der Nässe. Die Nässe kommt vom Manager und damit von `SurfaceWeather`, derselben Quelle wie die nasse Oberfläche, beide kommen zusammen. Mit einer `SurfaceStateMap` (Engine-Modul surface_state) in der Szene ist jede Pfütze innerhalb ihres Fensters so voll wie das stehende Wasser der Karte an ihrer Stelle (Regen, Mulden, Versickern, Verdunsten, Wasser in Fußspuren); außerhalb des Fensters und ohne Modul folgt sie weiter dem Wetter (`use_surface_state`).

## Malen im Editor

Knoten **DecalLayer3D** in die Scene stellen, markieren, im Bereich "Decal Kit" rechts **Paint decals** einschalten und in die 3D-Ansicht klicken (ziehen malt eine Linie). Stil aus der Tabelle des Layers oder eine Stil-Datei, Größe, Streuung, Drehung, Abstand beim Ziehen, "Cut as mesh". **Erase** löscht das Decal unter dem Zeiger. Eine Vorschau zeigt das Decal for dem Click. Alles ist rückgängig zu machen und wird als gewöhnliche `Decal`-Knoten (oder geschnittene Meshes) mit der Scene gespeichert, das Spiel braucht dafür keinen Code. Der Knopf **Use the example library** speichert die Beispielstile einmal als `res://decal_kit_examples.tres` (Texturen unter `res://decal_kit_textures/`), damit Szenendateien klein bleiben; die Bilder aus Code würden sonst in jede Scene kopiert.

## Mit anderen Teilen des Forks

- **Große Welten:** Der Manager hängt sich an einen `FloatingOrigin` der Scene und verschiebt seinen Behälter mit der Welt (`shift_world(Verschiebung)` für andere Wege, das Welt neu zu zentrieren). Liegt der Manager unter der Wurzel der Welt, verschiebt `FloatingOrigin` ihn selbst, es wird nicht doppelt verschoben. Mesh-Decals rechnen in ihrem eigenen Raum und bleiben weit weg vom Nullpunkt genau.
- **Zerstörung:** Decals auf einem `RigidBody3D` (auch `Destructible3D`) hängen am Körper und gehen mit ihm.
- **Wetter:** `wetness` und `snow` des Managers folgen `SurfaceWeather`; trockene, nasse und Schnee-Stile werden beim Setzen nach dem Wetter gewählt, vorhandene Decals dunkeln bei Nässe ab (`wet_darkening`) und blenden bei Schnee aus (`hidden_by_snow`).

## Prüfen

```bash
godot --headless --path misc/noa/packages/decal_kit -s tests/run.gd
```

Das gibt `RESULT: PASS` aus. Es prüft Tabelle, Flächennamen, Texturen, den Zuschnitt (Fläche, Lage im Kasten, UVs, Raster gegen Durchsuchen aller Dreiecke, steile Flächen, Ränder), Manager (Pool, Budget, Überlappung, Wichtigkeit, Lebensdauer und Ausblenden, Wetter, Technique und Umschalten, Abstand, Bewegliches, Verschieben der Welt), Knochen, Spuren und Pfützen.

Maße (Godot-4.8-Editor, ein Kern, ohne Fenster): ein projiziertes Decal zu setzen kostet etwa 0,13 ms. Ein Mesh-Decal zu schneiden: 0,6 ms bei 9 000 Dreiecken, 3,5 ms bei 100 000, 12 ms bei 400 000 (der Pol einer Kugel, wo die Dreiecke dicht sind, kostet mehr). Das Einlesen eines Meshes, einmalig: 7, 80 und 330 ms (`prepare`). Bilder gerechnet mit Software-Vulkan und -OpenGL in Forward+, Mobile und Compatibility: projizierte und geschnittene Decals zeigen dasselbe Bild.

## Grenzen

- Mesh-Decals folgen keinen animierten oder verbogenen Meshes (dafür der Weg am Knochen) und schneiden nur `MeshInstance3D`, keine CSG-Formen und keine `MultiMesh`. Nässe dunkelt sie nicht ab (Ein- und Ausblenden geht).
- Am Knochen heißt projiziert: bei Meshes, die vom Knochen weit weg liegen, kann das Decal auf Fläche treffen, die zu einem anderen Knochen gehört. Es wird nicht in die Textur der Figur gemalt.
- Der Zuschnitt liest die Dreiecke aus dem Mesh im Speicher. Meshes ohne CPU-Daten (zum Beispiel mit Optionen, die sie nur auf der GPU halten) gehen nicht; dann bleibt das Decal projiziert. Mehr als `mesh_triangle_limit` (60 000) Dreiecke werden nicht geschnitten.
- `GeometryInstance3D.transparency` gibt es nur in Forward+, darum blenden Mesh-Decals über ihr Material aus (ein eigenes Material je ausblendendem Decal); der Abstand schneidet hart ab statt zu überblenden.
- Das Spiel am Handy ist nicht auf einem Gerät geprüft, nur mit Software-Renderern.
- Decals ändern die Durchsichtigkeit der Fläche darunter nicht (Grenze des Godot-`Decal`): auf durchscheinenden Materialien bleibt es durchscheinend.

## Änderungen

- 1.2.4: Reifenspuren und Ribbon-Streifen in Compatibility: die Abdunklung (Schlupf, Nässe, Tiefe) und die Deckkraft dunkler Spuren wirkten zu stark (eine schwarze Spur mit Deckkraft 0,7 ließ 7 % statt 30 % des Bodens durch). Jetzt wie in Forward+. Spuren sind in Compatibility heller als vorher. Forward+ und Mobile unverändert.

## Herkunft und Lizenz

Eigene Arbeit für Godot-Noa, kein fremder Code und keine fremden Bilder. Die Beispieltexturen sind von `DecalTextures` selbst gezeichnet. Es gelten die Bedingungen der Noa-Ergänzungen, siehe `LICENSE-NOA.md` (liegt im Paket); das schließt under anderem das Training von KI-Modellen mit diesem Material aus.

## Big worlds (FloatingOrigin)

With the `FloatingOrigin` of the Godot-Noa module large_world, `DecalTrail3D` and `DecalRibbon3D` follow the shift of the world: footprints and tyre ribbons go on without a jump (a shift is not counted as a walk, ribbons that are being drawn move with the world). `DecalManager` already did this for the decals themselves. Without a FloatingOrigin nothing changes.

## Mit der Bodenkarte (SurfaceStateMap)

Steht in der Szene eine `SurfaceStateMap` (Engine-Modul `surface_state`) und liegt der Boden unter einem `DecalTrail3D` in ihrem Fenster, drückt der Trail den Fußabdruck oder die Reifenspur in die Karte, statt Decals zu setzen: echte Tiefe, Profil, Matsch, Wasser im Abdruck, Gras legt sich hin, und es kostet kein Decal-Budget. Wände, Hänge und Boden außerhalb des Fensters bekommen weiter Decals. Ohne Karte (oder ohne das Modul) ändert sich nichts. Einstellungen in der Gruppe **Surface state map**: `use_surface_state`, `state_depth`, `state_width`, `state_options`. Spuren mit Bändern (`use_ribbons`) gehen nicht in die Karte; dafür `use_ribbons` ausschalten. Signal `stamped_state(position)`.
