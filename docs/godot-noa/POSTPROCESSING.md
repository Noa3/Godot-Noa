# Postprocessing und visuelle Effekte: Konzept und Stand

Ziel: Effekte wie Vignette, Farbsaum oder Filmkorn lassen sich im Editor zusammenklicken und
per Volume in der Szene mischen. Eigene Effekte, Shader und Partikel baut man in einem visuellen
Editor. Alles, was ein Spiel nicht nutzt, kommt nicht in den Build.

Quellen: öffentliche Doku und Konzepte (Volumes, Shader Graph, VFX Graph) als Vorbild für Begriffe
und Arbeitsablauf. Kein Unity- oder Unreal-Code, keine Assets.

## Was es in Godot heute gibt (am Code geprüft, 4.9-dev)

| Baustein | Stand |
|---|---|
| `Environment`, `CameraAttributes` | Tonemapping, Glow, SSAO, SSIL, SSR, Tiefenunschärfe, Belichtung, Farbkorrektur. Tief im Renderer (`servers/rendering/renderer_rd/effects`). |
| `CompositorEffect` | Skript-Hook auf den RenderingDevice (fünf Stellen im Frame), nur Forward+ und Mobile. Keine fertigen Effekte, kein Mischen mehrerer Quellen. |
| `VisualShader` (`modules/visual_shader`) | Modi Spatial, CanvasItem, Particles, Sky, Fog. Kein Modus für Postprocessing. Der Editor ist schon ein brauchbarer Shader-Graph (Gruppen, Parameter, Varyings). |
| Partikel | `GPUParticles2D/3D`, `CPUParticles`. Partikel-Knoten im VisualShader: Box-, Ring-, Kugel- und Mesh-Emitter, Kegel-Geschwindigkeit, Beschleunigung, Emit (Sub-Emitter), Zufall. |
| Volumes | Gibt es nicht (nur `FogVolume`). |

## Wo die Grenzen liegen

| Schicht | Inhalt | Warum dort |
|---|---|---|
| **Kern der Engine** | Schnittstelle (`CompositorEffect`), Tonemapping, Kantenglättung, Upscaling, Belichtung, Glow, SSAO/SSR | Sitzt tief im Renderer und läuft in jedem Spiel mit 3D. Ein Modul dafür würde den Renderer zerschneiden. |
| **Modul `post_process`** (abschaltbar) | Volumes, Profile, die eingebauten Effekte (Vignette, Farbsaum, Filmkorn, später mehr) | Spiele ohne diese Effekte bauen mit `module_post_process_enabled=no`: dann gibt es weder Klassen noch Shader im Export. |
| **Vom Nutzer gebaut** | Eigene Effekte, Shader, Partikel-Systeme | Visueller Editor (Stufe 2 und 3), als Ressourcen im Projekt. Der Export enthält nur, was das Projekt benutzt. |

Regel für neue Effekte: Was nur ein Bild nachbearbeitet und keine Renderer-Interna braucht, kommt ins
Modul. Was den Renderer-Ablauf ändert (zum Beispiel ein neues Gebuffer), gehört in den Kern.

## Stufen

1. **Modul `post_process`** (dieser PR): `PostProcessVolume3D` (global oder Box mit Überblendung,
   Priorität, Gewicht), `PostProcessProfile` mit `PostProcessVignette`, `PostProcessChromaticAberration`
   und `PostProcessFilmGrain`. Ein Compute-Durchlauf als `CompositorEffect` nach den transparenten Objekten,
   vor dem Tonemapping. Singleton `PostProcess` zum An- und Ausschalten (Optionsmenü des Spiels).
2. **Editor-Vorschau und Gizmo** (Stufe 2a, erledigt): Schalter „Post-Processing“ in der Werkzeugleiste der
   3D-Ansicht (an oder aus, wird pro Projekt gemerkt). Die Volumes der bearbeiteten Szene wirken dann in den
   3D-Ansichten des Editors, nicht nur im Spiel. `PostProcessVolume3D` zeigt ihre Box, den Auslaufbereich der
   Überblendung und Griffe zum Ändern der Größe.
3. **Eigene Effekte visuell bauen** (Stufe 2b, erledigt): `PostProcessShaderEffect` im Profil. Der Effekt ist ein
   normaler Spatial-Shader (VisualShader oder Text), der als ein Vollbild-Quad über die 3D-Ansicht gezeichnet
   wird. Ein neuer Effekt im Editor enthält schon einen VisualShader mit dem Vollbild-Aufbau (Vertex: Matrizen
   auf Einheit, Fragment: Bildfarbe nach Albedo, Alpha aus dem Parameter `intensity`). Der Nutzer baut seinen Effekt
   zwischen „Screen“-Textur und „Albedo“. Tiefe, Normalen und Weltposition aus der Tiefe gibt es mit den vorhandenen
   Knoten. Die Parameter werden zwischen Volumes nach Gewicht gemischt.
   Warum so und nicht als neue Shader-Art: Es braucht keine Änderung an Compiler, Renderer oder Shader-Modus, hält
   Upstream-Merges einfach, läuft in allen drei Renderern und der Editor-Graph ist der vorhandene. Preis: der Effekt
   läuft im Transparent-Durchgang (linear, vor dem Tonemapping) statt als Compute-Durchlauf, und jede Kamera mit
   Shader-Effekten belegt eine der Render-Ebenen 21 bis 24 (höchstens vier Kameras gleichzeitig). Eine eigene
   Shader-Art `post_process` (Compute, Zugriff auf Zwischenpuffer, Effekte nach dem Tonemapping) bleibt für später,
   wenn sich zeigt, dass das gebraucht wird.
4. **Partikel Richtung VFX Graph**: Lücken im Partikel-Graph schließen (Turbulenz und Rauschfelder,
   Kollision, Trails, Kräfte-Knoten, Vorlagen für Feuer, Rauch, Funken).
5. **Vorlagen und Qualitätsstufen**: Profile wie „Kino“, „Retro“, „Traum“ als herunterladbare Vorlagen;
   `RenderQuality` schaltet teure Effekte auf niedriger Stufe ab; Vorschau im Editor-Viewport.

Die visuelle Programmiersprache ist ein eigener Thread.

## So benutzt man es

1. Eine `PostProcessVolume3D` in die Szene legen, `profile` auf „Neues PostProcessProfile“ setzen.
2. In `overrides` die gewünschten Effekte hinzufügen (jeder Effekt hat `active` und `intensity`).
3. Eigener Effekt: in `overrides` ein `PostProcessShaderEffect` hinzufügen. Sein `material` zeigt einen VisualShader
   mit Vollbild-Aufbau; im Shader-Editor Knoten zwischen „Screen“ und „Albedo“ einfügen.
4. Für einen Bereich statt der ganzen Szene `global` ausschalten, `size` und `blend_distance` setzen.
   Die Kamera blendet am Rand über `blend_distance` weich ein. Überlappen Volumes, gewinnt die höhere `priority`.

```gdscript
var volume := PostProcessVolume3D.new()
var profile := PostProcessProfile.new()
var vignette := PostProcessVignette.new()
vignette.intensity = 0.5
profile.add_override(vignette)
volume.profile = profile
add_child(volume)
```

Spieler-Option: `PostProcess.enabled = false`. Für das ganze Projekt: Projekteinstellung
`rendering/post_process/enabled`.

## Grenzen von Stufe 1 (ehrlich)

- Die eingebauten Effekte brauchen Forward+ oder Mobile. Shader-Effekte laufen auch im Compatibility-Renderer.
- Vorschau im Editor nur in den 3D-Ansichten (nicht im 2D-Tab, nicht in Material-Vorschauen).
- Die Effekte laufen vor dem Tonemapping (linear, HDR). Das passt für diese drei Effekte; Filmkorn nach dem
  Tonemapping ist für Stufe 2 vorgemerkt.
- Zusätzlich zu `Environment`-Effekten (Glow, DoF, Farbkorrektur) gibt es hier bewusst keine Dopplungen.
- Der Compute-Durchlauf braucht Storage-Bilder; auf GPUs ohne diese Funktion wird er übersprungen.
- XR/Multiview ist über Schleife je Ansicht vorgesehen, aber ungetestet.

## Abstimmung mit anderen Arbeiten

- **Pfad- und Raytracing** (NVIDIA-Thread): Compositor-Effekte laufen auf dem fertigen Farbbild. Ein Denoiser
  muss vor ihnen laufen, sonst rauscht das Filmkorn nicht, sondern wird verwischt.
- **Qualitätsstufen** (`RenderQuality`): Stufe 4 hängt Effekte an die Stufen. Bis dahin steuert das Spiel es selbst.
- **Slim Export**: Das Modul ist wie jedes andere abschaltbar. Ein Eintrag im Build-Profil (Erkennung „Projekt
  benutzt keine Volumes“) kommt, wenn die Stufe-2-Klassen feststehen.
