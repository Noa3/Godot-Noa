# Bessere Grafik ab Werk: Qualitätsstufen und Projektvorlagen

## Warum sieht Godot "ohne Zutun" schlecht aus?

Geprüft am Code von 4.9-dev:

- **Kein Bild ohne eigenes Zutun.** Eine neue 3D-Szene hat keine Lichtquelle, keinen Himmel und keine `Environment`. Der 3D-Editor zeigt nur eine *Vorschau*-Sonne und einen Vorschau-Himmel, die nicht im Spiel sind. Im Spiel ist die Szene dann grau oder dunkel. Das ist der größte Grund für den Eindruck "sieht schlecht aus".
- **Alles Optische ist standardmäßig aus.** MSAA 3D, FXAA/SMAA und TAA sind aus. Eine neue `Environment` hat lineares Tonemapping (flache Farben) und SSAO, SSIL, SSR, SDFGI und Glow aus.
- **Schon an, aber wenig bekannt:** 4x anisotropes Filtern, weiche Schatten (Stufe "Low") und der Roughness-Limiter.
- **Echte Lücken** (nicht durch Einstellungen lösbar): sehr detaillierte Modelle (Nanite-artig, siehe BBMesh), dynamische globale Beleuchtung und Path Tracing (eigene Threads), dazu wenig fertige Materialien und Beispielszenen.

## 1. Qualitätsstufen (`RenderQuality`)

Modul `modules/render_quality`. Vier Stufen plus `Custom`:

| Stufe | Kantenglättung | 3D-Auflösung | Schatten | Bildeffekte |
|---|---|---|---|---|
| Low | FXAA | 67 % (FSR 1.0) | hart, 2048 | keine, kein Glow |
| Medium | SMAA | 100 % | weich (niedrig), 4096 | SSAO, Glow |
| High | MSAA 2x + SMAA | 100 % | weich (mittel), 4096 | SSAO, SSIL, SSR, Glow, Volumetric Fog, SDFGI (16 Strahlen, wenn die Environment es will) |
| Ultra | MSAA 4x + SMAA + TAA (nur Forward+) | 100 % | weich (hoch), 8192 | alles, SDFGI mit 64 Strahlen, SSAO/SSIL/SSR in voller Auflösung |

Dazu kommen anisotropes Filtern (2x bis 16x), Mesh-LOD-Schwelle und die Qualität von SSAO, SSIL, SSR, Subsurface Scattering, SDFGI und Volumetric Fog.

- Eingestellt wird die Stufe in den Projekteinstellungen (`rendering/quality/level`) oder aus einem Skript, auch zur Laufzeit:

  ```gdscript
  RenderQuality.set_level(RenderQuality.LEVEL_ULTRA)
  ```
- Ein Effekt ist an, wenn die `Environment` ihn will **und** die Stufe ihn erlaubt. Was der Entwickler in der `Environment` eingestellt hat, bleibt erhalten und kommt zurück, wenn die Stufe wieder höher gestellt wird.
- **`Custom` (Standard) tut nichts.** Bestehende und importierte Projekte behalten ihren Look. Nur Projekte aus den Vorlagen starten mit einer Stufe.
- Wirkt nur im laufenden Spiel, nicht im Editor. Der Compatibility-Renderer ignoriert, was er nicht kann.
- Das Modul ist abschaltbar (`module_render_quality_enabled=no`). Dann fehlt die Klasse im Spiel.
- Die Stufen sind bewusst vorsichtig gewählt (gemessen im Beispiel `3d_high` bei 1280x720: Ultra kostet auf der RTX 5090 etwa 1,2 ms und auf der RTX 3080 etwa 3,1 ms, es ist also noch viel Platz). Die genauen Werte stehen in `modules/render_quality/render_quality.cpp` und lassen sich dort leicht ändern, wenn Messungen auf der RTX 5090, der RTX 3080 und der AMD-iGPU etwas anderes zeigen.

Später können Path Tracing und BBLight in den Stufen mitgeschaltet werden. Der Code dieser Threads bleibt davon getrennt.

## 2. Projektvorlagen

Die Vorlagen sind **nicht im Editor**. Sie liegen in diesem Repository unter `templates/<Godot-Version>/<id>/` und werden erst heruntergeladen, wenn jemand im Dialog *Neues Projekt* eine auswählt.

- **Im Editor:** nur der leere Projekt-Eintrag und der Download-Code. Vorlagen machen den Editor nicht größer.
- **Ablauf:** Der Dialog lädt `templates/<Version>/index.json` von `raw.githubusercontent.com` (nur wenn der Netzwerkmodus des Editors "Online" ist). Beim Erstellen werden die fehlenden Dateien geladen, gegen die SHA-256-Prüfsummen aus dem Index geprüft und im Editor-Cache (`<Cache>/project_templates/<Version>/`) abgelegt. Jede Vorlage wird nur einmal geladen.
- **Ohne Internet:** Der zuletzt geladene Index und bereits geladene Vorlagen bleiben nutzbar. Sonst steht ein klarer Hinweis im Dialog, und das leere Projekt geht immer.
- **Versionen:** Der Ordnername ist die Godot-Version (`4.9`). Ein Editor liest nur den Ordner seiner Version, eine spätere Version bekommt einen eigenen Ordner.
- **Sicherheit:** Pfade im Index dürfen keine `..`, absoluten Pfade oder versteckten Dateien enthalten, und nur bekannte Dateiendungen (`tscn`, `tres`, `gd`, `png`, `import`, ...). Vorhandene Dateien im Zielordner werden nie überschrieben. Die Quelle lässt sich über die Editoreinstellung `project_manager/template_source_url` ändern (z. B. für einen eigenen Fork).

### Enthaltene Vorlagen

| id | Renderer | Inhalt |
|---|---|---|
| `3d_high` | Forward+ | Innenhof mit Holzpergola, Ziegel- und Putzwänden, Fliesenboden, Spiegelplinthe und Metall-, Keramik- und Glas-Objekten (eigene Texturen); Sonne durch Pergola und Fenster zeigt Schatten, Reflexionen, Ambient Occlusion, Dunst und Streulicht; Qualitätsstufe High; Tasten 1 bis 4 schalten im Spiel um, ab High kommt SDFGI-Beleuchtung dazu, Ultra bringt mehr Strahlen, TAA und Effekte in voller Auflösung |
| `3d_light` | Mobile | derselbe Innenhof mit 512-px-Texturen, billigeren Einstellungen, Stufe Medium, ohne Bildschirmeffekte (der Mobile-Renderer hat keine; deshalb gibt es im Spiel nur Low, Medium und High); für schwache Hardware und Handy |
| `2d` | Mobile | 2D-Szene im Sonnenuntergang mit Parallax-Bergen, lesbaren Plattformen, leuchtenden Edelsteinen, Lichtern, Glühwürmchen und einer Figur mit Squash und Stretch; HDR 2D, Glow; kein 3D im Projekt, der schlanke Export lässt 3D weg |
| `3d_third_person` | Forward+ | Starter für ein Spiel aus der Third-Person-Sicht: Figur aus Grundformen (leicht gegen ein eigenes Modell tauschbar), Orbit-Kamera am SpringArm3D (stößt nicht in Wände), Maus- und Controller-Blick, Laufen, Sprinten, Springen (Coyote-Zeit), Rampe, Plattform, Sprungsteine, Kisten, Sammel-Orbs, Pausenmenü mit Grafikstufe; Eingabe-Aktionen sind in der Input Map angelegt |
| `3d_first_person` | Forward+ | Dasselbe Level aus der Ich-Perspektive: Maus- und Controller-Blick, Laufen, Sprinten, Springen, Kopfwippen, Taschenlampe (F) mit Schatten, Sammel-Orbs, Pausenmenü mit Grafikstufe |
| `2d_platformer` | Mobile | Kurzes Plattformer-Level im Sonnenuntergang: Figur mit verzeihendem Sprung (Coyote-Zeit, Sprung-Puffer, variable Sprunghöhe), Squash und Stretch, weich folgende Kamera, bewegliche Plattform, Stacheln, Checkpoint-Flaggen, Edelsteine mit Zähler, Zielflagge; Tastatur und Controller über die Input Map; kein 3D im Projekt |

Jede Vorlage bringt außerdem die passenden Projekteinstellungen mit (Hauptszene, Renderer-Vorschlag, Kantenglättung, Schattenfilter, Fenstergröße usw.). Der Renderer ist nur ein Vorschlag, der im Dialog geändert werden kann. 3D-Vorlagen setzen eine Standard-`Environment` (`default_env.tres`), damit auch jede *neue* 3D-Szene im Projekt gut aussieht.

Strahlen- und Path Tracing sind in allen Vorlagen aus (Standard). Ob ein Spiel 2D-Beleuchtung, 3D, Physik usw. enthält, entscheidet der schlanke Export ([SLIM_EXPORT.md](SLIM_EXPORT.md)) anhand des Projektinhalts: eine 2D-Vorlage enthält kein 3D, also fehlt es im Export.

### Download ohne Fenster testen (`--test-templates`)

```
godot --headless --test-templates <id|all> <Zielordner>
```

Lädt die Vorlage (oder alle) von der Vorlagenquelle, prüft die SHA-256-Summen, installiert sie in den Zielordner (bei `all` je Vorlage ein Unterordner) und beendet sich. Jede Stufe gibt eine Zeile `TEMPLATE-TEST: ...` aus; Exit-Code 0 bedeutet Erfolg, 1 Fehler (unbekannte Vorlage, Prüfsumme falsch, Quelle nicht erreichbar ohne Cache). Der Netzwerkmodus des Editors wird dabei ignoriert, weil der Download ausdrücklich verlangt ist. Nur im Editor-Build vorhanden.

### Eine Vorlage hinzufügen oder ändern

1. Ordner `templates/<Version>/<id>/` anlegen: Projektdateien (`main.tscn`, Skripte, ...) und eine `template.json` mit `name`, `description`, `renderer` und `settings`. Einstellungen stehen im Textformat von `project.godot`, z. B. `"rendering/quality/level": "3"` oder `"application/run/main_scene": "\"res://main.tscn\""`.
2. Optional `preview.png` (z. B. 384x216) daneben legen.
3. `python3 tools/godot-noa/make_template_index.py` ausführen und `index.json` mit einchecken.

### Quellen und Lizenzen

Alle Vorlagen sind eigene Arbeit. Die Texturen werden von Skripten erzeugt (`tools/godot-noa/template_assets/`, Python mit numpy und Pillow), die Szenen aus Godot-Primitiven. Es gibt keine fotografierten oder heruntergeladenen Assets, Modelle oder Texturen. Sie stehen unter der Lizenz dieses Repositories. Vorlagen oder Assets von Unity oder Unreal werden nicht verwendet. Wenn später Vorlagen mit fremden Inhalten dazukommen, müssen Lizenz und Quelle pro Asset hier eingetragen werden.

## Offen

- Die Vorschaubilder (`preview.png`) sind mit einem Software-Renderer entstanden. Auf Noas PC können sie mit echter GPU neu gemacht werden.
- Messungen (Bildzeit je Stufe auf RTX 5090, RTX 3080, AMD-iGPU): `tools/godot-noa/bench_quality.gd` misst jede Stufe und Ultra mit einzelnen zurückgestellten Einstellungen (Aufruf steht im Skript). Bei einer Messung auf einer ausgelasteten GPU springen die Werte stark, bitte andere GPU-Programme schließen.
- Genre-Startvorlagen (Ego-Perspektive, Third Person, 2D-Plattformer mit Leveln) sind ein möglicher nächster Schritt.
