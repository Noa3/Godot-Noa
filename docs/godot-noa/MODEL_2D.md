# Model2D: 3D-Modelle in 2D-Szenen

Modul `model_2d` (abschaltbar: `module_model_2d_enabled=no`), Node `Model2D` (ein Node2D).

Ein 3D-Modell (`model`, eine PackedScene mit Node3D-Wurzel) wird mit einer eigenen Kamera in einen versteckten SubViewport mit transparentem Hintergrund gezeichnet und als normales 2D-Bild gezeigt.

- **Automatische Größe**: aus Modellgrenzen, `camera_rotation` und `pixels_per_unit` (Standard 64) berechnet, plus `padding`. Der Ursprung des Modells liegt auf der Position des Nodes (Figur steht auf dem Node).
- **Sortierung wie ein Sprite**: `z_index`, Y-Sort und Baumreihenfolge gelten.
- **Licht**: Light2D beleuchtet das Bild wie einen Sprite; das Modell selbst wird von einem eingebauten Richtungslicht und Umgebungsfarbe beleuchtet (`use_default_light`, `ambient_color`), es sieht die 3D-Szene des Spiels nicht.
- Kamera: orthogonal, Standard isometrisch (-35.264°, 45°, 0).

## Kosten

Jedes Model2D hat einen eigenen Viewport: Bildgröße x 4 Byte Farbe + 4 Byte Tiefe, mal die Zahl der Antialiasing-Proben (`get_estimated_memory_bytes()`; 128x128 mit 4x MSAA = 512 KB), und pro Aktualisierung einen 3D-Durchgang.

`update_mode`:
- *Always*: jedes Bild.
- *When Visible* (Standard): jedes Bild, solange der Node sichtbar ist.
- *On Change*: einmal nach einer Änderung oder `request_update()`, dazwischen kostenlos; für viele stehende Modelle gedacht.

## Noch nicht

Schatten des Modells im 2D-Licht (Stufe 2, über einen LightOccluder aus der Silhouette), Perspektivkamera. Test ohne Rendering: `--test --test-case="*Model2D*"`. Wie es aussieht (Kanten, Beleuchtung, Sortierung mit Sprites) muss am PC angesehen werden.
