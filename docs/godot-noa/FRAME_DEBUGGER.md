# Frame Debugger

Zeigt, was der Renderer in **einem** Bild macht: alle Render-Durchgänge (Passes), Compute-Durchgänge und Draw Calls, und bei jedem Draw Call den Grund, warum er nicht mit dem davor zusammengefasst werden konnte. Entspricht dem Frame Debugger aus Unity, mit Godots Begriffen.

## Benutzen

1. Das Spiel aus dem Editor starten (Forward+ oder Mobile).
2. Im Debugger den Tab **Frame Debugger** öffnen und **Capture Frame** drücken. Standardmäßig wird das Spiel dabei angehalten, damit das Bild gleich bleibt (**Resume Game** setzt es fort).
3. Links stehen die Durchgänge, darunter ihre Draw Calls (Durchgänge mit mehr als 24 Einträgen sind eingeklappt). Spalten: Shader, Vertices, Indizes, Instanzen, Primitive, Grund. Rechts erklärt ein Text den ausgewählten Eintrag.

4. Ein Klick auf einen Durchgang zeigt rechts oben das **Bild des Render-Ziels direkt nach diesem Durchgang**, ein Klick auf einen Draw Call das Bild **direkt nach diesem Draw Call** (die danach folgenden Draw Calls des Durchgangs werden dafür weggelassen). So sieht man, welcher Draw Call was zeichnet. Tiefen-Ziele (Depth Pre-Pass, Schatten) erscheinen als Graustufen.

Die Gründe, in dieser Reihenfolge geprüft:

| Grund | Bedeutung |
|---|---|
| Erster Draw Call des Durchgangs | Beginn eines Durchgangs |
| Anderer Shader / anderer Render-Zustand | Blending, Tiefentest oder Culling anders |
| Anderes Uniform-Set 0 bis 3 | Szene, Durchgang, Transformationen, Material (in den 3D-Szenendurchgängen von Forward+ und Mobile) |
| Anderes Mesh / anderer Indexpuffer | zwei verschiedene Meshes |
| Andere Werte pro Draw Call | nur Push-Konstanten (zum Beispiel Instanznummer) unterscheiden sich |
| Scissor / Viewport | anderes Rechteck |
| Indirekter Draw | Anzahl kommt von der GPU |

Aus der Liste lässt sich ablesen, wo sich Draw Calls sparen lassen: viele Einträge mit "Anderes Uniform-Set 3" heißen viele verschiedene Materialien, viele mit "Anderes Mesh" heißen viele verschiedene Meshes.

Die Bilder entstehen, indem das Spiel das nächste Bild neu rendert, dabei die späteren Draw Calls weglässt und am Ende des Durchgangs das Render-Ziel zurückliest. Deshalb ist das Spiel beim Aufnehmen angehalten. Float- und 10-Bit-Ziele werden als lineare Farben begrenzt und nach sRGB umgerechnet (kein Tonemapping). In Debug- und Editor-Builds bekommen Farb- und Tiefenziele dafür zusätzlich das Flag "kopierbar" (kostet nichts Messbares, Release-Vorlagen sind nicht betroffen).

## Aus einem Skript

Nur in Editor und Debug-Builds (in Release-Vorlagen gibt es die Klasse nicht, vorher `OS.is_debug_build()` prüfen):

```gdscript
FrameDebugger.frame_captured.connect(func(frame: Dictionary): print(frame["steps"].size(), " Durchgänge"))
FrameDebugger.request_capture()
```

`FrameDebugger.request_step_image(step, draw_limit)` liefert über `step_image_ready` das Bild nach einem Schritt.

Aufbau des Dictionary steht in der Klassenreferenz (`FrameDebugger`). Praktisch für Tests, zum Beispiel "nie mehr als 500 Draw Calls in dieser Szene".

## Wie es funktioniert

- `RenderingDevice` bekommt einen **Beobachter** (`servers/rendering/rendering_device_observer.h`). Alle Aufrufe stehen in `#ifdef DEBUG_ENABLED` und prüfen bei jedem Draw Call nur einen Zeiger. In Release-Vorlagen ist alles weg.
- Das Modul `frame_debugger` hängt sich dort ein, zeichnet auf Anforderung das nächste fertig gebaute Bild auf (Labels, Render-Ziel, Draw Calls) und sendet es gepackt an den Editor. Es wird nur für Editor und Debug-Vorlagen gebaut, nicht für Release.
- Gründe entstehen durch Vergleich der Bindungen (Pipeline, Uniform-Sets, Vertex-/Index-Array, Push-Konstanten, Scissor, Viewport) zwischen zwei Draw Calls im selben Durchgang.
- Der Editor-Teil ist ein `EditorDebuggerPlugin` mit eigenem Tab.

## Grenzen

- Nur Forward+ und Mobile (alles, was über `RenderingDevice` läuft). Der Compatibility-Renderer meldet das im Tab. Dort wäre eine Zählung der GL-Aufrufe der nächste Schritt.
- Die Shader-Spalte zeigt den Namen des Engine-Shaders (zum Beispiel `SceneForwardClusteredShaderRD`), nicht das Material oder Node dahinter. Zuordnung zu Node und Material ist ein späterer Schritt.
- Kein Bild gibt es für Durchgänge, die direkt ins Fenster zeichnen, und für Ziele mit MSAA (lassen sich nicht zurücklesen; MSAA ausschalten). Im Mobile-Renderer gehören mehrere Teilschritte (Subpasses) zu einem Durchgang; sie bekommen jeweils ein eigenes Bild.
- Aufgenommen wird das nächste Bild, das gerendert wird. Läuft das Spiel weiter, kann es sich vom Bild unterscheiden, das man gerade sieht. Darum wird es beim Aufnehmen angehalten.

## Modul entfernen

`modules/frame_debugger`. Mit `module_frame_debugger_enabled=no` ist es nicht im Build, `RenderingDevice` bleibt unverändert nutzbar.

## Test

`tests/frame_debugger` (nicht headless, Forward+ oder Mobile):

```bash
godot --path tests/frame_debugger --rendering-method forward_plus   # und: mobile
# Ausgabe: RESULT: PASS (Exit-Code 0) oder RESULT: FAIL <Grund> (Exit-Code 1); --dump listet alles
```

Die Szene hat fünf Boxen mit gleichem Mesh und Material (Forward+ fasst sie zu einem Draw Call mit 5 Instanzen zusammen, Mobile hat fünf Draw Calls, die sich nur in den Werten pro Draw Call unterscheiden) und vier Kugeln mit je eigenem Material (Uniform-Set 3 unterscheidet sich). Geprüft in der Cloud mit Software-Vulkan (lavapipe), Forward+ und Mobile.
