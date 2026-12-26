# Bildqualität Richtung Fotorealismus: Was Unreal, Unity und Frostbite haben

Ziel: herausfinden, welche Grafik-Techniken die großen Engines in den letzten
Jahren eingeführt haben, was davon Godot (Stand dieses Forks, 4.9-dev) schon
kann, und was sich lohnt zu übernehmen. Quellen sind nur öffentliche
Dokumentation, Vorträge und Paper. Es wird kein Unreal- oder Unity-Code
angesehen oder kopiert, die Techniken werden aus den veröffentlichten Ideen neu
gebaut. Alles Neue ist abschaltbar und ändert bestehende Projekte nur, wenn der
Entwickler es einschaltet.

## Kurzfassung

- Godot hat im Kern schon viel von dem, was Unity HDRP und Frostbite Mitte der
  2010er hatten (PBR, Area Lights, Multi-Scatter, SDFGI, Volumetric Fog, SSR,
  SSAO, SSIL, TAA, Subsurface). Die großen Lücken sind **Schatten in der
  Ferne**, **Atmosphäre und Wolken**, **Material-Typen** (Stoff, Haar, Auge),
  **Wasser/Gelände** und **sehr detaillierte Geometrie** (BBMesh) und **echte
  globale Beleuchtung** (Path Tracing, später BBLight). Die beiden letzten laufen
  schon in eigenen Threads.
- „Distance Shadows“ meint bei Unreal die *Distance Field Shadows*: Sie
  übernehmen genau dort, wo die Cascaded Shadow Maps enden. In Godot endet der
  Sonnenschatten dagegen hart bei `directional_shadow_max_distance` (Standard
  100 m) und blendet aus. Dahinter gibt es keinen Schatten, auch nicht für
  Berge oder Hochhäuser.
- Der erste Baustein, **Fernschatten über das SDFGI-Distanzfeld**, ist in diesem
  PR gebaut (siehe unten).
- Ehrlich dazu: Fotorealismus entsteht zur Hälfte aus Inhalt (gescannte
  Materialien, viel Geometrie, gute Beleuchtungsarbeit), nicht nur aus
  Engine-Features. Nanite und Lumen sehen in den Unreal-Demos auch deshalb so
  gut aus, weil Quixel-Scans darunterliegen.

## Wie sich die drei Engines entwickelt haben

Nur die Schritte, die das Bild sichtbar verändert haben. Mit „(geprüft)“ ist
gekennzeichnet, was ich in der öffentlichen Doku nachgelesen habe, der Rest
stammt aus meinem Wissen über die Vorträge und Release-Notes.

**Unreal Engine**
- UE4 (ab 2014): physikalisch basiertes Shading, Reflection Captures,
  Volumetric Fog (um 4.16), später Sky Atmosphere (4.26, Hillaire).
- **Distance Field Shadows** und Distance-Field-AO (UE4): Aus Meshes werden
  Distanzfelder erzeugt, darüber werden weiche Schatten und AO gestrahlt.
  Direktionale Lichter nutzen sie *ab dem Ende der Cascaded Shadow Maps*, damit
  ferne Objekte nicht ohne Schatten bleiben (geprüft, Epic-Doku
  [Using Distance Field Shadows](https://dev.epicgames.com/documentation/unreal-engine/using-distance-field-shadows-in-unreal-engine)).
- UE5 (ab 2022): **Nanite** (virtualisierte Geometrie, bei uns BBMesh),
  **Lumen** (dynamische GI und Reflexionen, bei uns BBLight, später),
  **Virtual Shadow Maps** (sehr hochauflösende Schatten über virtuelle Texturen,
  [Doku](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine?lang=en-US)),
  danach Substrate (neues Materialsystem) und MegaLights (viele schattenwerfende
  Lichter).

**Unity (HDRP)**
- ab 2018/2019: HDRP mit physikalischen Lichteinheiten, Contact Shadows, PCSS,
  Volumetric Fog, Subsurface Scattering.
- später: Volumetric Clouds und Cloud Layer, Water-System, Adaptive Probe
  Volumes (GI), Path Tracer, Linsenflecken, IES-Profile, Planar Reflections
  (geprüft, [HDRP-Featureliste](https://docs.unity3d.com/Packages/com.unity.render-pipelines.high-definition@17.3/manual/HDRP-Features.html)).
- Materialtypen: Lit, Layered Lit, StackLit, Hair, Fabric, Eye, Terrain Lit,
  dazu Iridescence und Anisotropie (geprüft, gleiche Seite).
- Schatten-Feinschliff: Micro Shadows, **Shadow Map Caching** und gestaffelte
  Cascade-Updates (geprüft, gleiche Seite). Das spart Zeit und finanziert damit
  bessere Schatten.

**Frostbite (EA/DICE)**
- 2014: Umstieg auf PBR und physikalische Einheiten, Vortrag
  „Moving Frostbite to PBR“ (Lagarde, de Rousiers).
- 2015: einheitliches Volumetric Rendering (Froxel-Fog; Godot hat das heute
  im Kern auch). Fotogrammetrie-Pipeline (Star Wars Battlefront).
- 2016: physikalischer Himmel mit Atmosphäre und Wolken
  ([EA-Seite](https://www.ea.com/news/physically-based-sky-atmosphere-and-cloud-rendering),
  [Folien](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/s2016_pbs_frostbite_sky_clouds.pdf)).
- 2020: Hillaires „Scalable and Production Ready Sky and Atmosphere“
  ([Paper](https://diglib.eg.org/handle/10.1111/cgf14050)), danach auch in
  Unreal.
- Stochastic Screen-Space Reflections (Stachowiak, 2015) sind der Vorläufer
  der SSR in vielen Engines, auch Godots.

## Was Godot (dieser Fork, 4.9-dev) schon hat und was fehlt

Geprüft am Quellcode und an den Doku-Dateien dieses Repositories, nicht aus dem
Gedächtnis.

| Bereich | Schon da | Fehlt |
|---|---|---|
| Schatten | 1 bis 4 Cascades, PCF und PCSS-ähnliche Weichheit (`light_angular_distance`), Contact Shadows (Bildschirmraum, **nur direktionale Lichter**), Schatten-Atlas für Omni/Spot | **Schatten hinter `directional_shadow_max_distance`**, Contact Shadows für Punkt/Spot, Shadow-Caching für statische Lichter, Virtual Shadow Maps |
| Beleuchtung | Flächenlichter (LTC), SDFGI, VoxelGI, LightmapGI, Reflection Probes, Multi-Scatter, Spekular-Okklusion, Bent Normals, Multi-Bounce-AO, SSAO, SSIL, SSR | echte dynamische GI/Reflexionen (Path Tracing und BBLight in Arbeit), IES-Profile, animierte Light Functions, Planar Reflections |
| Himmel/Atmosphäre | `PhysicalSkyMaterial` (Rayleigh/Mie), Volumetric Fog, FogVolume, einfache „Aerial Perspective“ im Nebel | Mehrfachstreuung mit LUTs, Atmosphäre auf Geometrie, Volumetric Clouds und Wolkenschatten |
| Materialien | Clearcoat, Anisotropie, Rim, Backlight, Subsurface (Bildschirmraum), Refraktion, Height Mapping | Sheen (Stoff), Iridescence/Thin Film, Haar-, Augen-, Haut-Shader, Layered Materials |
| Kamera/Post | Glow, Auto-Exposure, DoF (Bokeh), AgX/ACES/Filmic, physikalische Kamera, TAA, FSR2, SMAA, Compositor-Effekte | Motion Blur, Linsenfehler (Vignette, Chromatic Aberration, Film Grain, Flare, Dirt), lokale Belichtung, Histogramm-Belichtung |
| Welt | Decals, GridMap, Terrain nur per Addon | Wasser, Gelände mit Layer-Blending, Vegetation-Werkzeuge (Wind, Impostor) |
| Geometrie | Mesh-LOD, BBMesh (Cluster-LOD, Modul an, automatische Nutzung noch aus bis zum GPU-Test) | Nanite-artige Streaming-Geometrie in voller Ausbaustufe |

## Rangliste nach sichtbarem Gewinn, Kosten und Aufwand

Gewinn: ★ klein bis ★★★★★ sehr groß. Kosten sind die GPU-Zeit pro Bild.
„Schwache Karte“ heißt: Das Feature läuft auch auf iGPU und Handy, wenn nötig in
einer niedrigen Stufe.

| # | Baustein | Vorbild | Gewinn | GPU-Kosten | Aufwand | Schwache Karten | Stand/Bemerkung |
|---|---|---|---|---|---|---|---|
| 1 | **Fernschatten über das SDFGI-Distanzfeld** | Unreal Distance Field Shadows | ★★★ in offenen Welten | niedrig, nur für Pixel hinter der Schattenentfernung | klein (dieser PR) | nein, Forward+ und SDFGI nötig | **in diesem PR** |
| 2 | **Atmosphäre mit Mehrfachstreuung** (LUT-Himmel, Aerial Perspective auf Geometrie, Tageszeit, Sonnenscheibe) | Frostbite 2016/2020, Unreal Sky Atmosphere | ★★★★ draußen | sehr niedrig (kleine LUTs) | mittel | **ja**, auch Mobile-Renderer möglich | nächster Kandidat |
| 3 | **Material-Typen**: Sheen (Stoff), Iridescence, später Haar/Auge/Haut | Unity HDRP, Filament | ★★★ bei Figuren und Stoff | niedrig | mittel | ja | gut aufteilbar, ein Typ je PR |
| 4 | **Kamera-/Linsenlook**: Motion Blur (Velocity-Buffer gibt es schon), Vignette, Chromatic Aberration, Film Grain, Flare, lokale Belichtung | alle drei | ★★★ für „Foto/Film“-Eindruck | niedrig | klein bis mittel | ja | gehört in den Thread „Postprocessing und Effekte“, nur übergeben |
| 5 | **Volumetric Clouds** und Wolkenschatten | Frostbite 2016, HDRP, Unreal | ★★★★ draußen | mittel bis hoch (Ray-Marching, halbe Auflösung, temporal) | mittel bis groß | nur als flache Cloud Layer | nach Atmosphäre |
| 6 | **Contact Shadows für Punkt- und Spotlichter**, Kapsel-Schatten für Figuren | HDRP, Unreal | ★★ | niedrig bis mittel | mittel | teils | |
| 7 | **Shadow Map Caching** und gestaffelte Cascade-Updates | HDRP | ★ direkt, aber spart Zeit für höhere Auflösung | spart Zeit | mittel | ja, hilft gerade dort | |
| 8 | **Mesh-Distanzfelder** (globales SDF aus Meshes beim Import, auch für AO und Reflexionen) | Unreal | ★★★★ als Grundlage für BBLight | mittel | groß | nein | Brücke zu BBLight, Fernschatten werden damit unabhängig von SDFGI |
| 9 | **Wasser** (Wellen, Schaum, Unterwasser, Caustics) | HDRP, Unreal Water | ★★★★ in Outdoor-Szenen | mittel | groß | in einfacher Form | eigenes Modul |
| 10 | **Gelände und Vegetation** (Layer-Blending, Wind, Impostors) | HDRP Terrain, Unreal Landscape | ★★★★ in Outdoor-Szenen | mittel | sehr groß | ja | eigenes Modul, danach |
| 11 | **Planar Reflections** | HDRP | ★★ für Spiegel/Boden | mittel | mittel | begrenzt | |
| 12 | **IES-Profile, animierte Light Functions** | HDRP, Unreal | ★★ in Architekturszenen | sehr niedrig | klein | ja | |
| 13 | **Virtual Shadow Maps** | Unreal 5 | ★★★★ (scharfe Schatten überall) | hoch | sehr groß | nein | passt erst, wenn BBMesh läuft |
| 14 | **Hardware-Raytracing** für Schatten, AO, Reflexionen | alle | ★★★★★ | hoch | im Path-Tracing-Thread | nur RTX/RDNA2+ | Thread Path Tracing |
| 15 | **Tonemapper-Ergänzungen** (ACES 2, Khronos Neutral) | HDRP, Unreal | ★ | null | klein | ja | |

Reihenfolge der Umsetzung: 1 (fertig) → 2 → 3 → 5, parallel 4 über den
Postprocessing-Thread. Danach 8 und 6/7 zusammen mit BBLight.

## Baustein 1: Fernschatten über das SDFGI-Distanzfeld

Godot baut für SDFGI schon ein Distanzfeld der Szene (128³ Zellen je Cascade).
Die Fernschatten benutzen dieses Feld, statt ein zweites zu erzeugen.

**So funktioniert es:** Für jeden Pixel hinter der Entfernung, an der die
Schattenkarte ausblendet, läuft ein Strahl zur Sonne (Sphere Tracing, höchstens
40 Schritte). In jedem Schritt wird die Entfernung zum nächsten Objekt aus dem
Distanzfeld der feinsten passenden Cascade gelesen. Trifft der Strahl ein
Objekt, ist der Pixel im Schatten. Streift er eins, ergibt das Verhältnis
„Abstand zum Objekt zu zurückgelegter Strecke“ einen weichen Rand
(Halbschatten). Der Schatten blendet über genau den Bereich ein, in dem die
Schattenkarte ausblendet, es gibt also keinen Sprung.

**Einschalten:** Projekteinstellung
`rendering/lights_and_shadows/sdf_far_shadows/enabled` (Standard: aus, bestehende
Projekte sehen unverändert aus). Dazu müssen in der `Environment` SDFGI an sein.
Zusätzlich: `max_distance` (Standard 1000 m) und `softness` (Mindestgröße der
Sonne in Grad, Standard 2).

**Wichtig für gutes Ergebnis:**
- `directional_shadow_max_distance` der Sonne kleiner stellen (z. B. 60 bis
  100 m), damit die Schattenkarten die Auflösung auf den Nahbereich
  konzentrieren.
- SDFGI muss die Ferne abdecken: Der Standard (4 Cascades, kleinste Zelle 0,2 m)
  reicht nur etwa 200 m weit. Für Berge und Hochhäuser mehr Cascades (6 bis 7)
  und eine größere kleinste Zelle (z. B. 0,5 m) einstellen.
- Es schatten nur Objekte, die SDFGI sieht (statische große Geometrie). Das Feld
  ist grob (Zellen bis zu mehreren Metern in der Ferne), die Schatten sind darum
  weich und ungenau im Detail. Das ist bei Unreal ebenso und gewollt.

**Grenzen (ehrlich):**
- Nur Forward+ und nur bei SDFGI. Auf Mobile, Compatibility und ohne SDFGI
  passiert nichts. Das ist keine Lösung für schwache Karten; für die sind
  Baustein 2 und 7 besser.
- Nur direktionale Lichter.
- Nicht in Volumetric Fog und nicht für Objekte, die SDFGI nicht sieht.
- Die Bindung der Distanzfeld-Texturen im Szenen-Shader ist neu (8 Texturen);
  bei ausgeschalteter Einstellung wird nichts davon gelesen.

**Überarbeitung nach dem PC-Test (RTX 3080):**
- *Rechteckiger Rand, wo das Feld endet:* Der Strahl startet nicht mehr nahe am
  Feldrand (2 Zellen Abstand nötig), und im äußersten Cascade blendet der
  Schatten über 20 % der Feldbreite sanft aus. Der dunklere Innenbereich ist
  weg, der Übergang ist weich.
- *Türme beschatten sich selbst, Schatten beginnt neben dem Fuß:* Der Strahl
  startet nur noch eine Dreiviertel-Zelle entlang der Normale über der Fläche
  (vorher 1,5 Zellen entlang Licht und Normale), und das Feld zählt dort nicht
  als Hindernis, wo es nur die Fläche des Pixels selbst beschreibt (Ebene
  senkrecht zur Normale). Pixel, die der Sonne abgewandt sind, bekommen sofort
  „kein Fernschatten“. Der Schatten setzt jetzt direkt am Fuß an. Die dunklen
  Flecken auf den Türmen sind echte Schatten anderer Türme (gleich in der
  Vergleichsaufnahme mit großer Schattenentfernung).
- *Dünne dunkle Linien am Horizont:* Sie kamen von einzelnen Abtastwerten des
  Feldes, die zu klein waren (Ausreißer von einer Zelle), nicht von Cascade-
  Rändern. Ein Strahl zählt jetzt nur dann als verdeckt, wenn zwei Abtastungen
  hintereinander klein sind. Rest: auf dem Software-Treiber etwa ein schwacher
  Pixel (87 % Helligkeit) an einer Stelle; auf der GPU nicht beurteilbar.
- *Die zwei kleinsten Türme werfen kaum Schatten:* Das ist die Auflösung des
  Feldes. In der Ansicht von oben (Kamera 420 m hoch) liegt der Boden in den
  gröbsten Cascades mit 8 bis 16 m Zellen, ein Turm von wenigen Metern
  Kantenlänge ist dort kleiner als eine Zelle. Bodennah (feine Cascades) werfen
  dieselben Türme Schatten. Abhilfe: kleinere kleinste Zelle, mehr Cascades
  oder später Mesh-Distanzfelder (Nr. 8).

**Kosten:** Gemessen auf Noas RTX 3080 (960x540, 6 Cascades, Testszene) vor der
Überarbeitung: 1,47 ms aus, 4,02 ms an, also etwa +2,5 ms. Die überarbeitete
Fassung ist nicht neu gemessen (die Cloud-VM hat keinen echten Grafikchip, die
Zeiten dort schwanken um Faktor 2 und sind unbrauchbar). Der Strahl läuft nur für
Pixel hinter der Schattenentfernung und nur für Pixel, die der Sonne zugewandt
sind. Eine Variante mit weniger Schritten (28 statt 40, größere Schrittweite)
wurde ausprobiert und verworfen: Sie bringt die Linien am Horizont zurück.
Mögliche spätere Einsparungen: Berechnung in halber Auflösung mit
tiefenbewusstem Hochskalieren (größerer Umbau), oder weniger Schritte, wenn die
Kamera nah am Boden ist.

**Dateien:** `servers/rendering/renderer_rd/shaders/forward_clustered/`
(`scene_forward_clustered_inc.glsl`: Funktion `sdfgi_far_shadow`;
`scene_forward_clustered.glsl`: Einbindung nach dem Cascade-Ausblenden),
`render_forward_clustered.cpp/.h` (Flag, Parameter, Textur-Bindung 39),
`rendering_server.cpp` (Projekteinstellungen), Testprojekt
`tests/sdf_far_shadows`.

## Test (Stand 2026-12-25)

Gebaut und gelaufen in der Cloud-VM mit Software-Vulkan (lavapipe, kein echter
Grafikchip). Testprojekt: `tests/sdf_far_shadows` (flache Ebene 4 km groß,
fünf Türme in 120 bis 450 m Entfernung, Sonne mit 40 m Schattenentfernung,
SDFGI mit 6 Cascades und 0,5 m kleinster Zelle).

```
cd tests/sdf_far_shadows
godot --rendering-driver vulkan --rendering-method forward_plus -- --far=on --out=an.png
godot --rendering-driver vulkan --rendering-method forward_plus -- --far=off --out=aus.png
```

Weitere Argumente: `--cam=high` (Blick von oben), `--softness=<Grad>`,
`--nosdfgi`, `--frames=<n>`. (Mit einem Template-Build braucht der Aufruf
`disable_path_overrides=no`, im Editor-Build reicht `--path`.)

Ergebnis:
- Die Shader übersetzen auf lavapipe ohne Fehler, alle Varianten.
- **An:** Die Türme werfen ihre Schatten weit über die 40 m hinaus, auch auf
  andere Türme. **Aus:** dahinter kein Schatten, wie bisher. Vergleichsbilder:
  `/mnt/project-files/fernschatten/`.
- Mit SDFGI aus ändert die Einstellung das Bild nicht (Pixel für Pixel gleich).
- **Kantenqualität ist noch mäßig:** In der Ferne sind die SDFGI-Zellen 8 bis
  16 m groß (6 Cascades, kleinste Zelle 0,5 m), die Schattenkanten zeigen daher
  Stufen und sind weich. Die Kantenbreite ist auf mindestens zwei Zellen
  gesetzt. Feineres Ergebnis: kleinere kleinste Zelle oder Mesh-Distanzfelder
  (Rangliste Nr. 8).
- Nicht getestet: echte GPU (RTX 5090, RTX 3080, iGPU), Messung der Bildzeit,
  Mehrfachansicht (VR), Zusammenspiel mit Lightmaps (der Schatten greift dort
  nur im Standard- und im Overlay-Modus).
