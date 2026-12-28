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
   und `PostProcessFilmGrain` (später kam `PostProcessLocalExposure` dazu, siehe unten). Ein Compute-Durchlauf als `CompositorEffect` nach den transparenten Objekten,
   vor dem Tonemapping. Singleton `PostProcess` zum An- und Ausschalten (Optionsmenü des Spiels).
2. **Editor-Vorschau und Gizmo** (Stufe 2a, erledigt): Schalter „Post-Processing“ in der Werkzeugleiste der
   3D-Ansicht (an oder aus, wird pro Projekt gemerkt). Die Volumes der bearbeiteten Szene wirken dann in den
   3D-Ansichten des Editors, nicht nur im Spiel. `PostProcessVolume3D` zeigt ihre Box, den Auslaufbereich der
   Überblendung und Griffe zum Ändern der Größe.
3. **Eigene Effekte visuell bauen** (Stufe 2b, erledigt): `PostProcessShaderEffect` im Profil. Der Effekt ist ein
   Shader der neuen Art `post_process` (VisualShader-Modus „PostProcess“ oder Text mit `shader_type post_process;`).
   Er läuft als Compute-Durchlauf pro Pixel nach allem, auch nach Glas, Wasser und Partikeln, vor dem Tonemapping.
   `COLOR` ist das Bild bisher (linear, HDR) und wird zurückgeschrieben. Lesbar sind außerdem `UV`, `SIZE`, `TIME`,
   `DEPTH`, `LINEAR_DEPTH`, `VIEW_POSITION`, die Matrizen und `COLOR_TEXTURE`/`DEPTH_TEXTURE` (an beliebiger Stelle
   abtastbar, für Unschärfe und Umrisse). Mehrere Effekte laufen nacheinander in der Reihenfolge des Profils und
   sehen jeweils das Ergebnis des vorigen (Ping-Pong zwischen zwei Puffern). `intensity` blendet zwischen Bild vor
   und nach dem Shader. Ein neuer Effekt im Editor enthält einen VisualShader, der `COLOR` durchreicht; der Nutzer
   baut seinen Effekt zwischen „Color“-Eingang und „Color“-Ausgang. Parameter werden zwischen Volumes nach Gewicht
   gemischt.
   Warum eine neue Shader-Art: Der erste Versuch (Spatial-Shader als Vollbild-Quad) las die Bildkopie, die Godot
   vor den transparenten Objekten anlegt. Glas, Wasser und Partikel wurden überschrieben, und mehrere Effekte
   bauten nicht aufeinander auf (am Code und im Test bestätigt). Die Kern-Änderung ist klein und folgt dem
   Vorbild `texture_blit`: ein Eintrag in den Shader-Listen, eine Zeile je Renderer-Tabelle, die Vorlage und der
   Treiber liegen im Modul. Das Quad-Verfahren ist entfernt.
4. **Partikel Richtung VFX Graph**: Lücken im Partikel-Graph schließen (Turbulenz und Rauschfelder,
   Kollision, Trails, Kräfte-Knoten, Vorlagen für Feuer, Rauch, Funken).
5. **Vorlagen und Qualitätsstufen**: Profile wie „Kino“, „Retro“, „Traum“ als herunterladbare Vorlagen;
   `RenderQuality` schaltet teure Effekte auf niedriger Stufe ab; Vorschau im Editor-Viewport.

Die visuelle Programmiersprache ist ein eigener Thread.

## Lokale Belichtung (`PostProcessLocalExposure`)

Für Bilder mit sehr großem Helligkeitsumfang (dunkler Raum neben sonniger Straße): helle Bereiche werden
abgedunkelt, dunkle aufgehellt, je nachdem, wie hell ihre Umgebung im Vergleich zum Durchschnitt des ganzen Bildes
ist. Das ist lokales Tonemapping, nur ohne Änderung am Renderer, daher im Modul.

- Ablauf (alles Compute, vor dem Tonemapping, vor den anderen Effekten): 1) das Bild wird auf eine Karte der
  Log2-Helligkeit verkleinert (ein Texel je 8×8 Pixel), 2) die Karte wird zweimal (waagerecht, senkrecht) unscharf
  gerechnet, wobei Texel mit stark anderer Helligkeit weniger zählen (Kantenschutz gegen Lichthöfe), 3) ein
  Referenzwert (Durchschnitt der Karte) wird gebildet, 4) jedes Pixel wird um
  `-(lokal - Referenz) * Stärke` Blendenstufen belichtet, begrenzt auf `max_stops`. Die Karte hat nur ein Texel je
  8×8 Pixel; beim Lesen pro Pixel zählen die vier nächsten Texel nach ihrer Ähnlichkeit zur Helligkeit des Pixels
  selbst (bilaterales Hochskalieren mit der ungeglätteten Karte). So bleibt eine Kante zwischen Hell und Dunkel
  pixelscharf und es entsteht keine 5–6 Pixel breite helle Linie entlang von Wänden und Dachkanten. Gemessen am
  Testbild (Verhältnis mit/ohne Effekt entlang der Kante): vorher rund 8 Pixel Übergang, jetzt 0. `edge_preserve`=0
  liest die Karte wieder als einfachen bilinearen Filter.
- Einstellungen: `shadows` (wie stark Dunkles aufgehellt wird), `highlights` (wie stark Helles abgedunkelt wird),
  `max_stops`, `blur_radius` (Reichweite der „Umgebung“ als Anteil der Bildhöhe), `edge_preserve`. Die Standardwerte
  sind mild. `intensity` blendet den Effekt ein und aus (und zwischen Volumes über).
- Aus, solange kein Volume mit diesem Effekt die Kamera erreicht. Bestehende Projekte sehen unverändert aus.
  Intensität 0 kostet nichts (es läuft kein Durchlauf).
- Dunkler als 2^-7 (rund 0,008) zählt für den Durchschnitt nicht mehr mit, damit reines Schwarz (Himmel-Leere,
  Letterbox) das Referenzbild nicht nach unten zieht.
- Messung in der Cloud (lavapipe, 960×540, Testbild mit heller und dunkler Fläche, gleiches Streifenmuster):
  Mittelwert hell/dunkel ohne Effekt 244/41, mit Standardwerten 226/60, mit `shadows`=`highlights`=1 und
  `max_stops`=4 139/133. Bei diesen Extremwerten sieht man an der Kante einen Lichthof (ohne Kantenschutz breit,
  mit `edge_preserve` 0,6 nur noch eine schmale Linie). Bildzeit nicht messbar (Software-Vulkan); auf dem PC zu messen.
- Mobile-Renderer: geht mit PR 104 (Zwischenbilder, `luminance_multiplier`); die Belichtung liest und schreibt wie die
  anderen Effekte in Farbpuffer-Einheiten (die Verstärkung kürzt sich heraus, nur die Helligkeitskarte rechnet hoch).
  Geprüft auf Software-Vulkan, Testbild wie oben: Forward+ 226/60, Mobile 225/56 (Mobile hält keine Werte über 2,
  sehr helle Flächen sind dort schon vor dem Effekt abgeschnitten; das ist der kleine Unterschied).
- Flackern: Der Referenzwert ist der Mittelwert über jedes Texel der Karte (kein Raster, durch das ein kleiner heller
  Fleck schlüpfen könnte). Messung: ein heller Fleck (0,4 Einheiten, Helligkeit 30) wandert in 120 Bildern durchs
  Bild; ein fester Bildausschnitt ändert sich dabei höchstens um 0,01 Stufen (8 Bit) von Bild zu Bild, in Forward+
  und Mobile. Eine zeitliche Glättung war deshalb nicht nötig.
- Banding in Mobile: Der Farbpuffer von Mobile hat 10 Bit linear (Forward+: 16 Bit Fließkomma). Im Dunkeln sind seine
  Stufen nach der sRGB-Kurve rund drei 8-Bit-Stufen breit; hellt der Effekt Schatten auf, werden sie sichtbar
  (Rautenmuster, vor allem bei 2,5-facher Aufhellung des Bildes). Der Effekt mischt deshalb, nur in Mobile und nur
  dort, wo er aufhellt, vor der Verstärkung Rauschen von einer halben Pufferstufe zu (Dreiecksverteilung, je Bild
  neu); wo nichts aufgehellt wird, bleibt das Bild unverändert. Das verwischt die Stufenkanten (Testverlauf: 10 statt
  59 unterschiedliche Werte ohne Rauschen gegenüber 50 mit), macht aber den Verlauf nicht so glatt wie in Forward+
  (36 Werte), denn Rauschen nach der Quantisierung kann die Stufen nur verdecken. Echt beheben lässt sich das nur mit
  einem genaueren Farbpuffer in Mobile (betrifft die ganze Engine, nicht Teil dieses Effekts).
- Grenzen: Der Referenzwert ist der Durchschnitt des ganzen Bildes, nicht die Belichtung der Kamera
  (`CameraAttributes`). Beides lässt sich kombinieren, die automatische Belichtung wirkt danach. Es gibt keine zeitliche
  Glättung: bei einem Kameraschnitt wirkt der Effekt sofort (gewollt). Compatibility-Renderer: keine Compositor-Effekte,
  der Effekt wird übersprungen.

## So benutzt man es

1. Eine `PostProcessVolume3D` in die Szene legen, `profile` auf „Neues PostProcessProfile“ setzen.
2. In `overrides` die gewünschten Effekte hinzufügen (jeder Effekt hat `active` und `intensity`).
3. Eigener Effekt: in `overrides` ein `PostProcessShaderEffect` hinzufügen. Sein `material` zeigt einen VisualShader
   (Modus PostProcess), der `COLOR` durchreicht; im Shader-Editor Knoten zwischen „Color“-Eingang und
   „Color“-Ausgang einfügen. Als Text: `shader_type post_process; void process() { COLOR.rgb = 1.0 - COLOR.rgb; }`.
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

- Die eingebauten Effekte und `post_process`-Shader brauchen Forward+ oder Mobile (Compositor-Effekte gibt es im
  Compatibility-Renderer nicht). Dort werden sie übersprungen, mit einer Warnung. Ein Ersatz für Compatibility
  wäre ein eigener Weg über `canvas_item` und wird nicht versprochen.
- Tiefe (`DEPTH`) ist die rohe Tiefenpuffer-Zahl, `LINEAR_DEPTH` der Abstand vor der Kamera. Transparente Objekte
  schreiben keine Tiefe, dort gilt die Tiefe dahinter. Normalen stehen in Version 1 nicht zur Verfügung.
- Vorschau im Editor nur in den 3D-Ansichten (nicht im 2D-Tab, nicht in Material-Vorschauen).
- Die Effekte laufen vor dem Tonemapping (linear, HDR). Das passt für diese drei Effekte; Filmkorn nach dem
  Tonemapping ist für Stufe 2 vorgemerkt.
- Zusätzlich zu `Environment`-Effekten (Glow, DoF, Farbkorrektur) gibt es hier bewusst keine Dopplungen.
- Der Mobile-Renderer legt seinen Farbpuffer absichtlich ohne Storage-Unterstützung an (das liegt nicht an der
  Grafikkarte). Dort rechnen die Durchläufe deshalb in zwei eigenen Zwischenbildern und zeichnen das Ergebnis am Ende
  per Raster-Kopie in den Farbpuffer zurück. Der Mobile-Renderer speichert die Farbe außerdem durch einen Faktor
  geteilt (`luminance_multiplier`, meist 2, weil das Format keine Werte über 1 hält); die Shader rechnen beim Lesen
  hoch und beim Schreiben herunter, `COLOR` ist also in beiden Renderern die echte Farbe. Geprüft auf Software-Vulkan:
  gleiche Werte wie Forward+ (Unterschied höchstens 1/255).
- XR/Multiview ist über Schleife je Ansicht vorgesehen, aber ungetestet.

## Abstimmung mit anderen Arbeiten

- **Pfad- und Raytracing** (NVIDIA-Thread): Compositor-Effekte laufen auf dem fertigen Farbbild. Ein Denoiser
  muss vor ihnen laufen, sonst rauscht das Filmkorn nicht, sondern wird verwischt.
- **Qualitätsstufen** (`RenderQuality`): Stufe 4 hängt Effekte an die Stufen. Bis dahin steuert das Spiel es selbst.
- **Slim Export**: Das Modul ist wie jedes andere abschaltbar. Ein Eintrag im Build-Profil (Erkennung „Projekt
  benutzt keine Volumes“) kommt, wenn die Stufe-2-Klassen feststehen.

## Ambient Occlusion im Volume (`PostProcessAmbientOcclusion`)

Die Verdeckung selbst bleibt im Renderer (SSAO und GTAO, `Environment.ssao_*`, nur Forward+); ins Postprocessing kommt nur der Regler. Ein Volume kann damit Methode, Radius, Stärke, Potenz und Direktlicht-Anteil ändern, zum Beispiel enge, starke Verdeckung in einer Höhle und keine im Freien. Überblenden und Priorität wie bei den anderen Overrides.

- Mechanik: Solange ein Volume mit diesem Override die Kamera erreicht, rendert die Kamera mit einer Kopie ihres `Environment` (aus `Camera3D.environment`, sonst aus der Welt). In der Kopie sind die Verdeckungs-Werte vom Wert des `Environment` Richtung Wert des Overrides verschoben, um `intensity` mal Gewicht des Volumes, Volumes mit niedriger Priorität zuerst. Gesetzt wird die Kopie direkt am RenderingServer (`camera_set_environment`), am Kamera-Knoten ändert sich nichts und nichts wird gespeichert. Ein Volume mit dem Override schaltet die Verdeckung ein, wenn das `Environment` sie aus hat. Änderungen am `Environment` und ein Wechsel von `Camera3D.environment` werden verfolgt.
- Die Methode wird nicht gemischt: es gilt die des Volumes mit Anteil ab 0,5.
- Ohne Volume, das die Kamera erreicht, ist alles wie vorher; Mobile und Compatibility haben keine Bildschirm-Verdeckung, dort passiert nichts. Ohne `Environment` (weder an der Kamera noch in der Welt) gibt es eine Warnung und keinen Effekt.
- Messung (Forward+, Cloud, `tests/ao_volume`, weißer Boden an weißer Wand, Verdeckung am Boden in 0,25 / 0,5 / 1,0 / 2,0 m Abstand zur Wand): direkt am `Environment` 0,659 / 0,781 / 0,921 / 0,991, Volume mit gleichen Werten genau gleich, Volume-Box außerhalb der Kamera 1,000, Kamera mit eigenem `Environment` 0,659 / … gleich, `Environment` auf Ambient-Energie 0,5 gestellt: 0,330 / 0,389 / 0,460 / 0,491 (die Kopie folgt, genau die Hälfte), Volume entfernt wieder 1,000. Mit Intensität 0,5 liegen die Werte auf halbem Weg (Radius 1,5, Potenz 1,25): 0,645 / 0,804 / 0,952 / 0,991.
- Kosten: eine `Environment`-Kopie je Kamera, solange das Override wirkt, und sechs Vergleiche je Frame; gerechnet wird nichts zusätzlich.
