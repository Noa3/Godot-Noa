# Renderer: Durchsicht und Verbesserungsvorschläge

Stand: 4.9-dev, Master vom 2026-12-26. Gelesen wurde der Code von Forward+, Mobile und Compatibility (Culling bis 2D), dazu
öffentliche Quellen zu Unity, Unreal und Godot-Upstream. Gemessen wurde mit einem Testprojekt (`tests/renderer_budget`).

Bildqualität (Materialien, Schatten, Reflexionen) gehört nicht hierher, sondern in den Thread "Materialien, Schatten und
Reflexionen verbessern". Hier geht es um Aufbau, Geschwindigkeit, den Frame im Ganzen und die Unterschiede der Renderer.

## Kurzfassung

- **Nicht neu schreiben.** Godot hat zwei Familien: Forward+ und Mobile teilen sich eine Basis (`RendererSceneRenderRD`, Effekte,
  Umgebung, Speicher), Compatibility (OpenGL) ist eine eigene Implementierung. Ein Umbau würde Godots Updates kaum noch zulassen,
  und der Path Tracer sitzt schon in denselben Dateien wie Forward+.
- **Größter gemessener Unterschied:** Forward+ fasst gleiche Objekte zu einem Zeichenaufruf zusammen, Mobile und Compatibility
  nicht. Bei 2000 Objekten mit 4 Meshes und 8 Materialien sind es 25 Aufrufe in Forward+ und je etwa 1350 in Mobile und Compatibility
  (Schattenpass: 92 gegen etwa 1600). Mobile ist damit repariert (siehe "Erster Schritt"), Compatibility ist die nächste Lücke.
- **Verstreute Renderer-Unterschiede:** Welche Funktion in welchem Renderer geht, steht nur in rund 40 einzelnen Warntexten im Code
  (`WARN_PRINT_ONCE_ED("... only available when using the Forward+ renderer")`). Eine zentrale Tabelle fehlt.
- **Doppelter Code:** Forward+ und Mobile haben 29 gleich benannte Funktionen mit je mehr als 12 Zeilen, im Schnitt zu 62 % gleich
  (rund 3000 Zeilen). Zusammenlegen würde jedes Upstream-Update erschweren, deshalb nur beobachten (Option I).
- **Frame-Zeit:** Die Cloud hat nur Software-Vulkan. Die Zählwerte (Objekte, Zeichenaufrufe, Dreiecke) stimmen, GPU-Zeiten nicht.
  Für echte Zeiten gibt es ein fertiges Skript für Noas PC (unten).

## Aufbau heute

| Teil | Zeilen (ungefähr) | Geteilt von |
|---|---|---|
| Culling, Instanzverwaltung (`renderer_scene_cull.cpp`) | 4700 | alle drei Renderer |
| RD-Basis, Sky, Effekte, GI, Nebel (`renderer_rd/`, ohne die beiden Renderer) | 17 500 | Forward+ und Mobile |
| Forward+ (`forward_clustered/`, ohne Path Tracer) | 7 400 | nur Forward+ |
| Path Tracer (`render_raytracing*`, `*_pt`, `scene_shader_raytracing`) | 10 000 | nur Forward+, Fork |
| Mobile (`forward_mobile/`) | 4 700 | nur Mobile |
| Compatibility (`drivers/gles3/`, mit Shadern) | 33 000 | nur Compatibility |
| 2D: `renderer_canvas_cull.cpp` geteilt, Zeichnen je einmal in RD (3400) und GLES3 (2900) | | |

Ein Frame (3D): `RendererViewport::draw_viewports` → `RendererSceneCull::render_camera` (Culling, Lichter und Probes zuordnen,
Schatten-Listen) → `_render_scene` des Renderers (Schatten, Tiefen-Vorpass oder nicht, GI, opaque, Himmel, transparent, Auflösen)
→ gemeinsame Nachbearbeitung (Tonemapper, Glow, DOF, Auflösungsskalierung) → Compositor.

### Doppelt geschriebenes (Forward+ gegen Mobile)

Vergleich gleich benannter Funktionen in `render_forward_clustered.cpp` und `render_forward_mobile.cpp` (Zeilenähnlichkeit):

| Funktion | Ähnlichkeit |
|---|---|
| `_setup_lightmaps`, `_render_shadow_pass`, `_update_dirty_geometry_pipelines`, `_geometry_instance_update` | 95 bis 97 % |
| `mesh_generate_pipelines`, `_render_uv2`, `_update_render_base_uniform_set`, `_render_shadow_append`, `_render_material` | 85 bis 89 % |
| `_geometry_instance_add_surface_with_material`, `_render_particle_collider_heightfield` | 84 bis 85 % |
| `_fill_instance_data`, `_render_list_template`, `_fill_render_list` | 68 bis 73 % |
| `_setup_render_pass_uniform_set`, `_render_scene`, `_pre_opaque_render`, `_mesh_compile_pipelines_for_surface` | 28 bis 51 % |

Im Shader teilen sich Forward+ und Mobile `scene_forward_lights_inc.glsl` (Licht, GGX) und die GI-Includes. Compatibility hat
`scene.glsl` mit eigener Kopie der Licht- und Materialformeln (11 gleich benannte Funktionen).

## Was welcher Renderer kann

Aus den Warn- und Fehlertexten im Code (`servers/rendering/storage`, `scene/`) und den Quelltexten; Forward+ = F+, Compatibility = Compat.

| Merkmal | F+ | Mobile | Compat |
|---|---|---|---|
| Lichter je Objekt | Cluster (512 Elemente je Ansicht) | 8 je Typ, auf der CPU zugeordnet | 8 je Objekt, 32 je Frame |
| Zusammenfassen gleicher Objekte | ja | **neu (PR), vorher nein** | nein |
| SSAO | ja | nein | ja |
| SSIL, SSR, Subsurface Scattering, Volumetric Fog, SDFGI | ja | nein | nein |
| VoxelGI | ja | ja | nein |
| LightmapGI, Reflection Probes, Decals | ja | ja | ja (Decals neu in 4.8) |
| DOF-Unschärfe | ja | ja | nein |
| Auto-Belichtung, TAA, FSR2, DLSS | ja | nein | nein |
| FSR1 | ja | nein (bilinear) | nein (bilinear) |
| MSAA, FXAA/SMAA | ja | ja | MSAA ja, SMAA nein |
| Partikel-Trails und Sub-Emitter | ja | ja | nein |
| Compositor-Effekte | ja | ja (ohne "post opaque") | nein |
| Texture Streaming (Fork-Modul) | ja | ja | nein |
| Path/Ray Tracing (Fork) | ja | nein | nein |
| Postprocessing-Modul (Fork) | ja | ja | nein (übersprungen mit Warnung) |
| Atmosphäre, Wetter, Materialschichten (Fork) | ja | ja | ja |

Ein Teil davon (Auto-Belichtung, FSR1, Sub-Emitter) kommt aus den Warntexten und wurde nicht auf einem Gerät gegengeprüft.

Auffällig: Der Renderer-Name wird an etwa 40 Stellen als Text verglichen (`get_current_rendering_method() == "mobile"`). Fällt
`RendererCompositorRD` auf Geräten mit weniger als 48 Texturen je Stufe von Forward+ auf Mobile zurück
(`renderer_compositor_rd.cpp`), bleibt der gespeicherte Name `forward_plus`. Alle diese Prüfungen (zum Beispiel "SSAO nur in
Forward+") bekommen dann die falsche Antwort.

## Der Frame Schritt für Schritt

### 1. Culling (`renderer_scene_cull.cpp`)
- Stand: Dynamischer BVH, Frustum-Test mit Arbeitsthreads (`_scene_cull_threaded`, ab `threaded_cull_minimum_instances`),
  optionaler CPU-Occlusion-Test (Embree, gebackene Occluder), Sichtbarkeitsbereiche, Mesh-LOD.
- Schwäche: Jede Schattenkaskade und jedes Schattenlicht schneidet die Szene erneut (`cull.shadows[...]`). Mobile und Compatibility
  ordnen jedem sichtbaren Objekt auf der CPU die nächsten Lichter zu (Heap in `_scene_cull`, Zeile 3150 bis 3250), und das jedes
  Mal, wenn sich ein Objekt bewegt (`FLAG_GEOM_LIGHTING_DIRTY`). Forward+ hat das nicht, es baut Cluster auf der GPU.
- Ideen: GPU-Occlusion (HZB) für Forward+ (groß), Zuordnung der Lichter nur bei Änderung weitergeben (Test unten, `lights_moving`).

### 2. Listen füllen und sortieren (`_fill_render_list`, `_fill_instance_data`)
- Stand: Ein Sortierschlüssel (Geometrie, Material, Shader, Priorität), danach Instanzdaten in einen Speicherpuffer (`SceneState::InstanceData`,
  alle Daten je Objekt wie Matrix, Lichtindizes, Lightmap-Offset). Forward+ zählt Folgen gleicher Elemente und zeichnet sie instanziert.
- Schwäche: Mobile tat das nicht (Kommentar im Code: "Mobile renderer does not merge draw calls"). Compat hat keinen Instanzpuffer,
  jede Matrix und jeder Lichtindex geht einzeln als Uniform (`version_set_uniform` je Zeichenaufruf in `_render_list_template`).
- Verbesserung: Mobile erledigt (PR). Compat: Instanz-Attribute (`glVertexAttribDivisor`) statt Uniform, siehe Option B.

### 3. Schatten
- Stand: Positionslichter benutzen einen Atlas und zeichnen nur neu, wenn sich etwas geändert hat (`shadow_dirty`). Direktionale
  Schatten zeichnen alle Kaskaden jeden Frame neu. Die Schattenpässe sind Tiefen-Pässe mit eigener Shader-Variante; in Forward+
  und Mobile gehen sie durch dieselbe Listenlogik wie das Bild.
- Schwäche: Weit entfernte Kaskaden ändern sich selten, werden aber jedes Mal gezeichnet. Das ist der größte Posten in
  Freiland-Szenen. In der Messung unten sind es bei 2000 Objekten 92 Schattenaufrufe in Forward+ gegen 1565 in Mobile (vorher).
- Idee: Ferne Kaskaden nur jeden zweiten oder vierten Frame aktualisieren (Option F), nur im gemeinsamen Culling-Teil.

### 4. Lichter
- Forward+: Cluster-Builder (`cluster_builder_rd.cpp`) auf der GPU, Lichter, Decals und Probes in einem Gitter.
- Mobile: Je Objekt bis zu 8 Omni, 8 Spot, 8 Probes/Decals, zugeordnet auf der CPU, und die Anzahl (keine, eins, mehrere) wählt die
  **Pipeline** (Spezialisierungskonstanten). Das ist der Grund, warum gleiche Objekte mit unterschiedlicher Lichtzahl nicht
  zusammenpassen, und warum in einer Szene mit vielen Lichtern weniger zusammengefasst wird (Test: `lights`).
- Compat: Je Objekt Lichtindizes als Uniform, harte Grenzen aus den Projekteinstellungen (`max_lights_per_object`, `max_renderable_lights`).

### 5. Materialien und Pipelines
- Stand: Ubershader-Pfad und asynchrone Pipeline-Kompilierung (`pipeline_hash_map_rd.h`), Shader-Cache auf der Platte,
  Shader-Baker im Export. Pro Szenen-Shader gibt es in Forward+ 10 Versionen (+ Path-Tracing-Capture), in Mobile 9.
- Schwäche: Erste Frames mit neuen Materialien laufen über den Ubershader (langsamer, Pop-in beim Wechsel). Das gehört zu
  "Shader beim Spielstart vorwärmen" und wird dort gelöst.

### 6. Transparenz
- Stand: Sortierung nach Tiefe und Priorität (`sort_by_reverse_depth_and_priority`), Forward+ hat zusätzlich eine OIT-Variante
  (`oit_resolve.glsl`). Mobile mischt den transparenten Pass in den Subpass, solange kein Screen-/Tiefenzugriff nötig ist.
- Schwäche: Keine, die sich über Renderer-Aufbau lösen ließe. Zusammenfassen gilt auch hier (die Reihenfolge innerhalb einer
  Gruppe bleibt die Sortierung).

### 7. Reflexionen und GI
- Reflection Probes: gemeinsame Logik in `light_storage`, Aktualisierung "einmal" oder "immer" je Probe.
- GI: SDFGI nur Forward+, VoxelGI Forward+ und Mobile, LightmapGI alle drei. Alle Teile liegen in `environment/gi.cpp`, getrennt vom
  Renderer-Code; das ist gut und sollte so bleiben (BBLight und Path Tracing sollten sich daran halten).

### 8. Nachbearbeitung
- Stand: Eine Funktion `_render_buffers_post_process_and_tonemap` für Forward+ und Mobile, Compat hat eigene Effekte
  (`drivers/gles3/effects`, 1050 Zeilen, nur Glow, Tonemapping, Kopieren). Mobile kann Tonemapping als Subpass erledigen, solange
  kein Glow, DOF oder Skalierung aktiv ist.
- Folge für den Fork: Neue Effekte (Postprocessing-Modul, lokale Belichtung) laufen über den Compositor und damit in Forward+ und
  Mobile, nicht in Compat. Das ist in `POSTPROCESSING.md` so dokumentiert.

### 9. 2D
- Stand: `renderer_canvas_cull.cpp` ist geteilt. Zeichnen: `renderer_canvas_render_rd.cpp` (Batching, `_render_batch`) und
  `rasterizer_canvas_gles3.cpp` (zweite Implementierung). Beide begrenzen Lichter je Objekt auf 15 (`MAX_LIGHTS_PER_ITEM`) und
  insgesamt auf 256 je Zeichnung.
- Schwäche: 2D-Lichtschatten werden jeden Frame neu gezeichnet (`light_update_shadow`), auch wenn sich nichts bewegt hat.
- Idee: Schatten eines 2D-Lichts nur neu zeichnen, wenn Occluder oder Licht sich geändert haben. Klein, aber nur sinnvoll mit vielen
  Lichtern; Messung steht aus.

### 10. Speicher
- Render-Puffer (`RenderSceneBuffersRD`) werden je Viewport angelegt und zwischen Effekten wiederverwendet. 4.8 brachte Texture Streaming
  für Forward+ und Mobile, Compatibility hat es nicht. Compat hält Texturen und Meshes immer komplett im Speicher.
- Mobile benutzt 32-Bit-Puffer wegen AFBC auf Mali (Kommentar `render_forward_mobile.cpp`).
- Nicht gemessen; der Fork hat dafür `RENDERING_INFO_VIDEO_MEM_USED`. Ein Eintrag im Messskript ist eine kleine Ergänzung.

## Messung

Testprojekt: `tests/renderer_budget`. Eine synthetische Szene (Boden, Sonne mit 4 Kaskaden, je nach Szenario Meshes, Lichter,
Transparenz, MultiMesh) und eine Ausgabezeile mit Zeit, Objekten, Zeichenaufrufen und Dreiecken.
Alle Renderer und Szenarien in einer Tabelle:

```
tools/godot-noa/renderer_budget.sh <godot-binary> [forward_plus,mobile,gl_compatibility] [anzahl]
# Cloud mit Software-Vulkan:
xvfb-run -a env VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json BUDGET_ARGS="--frames=8 --warmup=8" \
    tools/godot-noa/renderer_budget.sh <binary> forward_plus,mobile,gl_compatibility 2000 --resolution 320x180
```

Auf Noas PC (echte GPU): ohne `--resolution` und mit Standard-Bildzahl (120 Frames nach 90 Aufwärmframes) laufen lassen, für die
RTX 5090, die RTX 3080 und die AMD-iGPU getrennt (`DRI_PRIME` oder `--gpu-index` wählt die Karte). Die Spalte `gpu_ms` ist dort
echt, `cpu_ms` ist der Zeitaufwand im Renderer auf der CPU, `wall_ms` die Gesamtzeit je Frame. `--scenario=mixed --out=a.png` und
dieselbe Zeile mit einer geänderten Einstellung liefert Bilder zum Vergleichen.

### Ergebnis in der Cloud (Software-Vulkan und Software-OpenGL, 320x180, 2000 Objekte)

Zählwerte; Zeiten sind hier nicht aussagekräftig. Sicht: Hauptpass / Schattenpass. "Mobile alt" ist der Stand vor dem PR.

| Szenario | F+ Aufrufe | Mobile alt | **Mobile neu** | Compat |
|---|---|---|---|---|
| 2000 Objekte, 4 Meshes, 8 Materialien | 25 / 92 | 1355 / 1565 | **25 / 92** | 1320 / 1592 |
| 2000 Objekte, ein Mesh | 2 / 8 | 1357 / 1622 | **2 / 8** | 1356 / 1624 |
| bewegte Objekte | 25 / 92 | 1349 / 1679 | **25 / 92** | 1331 / 1662 |
| transparent (2000) | 1178 / 4 | 1333 / 4 | **1245 / 4** | 1355 / 4 |
| MultiMesh 2000 | 2 / 8 | 2 / 8 | 2 / 8 | 2 / 8 |
| 50 Lichter, 500 Objekte | 25 / 71 | 497 / 564 | **174 / 143** | 499 / 560 |
| 8 Schattenlichter | 25 / 75 | 499 / 555 | **196 / 172** | 497 / 571 |

Lesehilfe: Die Dreiecks- und Objektzahlen sind in allen Spalten gleich (zum Beispiel 1,8 Millionen Dreiecke), nur die Zahl der
Aufrufe unterscheidet sich. Mit vielen Lichtern fasst Mobile weniger zusammen, weil die Lichtzahl die Pipeline wählt.

Nicht beantwortbar in der Cloud: wie viel Bildzeit das auf echter Hardware spart. Die Aufrufzahl ist aber genau die Größe, die auf
schwachen CPUs und im Browser teuer ist.

## Wie andere es lösen (öffentliche Quellen)

- **Unity** hatte drei Pipelines (Built-in, URP, HDRP). Die Strategie 2026: URP wird die Hauptpipeline, für HDRP kommen keine neuen
  Funktionen mehr, Built-in gilt ab 6.5 als veraltet; neue URP-Funktionen sollen Build-Größe und Laufzeit nicht belasten,
  wenn man sie nicht nutzt ([Unity: Render Pipelines strategy for 2026](https://unity.com/topics/render-pipelines-strategy-for-2026)).
  Der Weg dahin geht also gerade zu **einem** Renderer mit abschaltbaren Teilen, nicht zu mehreren gleichberechtigten.
- **Unreal** hat einen Haupt-Renderer mit Skalierungsstufen und einen eigenen Mobile-Pfad, in dem Auto-Instancing ausdrücklich eine
  Mobile-Funktion ist ([Using Mesh Auto-Instancing on Mobile Devices](https://dev.epicgames.com/documentation/unreal-engine/using-mesh-autoinstancing-on-mobile-devices-in-unreal-engine));
  Nanite löst das Zeichenaufruf-Problem für Geometrie auf der GPU.
- **Godot-Upstream**: Compatibility gilt als "feature complete", Parität zu Mobile kommt mit niedriger Priorität; Leistung ist die
  oberste Priorität ([Rendering priorities, September 2024](https://godotengine.org/article/rendering-priorities-september-2024/)).
  4.8 brachte Texture Streaming (F+ und Mobile), Decals für Compat und Mehrfach-Bounce-AO
  ([Dev snapshot 4.8 dev 4](https://godotengine.org/article/dev-snapshot-godot-4-8-dev-4/), [Godot 4.8 Meldung](https://linuxiac.com/godot-4-8-game-engine-released-with-texture-streaming-native-3d-trails/)).
  Zu GPU-getriebenem Rendern oder Bindless-Materialien gibt es in diesen Quellen keine Zusage. Der Fork hat dafür im Path Tracer
  schon einen `BindlessBlock` (`bindless_block.h`), der für Raster-Renderer nicht benutzt wird.

## Optionen

Aufwand in Arbeitstagen eines Threads (grob), Risiko = Gefahr für Bilder oder Merges mit Upstream.

| | Option | Nutzen | Aufwand | Risiko |
|---|---|---|---|---|
| A | Mobile fasst gleiche Objekte zusammen | hoch bei vielen gleichen Objekten (gemessen: 1355 → 25 Aufrufe) | **erledigt** | gering, Bild identisch getestet, abschaltbar |
| B | Compat: instanziertes Zeichnen mit Instanz-Attributen | hoch für Web und alte Hardware (dort sind Zeichenaufrufe der Engpass) | hoch (5 bis 10) | mittel, viele Pfade (Lichter, Lightmaps, Skelette) |
| C | Zentrale Merkmalstabelle je Renderer, Abfrage per Skript und im Editor | mittel: eine Wahrheit für Hinweise, Projekt-Prüfer und Qualitätsstufen | gering (2 bis 3) | gering, wenn die alten Stellen unberührt bleiben |
| D | Falschen Renderer-Namen nach Rückfall in `RendererCompositorRD` korrigieren | klein, aber behebt falsche Antworten aller Namensprüfungen | sehr gering | gering |
| E | Renderer automatisch nach Hardware wählen und ausweichen (Projekteinstellung, aus) | mittel für schwache Rechner; erst sinnvoll, wenn Messung auf der AMD-iGPU zeigt, wo Mobile schneller ist | mittel (3 bis 5) | mittel, Renderer-Name ist beim Start festgelegt |
| F | Ferne Schattenkaskaden seltener aktualisieren (aus, einstellbar) | hoch in Freiland-Szenen | mittel (3 bis 4) | mittel: sichtbares Nachziehen der Schatten, daher nur auf Wunsch |
| G | 2D-Lichtschatten nur bei Änderung neu zeichnen | klein bis mittel bei vielen 2D-Lichtern | gering (1 bis 2) | gering |
| H | GPU-Culling (HZB-Occlusion, indirektes Zeichnen) in Forward+ | sehr hoch in großen Szenen, ergänzt BBMesh | sehr hoch | hoch (große Änderung in `render_forward_clustered.cpp`) |
| I | Forward+/Mobile-Doppelcode zusammenführen | Wartung, kein Tempo | hoch | hoch (jedes Upstream-Update trifft beide Dateien) |
| J | Paritätsprüfer: Skript, das nach jedem Upstream-Merge zeigt, wo nur eine der beiden Seiten geändert wurde | Merge-Sicherheit statt Zusammenlegen | gering (1 bis 2) | keins |

Empfehlung in dieser Reihenfolge: **A** (fertig), danach **J** und **D** (klein), dann **C**, danach **F** und **B** je nach Noas Messung.
**H** erst planen, wenn BBMesh eine eigene GPU-Culling-Stufe braucht; die sollte dann so gebaut werden, dass Forward+ sie
mitbenutzen kann, statt zweimal. **I** nicht machen.

## Erster Schritt: Mobile fasst gleiche Objekte zusammen (A)

Was geändert wurde:

- `render_forward_mobile.cpp`, `_fill_instance_data`: Folgen gleicher Elemente werden gezählt und in `RenderElementInfo::repeat`
  abgelegt (wie in Forward+). Gleich heißt: gleicher Sortierschlüssel (Geometrie, Material, Shader, LOD, Lightmap) ohne
  Priorität und Tiefenebene, **und** gleiche Pipeline-Spezialisierung (Lichtzahl-Stufe je Typ, Probes, Decals, Projektor,
  weiche Schatten, Spiegelung). MultiMesh, Partikel und Skelett-/Blendshape-Meshes werden nie zusammengefasst.
- `_render_list_template`: `instance_count = repeat`, danach werden die zusammengefassten Elemente übersprungen.
- `scene_forward_mobile.glsl`: Der Vertex-Shader addiert `gl_InstanceIndex` zum Basisindex (nicht bei MultiMesh), gibt den Index als
  flachen Wert (`instance_index_interp`, Location 10) an den Fragment-Shader weiter, und der liest alle Objektdaten damit.
  Instanz-Uniforms in Nutzer-Shadern verwenden denselben Wert (`scene_shader_forward_mobile.cpp`).
- Lightmaps: Slice, UV-Rechteck und Index stehen je Instanz im Instanzpuffer, Objekte mit verschiedenen Slices derselben Lightmap-Textur
  werden also zusammengefasst. Die Lightmap-Textur selbst wird über einen Index in ein Texturfeld gewählt; weil mobile GPUs diesen Index
  innerhalb eines Aufrufs einheitlich brauchen können, werden Elemente mit verschiedenen Lightmap-Texturen nie zusammen gezeichnet.
- Projekteinstellung `rendering/limits/forward_mobile/merge_identical_instances` (Standard an). Aus = altes Verhalten.

Geprüft (Software-Vulkan): Szene `mixed` (400 Objekte, 6 Materialien, gespiegelte Kopien, Transparenz, 16 Omni- und 8 Spot-Lichter,
4 mit Schatten): Mobile mit und ohne Zusammenfassen ergibt ein **pixelgleiches** Bild; Aufrufe 396 → 328, Schattenaufrufe 379 → 305.
Ebenso Forward+ unverändert. Nicht geprüft: echte GPU, Android (Mali, Adreno), Multiview/XR, Partikel-Trails, Punktgröße-Emulation,
Decals im `mixed`-Test (nicht enthalten). Lightmaps: Szene `tests/lightmap_batching` (Zweig `claude/lightmap-batching`, Cloud, Software-Vulkan) mit 1300 Objekten, jede Lightmap-Schicht andere Farbe: Mobile mit und ohne Zusammenfassen **pixelgleich**; eine Lightmap-Textur 1300 → 34 Aufrufe, 5 Texturen 1300 → 278, keine Lightmap 1300 → 34 (Forward+ 34).

Auf Noas PC prüfen: `renderer_budget.sh` für Mobile vor und nach (Einstellung aus/an, siehe unten), `mixed` mit `--out` in beiden
Fällen vergleichen, eine Szene mit LightmapGI, Decals und Skelett-Meshes (zum Beispiel die Vorlage `3d_light`) ansehen.

Ohne Zusammenfassen starten: Datei `override.cfg` neben `project.godot` mit
```
[rendering]

limits/forward_mobile/merge_identical_instances=false
```

## Offen

- Echte Zeiten auf der GPU (alle drei Karten) und auf einem Android-Gerät.
- Messung von Speicher (Texturen, Puffer) je Renderer.
- Compat: Instanzpfad (Option B) braucht eine eigene Planung, da dort Skelette, Lightmaps und Lichter über Uniforms laufen.
- Die Merkmalstabelle oben ist aus dem Code gelesen. Eine Spalte "geprüft auf Gerät" fehlt noch.
