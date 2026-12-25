# Materialschichten (SurfaceLayerMaterial)

Eine Schicht wie Moos, Dreck, Staub oder Schnee, die über ein Material gelegt wird. Wo sie liegt, bestimmen die Richtung der Fläche (zum Beispiel nach oben), Rauschen, eine Höhengrenze und optional die Vertexfarbe. So bekommen Steine, Mauern und Felsen ohne eigene Texturen den Look von gescannten, verwitterten Oberflächen.

## Benutzen

1. Auf dem Mesh `material_overlay` auf ein neues `SurfaceLayerMaterial` setzen. Das normale Material des Meshes bleibt, wie es ist (jedes Material oder jeder Shader geht).
2. Schicht einstellen: Farbe und Texturen (Albedo, Normal, ORM), `direction` (Standard: nach oben), `coverage` (wie viel bedeckt ist), `noise_strength` für einen unregelmäßigen Rand.
3. Dreck nur unten an Wänden: `height_mode = Below`, `height_base` auf den Boden, `height_range` als Auslauf.
4. Das Material kann von vielen Meshes geteilt werden. Mehrere Schichten übereinander: `next_pass` des Overlays.

## Wie es funktioniert

Die Texturen werden triplanar (von drei Seiten) aufgetragen, UVs sind nicht nötig. Standardmäßig liegen sie im Raum des Meshes und bewegen sich mit ihm, mit `world_space` laufen sie über mehrere Meshes durch. Die Schicht wird in einem zweiten Durchlauf über die Fläche geblendet.

- Läuft in Forward+, Mobile und Compatibility.
- Kosten: ein zusätzlicher Durchlauf pro Mesh mit Overlay.
- Nichts ändert sich in bestehenden Projekten: ohne das Material passiert nichts. Weg aus dem Build mit `module_surface_layers_enabled=no`, oder von selbst, wenn das Build-Profil (PR 67) die Klasse nicht braucht.

## Test

`tests/surface_layers`, Argumente `--off`, `--world`, `--coverage=`, `--out=`. Geprüft mit Software-Vulkan und Software-OpenGL (Forward+, Mobile, Compatibility): Moos auf Kugeln (Texturen im Test selbst erzeugt), Deckung 0,5 und 0,8, Dreck am Boden einer Wand mit Höhengrenze, Objekt- und Weltraum. Nicht geprüft: echte GPU, Bildzeit, Vertexfarben-Maske, Metall in der ORM-Textur.

## Grenzen

- Keine Höhenverschiebung (Moos hat keine Dicke) und kein Parallax.
- Die Schicht wirft keine eigenen Schatten.
- Die Normalmap des Materials darunter wird nicht berücksichtigt, die Schicht folgt der Form des Meshes.
- Die Kante nutzt die Helligkeit der Albedo-Textur als Höhe (`height_blend`), keine eigene Höhenkarte.
