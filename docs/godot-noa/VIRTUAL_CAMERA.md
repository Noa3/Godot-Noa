# Virtual Cameras (Modul `virtual_camera`)

Abschaltbar mit `module_virtual_camera_enabled=no` (braucht 3D). Gegenstück zu Unitys Cinemachine, nur nach dem dokumentierten Konzept gebaut.

- **VirtualCamera3D**: eine Kameraposition mit Linse, die selbst nicht rendert. `priority`, `active`, `follow` (+ `follow_offset`, `follow_damping`), `look_at_target` (+ `look_at_offset`, `dead_zone` in Grad, `aim_damping`), `fov`, `blend_time`/`blend_style`, `shake(strength, duration)` und Dauerrauschen (`noise_amplitude`). Ohne Follow/Look-At gilt die Transformation des Nodes.
- **CameraBrain3D**: auf der Camera3D (oder `camera` setzen). Nimmt die aktive virtuelle Kamera mit der höchsten Priorität (bei Gleichstand die zuletzt aktivierte) und schreibt Transform und FOV in die echte Kamera. Wechselt die Wahl, wird mit `default_blend_time`/`default_blend_style` (oder den Werten der Zielkamera) geblendet; das erste Bild ist ein Schnitt. Signal `camera_changed`.
- Reihenfolge pro Frame: gefolgte Nodes (Priorität 0), virtuelle Kameras (900), Brain (1000). Im Editor läuft nichts.
- `camera_blend.h` enthält die gemeinsame Mathematik (Blend-Kurven, bildratenunabhängige Dämpfung, Rauschen) für eine spätere 2D-Variante.

Noch nicht: Editor-Gizmos und Vorschau, 2D, mehrere Brains mit Kanälen, Kamera-Zonen/Trigger, Orbit- und Schienen-Körper. Test: `--test --test-case="*VirtualCamera*"`; wie es sich anfühlt (Dämpfung, Blend-Kurven, Rütteln) muss am PC probiert werden.

## Pixel Perfect (2D)

`PixelPerfectCamera2D` (Gegenstück zu Unitys 2D Pixel Perfect): als Kind der `Camera2D` (oder `camera` setzen). Setzt den Zoom auf die größte
ganze Zahl, bei der `reference_resolution` (Standard 320×180) noch ins Fenster passt (nie unter 1), und rundet die Kameraposition auf ganze
Bildschirmpixel (`integer_zoom`, `snap_position`, `enabled`). Läuft nach Skripten und Kamera-Brains (Priorität 1100) und merkt sich die
ungerundete Position, daher kein Wegdriften und kein Konflikt mit Folgen, Rütteln oder eigenen Skripten. Funktioniert mit einer normalen
`Camera2D`, ohne virtuelle Kameras. Das Modul baut jetzt auch mit `disable_3d` (nur diese Klasse) und lässt sich mit `disable_2d` auf 3D
beschränken. Test: `--test --test-case="*PixelPerfect*"`; das Aussehen der Pixel (kein Flimmern beim Scrollen) muss am PC angesehen werden.
