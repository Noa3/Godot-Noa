# Upscaler: FSR 3.1

Godot-Noa bringt AMDs FidelityFX Super Resolution 3.1 (nur den zeitlichen Upscaler) als zusätzlichen Modus neben FSR 2.2 mit.
Der Modus läuft über Vulkan auf jeder Grafikkarte, nicht nur bei AMD. Er rechnet das 3D-Bild in kleinerer Auflösung und
baut daraus über mehrere Bilder ein scharfes Bild in voller Auflösung.

## Benutzen

- Projekteinstellung `rendering/scaling_3d/mode`: Eintrag **FSR 3.1 (Slow)** (Wert 7).
- Im Skript: `get_viewport().scaling_3d_mode = Viewport.SCALING_3D_MODE_FSR3`, dazu `scaling_3d_scale` unter 1,0
  (zum Beispiel 0,67 für „Qualität“ oder 0,5 für „Leistung“) und optional `fsr_sharpness`.
- Nur im Renderer **Forward+**. In Mobile und Compatibility fällt der Modus auf Bilinear zurück, wie FSR 2.
- Bestehende Projekte bleiben unverändert: der Standard ist weiterhin Bilinear, und wer FSR 2 gewählt hat, behält FSR 2.

## Ausschalten (2D-Spiele, kleinere Programmdatei)

Mit `scons fsr3=no` wird FSR 3.1 samt Shadern nicht in die Engine gebaut. Der Eintrag verschwindet aus der Liste, und ein
Projekt, das trotzdem Modus 7 verlangt, bekommt FSR 2 mit einer Warnung. Ein 2D-Spiel braucht den Modus ohnehin nicht, weil
er nur das 3D-Bild betrifft.

## Was geändert wurde

- `thirdparty/amd-fsr3/`: AMDs Quellen aus dem FidelityFX SDK v1.1.4 (MIT-Lizenz, siehe `COPYRIGHT.txt`) und zwei Patches
  (siehe `thirdparty/README.md`). Dieser Stand hat die Shader noch als GLSL; neuere Stände haben nur HLSL.
- `servers/rendering/renderer_rd/effects/fsr3.{h,cpp}`: Anbindung an Godots RenderingDevice (Ressourcen, Pipelines,
  Konstantenpuffer, Ausführung der Passes).
- Shader-Hüllen in `servers/rendering/renderer_rd/shaders/effects/fsr3/`.
- Neuer Enum-Wert `VIEWPORT_SCALING_3D_MODE_FSR3 = 7`, die Anbindung in `_render_3d_upscaling` ist ein eigener Zweig neben FSR 2.

## Grenzen

- Nur auf Lavapipe (Software-Vulkan) geprüft, nicht auf einer echten Grafikkarte. Bei einem Testbild mit 50 % Auflösung
  liegt FSR 3.1 bei bewegter Kamera auf dem Niveau von FSR 2.2 und über Bilinear. Bildzeit, Verhalten auf AMD und NVIDIA
  und VR (ein gemeinsamer Kontext für beide Augen, wie bei FSR 2) sind offen und gehören auf den Test-PC.
- Godots eigene Anpassungen an FSR 2 sind in FSR 3 nur zum Teil übernommen: Bewegungsvektoren für ruhende Objekte werden aus
  der Tiefe abgeleitet (übernommen). Die Begrenzung der Reaktivitätsmaske auf 0,9 ist **nicht** übernommen, auch die
  Transparenz- und Kompositionsmaske gibt es noch nicht. Durchsichtige Flächen können daher mehr nachziehen als bei FSR 2.
- Keine Frame Generation und kein eigener Upscaler. Die Lanczos-Tabelle von AMD wird nicht benutzt: der Verlauf wird mit der
  Referenzvariante neu abgetastet (etwas teurer), weil die Tabellenvariante hier ein unscharfes Bild ergab.
- DLSS und XeSS sind nicht Teil davon.
