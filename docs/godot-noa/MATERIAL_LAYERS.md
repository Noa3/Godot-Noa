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
- Kosten: ein zusätzlicher Durchlauf pro Mesh mit Overlay. Gemessen auf Noas PC (RTX 3080, Szene mit 1500 Meshes): 0,38 bis 0,51 ms ohne Schichten, 1,03 bis 1,56 ms mit Schichten, also etwa +0,6 bis +1,1 ms. Die Schicht liest 3 Texturen dreifach (triplanar) plus Rauschen; wer sparen will, setzt das Overlay nur auf wichtige Meshes oder lässt die Normal- und ORM-Textur weg.
- Nichts ändert sich in bestehenden Projekten: ohne das Material passiert nichts. Weg aus dem Build mit `module_surface_layers_enabled=no`, oder von selbst, wenn das Build-Profil (PR 67) die Klasse nicht braucht.

## Test

`tests/surface_layers`, Argumente `--off`, `--world`, `--coverage=`, `--out=`. Geprüft mit Software-Vulkan und Software-OpenGL (Forward+, Mobile, Compatibility): Moos auf Kugeln (Texturen im Test selbst erzeugt), Deckung 0,5 und 0,8, Dreck am Boden einer Wand mit Höhengrenze, Objekt- und Weltraum. Nicht geprüft: echte GPU, Bildzeit, Vertexfarben-Maske, Metall in der ORM-Textur.

## Grenzen

- **Pfadverfolgung (Path Tracing):** Die Schicht erscheint dort nicht, das Bild ist mit und ohne Schichten gleich (PC-Test). Grund laut Quellcode: Die Pfadverfolgung nimmt nur das Basismaterial jedes Meshes in die Beschleunigungsstruktur (`rt_base_pass` ist nur für das erste Material gesetzt, `next_pass` und `material_overlay` bekommen es nicht), und mit einem Budget für Transparenzschichten über 0 (Standard 4, `rendering/pathtracing/max_transparency_layers`) wird die Raster-Überlagerung ausgelassen. Die Schicht als zusätzliche Geometrie aufzunehmen wäre nicht klein (gleiche Dreiecke wie die Fläche, ihr Vertex-Shader schiebt die Punkte, die Pfadverfolgung braucht dafür Vertex-Capture), deshalb ist das hier ein dokumentiertes Limit. **Behelf:** `rendering/pathtracing/max_transparency_layers = 0` stellt die Raster-Überlagerung wieder her. Beim Wetter (`SurfaceWeather`) ist das auf der RTX 3080 gemessen (Nässe und Schnee erscheinen, Unterschied wie im Raster); für die Schichten ist es noch nicht gemessen, es nutzt denselben Weg. Der Pfadverfolgungs-Thread arbeitet an der eigentlichen Lösung (Flächen ohne `rt_base_pass` rastern und über das Bild legen); dieser Absatz wird dann zu „behoben“. Bis dahin: wer die Schicht in der Pfadverfolgung braucht, bäckt sie in die Albedo-Textur des Meshes.
- Keine Höhenverschiebung (Moos hat keine Dicke) und kein Parallax.
- Die Schicht wirft keine eigenen Schatten.
- Die Normalmap des Materials darunter wird nicht berücksichtigt, die Schicht folgt der Form des Meshes.
- Die Kante nutzt die Helligkeit der Albedo-Textur als Höhe (`height_blend`), keine eigene Höhenkarte.
