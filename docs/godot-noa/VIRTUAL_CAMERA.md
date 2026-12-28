# Virtual Cameras (Modul `virtual_camera`)

Abschaltbar mit `module_virtual_camera_enabled=no` (braucht 3D). Gegenstück zu Unitys Cinemachine, nur nach dem dokumentierten Konzept gebaut.

- **VirtualCamera3D**: eine Kameraposition mit Linse, die selbst nicht rendert. `priority`, `active`, `follow` (+ `follow_offset`, `follow_damping`), `look_at_target` (+ `look_at_offset`, `dead_zone` in Grad, `aim_damping`), `fov`, `blend_time`/`blend_style`, `shake(strength, duration)` und Dauerrauschen (`noise_amplitude`). Ohne Follow/Look-At gilt die Transformation des Nodes.
- **CameraBrain3D**: auf der Camera3D (oder `camera` setzen). Nimmt die aktive virtuelle Kamera mit der höchsten Priorität (bei Gleichstand die zuletzt aktivierte) und schreibt Transform und FOV in die echte Kamera. Wechselt die Wahl, wird mit `default_blend_time`/`default_blend_style` (oder den Werten der Zielkamera) geblendet; das erste Bild ist ein Schnitt. Signal `camera_changed`.
- Reihenfolge pro Frame: gefolgte Nodes (Priorität 0), virtuelle Kameras (900), Brain (1000). Im Editor läuft nichts.
- `camera_blend.h` enthält die gemeinsame Mathematik (Blend-Kurven, bildratenunabhängige Dämpfung, Rauschen) auch für die 2D-Variante.

Noch nicht: Editor-Gizmos und Vorschau, 2D, mehrere Brains mit Kanälen, Kamera-Zonen/Trigger, Orbit- und Schienen-Körper. Test: `--test --test-case="*VirtualCamera*"`; wie es sich anfühlt (Dämpfung, Blend-Kurven, Rütteln) muss am PC probiert werden.

## Pixel Perfect (2D)

`PixelPerfectCamera2D` (Gegenstück zu Unitys 2D Pixel Perfect): als Kind der `Camera2D` (oder `camera` setzen). Setzt den Zoom auf die größte
ganze Zahl, bei der `reference_resolution` (Standard 320×180) noch ins Fenster passt (nie unter 1), und rundet die Kameraposition auf ganze
Bildschirmpixel (`integer_zoom`, `snap_position`, `enabled`). Läuft nach Skripten und Kamera-Brains (Priorität 1100) und merkt sich die
ungerundete Position, daher kein Wegdriften und kein Konflikt mit Folgen, Rütteln oder eigenen Skripten. Funktioniert mit einer normalen
`Camera2D`, ohne virtuelle Kameras. Das Modul baut jetzt auch mit `disable_3d` (nur diese Klasse) und lässt sich mit `disable_2d` auf 3D
beschränken. Test: `--test --test-case="*PixelPerfect*"`; das Aussehen der Pixel (kein Flimmern beim Scrollen) muss am PC angesehen werden.

## Virtuelle 2D-Kameras

`VirtualCamera2D` (Node2D) und `CameraBrain2D` sind das 2D-Gegenstück zu den 3D-Klassen, mit derselben Mathematik (`camera_blend.h`) und denselben Regeln: Das Brain sitzt auf der `Camera2D` (oder `camera` setzen), nimmt die aktive virtuelle Kamera mit der höchsten Priorität und schreibt Position und Zoom in die echte Kamera. Wechselt die Wahl, wird geblendet (Position nach Kurve, Zoom auf einer Log-Skala, damit 1 auf 4 so gleichmäßig wirkt wie 4 auf 16); das erste Bild ist ein Schnitt. Signal `camera_changed`.

Die virtuelle Kamera kann:

- **Folgen** (`follow`, `follow_offset`, `follow_damping` als Zeitkonstante, bildratenunabhängig).
- **Totzone** (`dead_zone`, halbe Breite/Höhe in Pixeln): das Ziel darf sich darin frei bewegen, die Kamera zieht erst nach, wenn es den Rand verlässt.
- **Vorausschau** (`look_ahead_time`, `look_ahead_smoothing`): zielt um Geschwindigkeit mal Zeit vor das Ziel.
- **Begrenzen** (`confine_enabled`, `confine_rect`): der sichtbare Ausschnitt (Fenstergröße geteilt durch `zoom`) verlässt das Rechteck nie; ist der Ausschnitt größer als das Rechteck, liegt die Kamera in dessen Mitte (Gegenstück zu Cinemachine Confiner 2D).
- **Zoom** (`zoom`, eine Zahl), eigene Blend-Zeit und -Kurve, **Rütteln** (`shake(strength, duration)`, Stärke in Pixeln) und Dauerrauschen (`noise_amplitude`).

Reihenfolge pro Frame: gefolgte Nodes (0), virtuelle Kameras (900), Brain (1000), `PixelPerfectCamera2D` (1100). Mit Pixel Perfect darunter wird die Brain-Position danach auf ganze Bildschirmpixel gerundet, ohne zu driften. Hinweise:

- Die eigene Positionsglättung der `Camera2D` ausschalten, das Brain glättet selbst.
- Pixel Perfect setzt den Zoom auf eine ganze Zahl und überschreibt damit den `zoom` der virtuellen Kamera. Für die Begrenzung dann denselben ganzzahligen Zoom in `zoom` eintragen oder `integer_zoom` ausschalten.
- Kein Gizmo und keine Vorschau im Editor, kein Kamera-Wechsel durch Trigger-Zonen (siehe "Noch nicht" oben).

Test: `tools/godot-noa/tests/camera_2d` (`godot --headless --fixed-fps 60 --path ...`, druckt `RESULT PASS`), prüft Follow, Totzone, Dämpfung (63 % nach einer Zeitkonstante), Vorausschau, Begrenzung, Blend (Position, Zoom), Schnitt, Rütteln und die Kombination mit Pixel Perfect. Wie es sich anfühlt, muss am PC probiert werden.
