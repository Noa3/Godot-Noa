# Schattenkarten in Spatial-Shadern lesen

Volumen-Shader (Nebelzonen, Lichtkegel) brauchen den Schatten eines Lichts an **einem beliebigen Punkt** im Raum, nicht nur
auf einer Oberfläche. Dafür gibt es sechs kleine Funktionen in `fragment()` von Spatial-Shadern (auch in eigenen Hilfsfunktionen
benutzbar). Sie lesen nur, was der Renderer schon hochgeladen hat; Schattenpass und Atlasverwaltung bleiben unverändert.

| Funktion | Rückgabe |
|---|---|
| `int shadow_find_directional(vec3 to_light)` | Index des Richtungslichts, dessen Richtung zum Licht der angegebenen am nächsten kommt (mindestens cos 0,99), sonst -1 |
| `int shadow_find_omni(vec3 position)` | Index des Omni-Lichts, das am nächsten an `position` sitzt (höchstens 0,5 m), sonst -1 |
| `int shadow_find_spot(vec3 position)` | dasselbe für Spot-Lichter |
| `float shadow_directional(int light, vec3 position)` | 0 = im Schatten, 1 = beleuchtet |
| `float shadow_omni(int light, vec3 position)` | dito |
| `float shadow_spot(int light, vec3 position)` | dito |

Alle Positionen und Richtungen im **View-Space** (der Raum von `VERTEX` in `fragment()`). Ein Licht ohne Schatten, ein Index
-1 oder eine Szene ohne Schatten ergibt 1,0. Die Suche läuft einmal pro Pixel (Schleife über die Lichter dieses Bilds), die Abfrage
pro Schritt ist eine einzige Schattenkarten-Lesung.

## Wie

- Gemeinsamer Code in `servers/rendering/renderer_rd/shaders/scene_forward_shadow_probe_inc.glsl`, eingebunden vor `#GLOBALS`
  im Fragment-Teil von Forward+ (`scene_forward_clustered.glsl`) und Mobile (`scene_forward_mobile.glsl`). Der Code steht
  außerhalb der Beleuchtungs-Includes, deshalb geht es auch in `unshaded`-Shadern.
- Sonne: die Splits, Matrizen, Bias und Fade, die die Lichtinstanz für dieses Bild geliefert hat (`shadow_split_offsets`,
  `shadow_matrix1..4`, `shadow_bias`, `fade_from/to`). Nichts wird selbst berechnet, deshalb stimmt es auch, wenn ferne Splits
  gestaffelt aktualisiert werden.
- Omni (Doppelparaboloid) und Spot: `shadow_matrix`, `atlas_rect`, `shadow_bias`, `inv_radius` des Lichts, ein Tiefenvergleich ohne Weichzeichnung.
- Die Anzahl der Omni- und Spot-Lichter steht jetzt im bisher ungenutzten Füllfeld der Szenendaten (`light_counts`, unten Omni,
  oben Spot).
- Namen im Compiler: `shader_types.cpp` (Stage-Funktionen von `fragment`) und `renames` in den beiden Szenen-Shadern.

## Grenzen

- Nur Forward+ und Mobile. In Compatibility gibt es die Funktionen nicht (ein Shader muss sie hinter
  `#if CURRENT_RENDERER != RENDERER_COMPATIBILITY` benutzen und dort etwas anderes tun).
- Ein Licht, das für dieses Bild nicht in den Lichterlisten steht (außerhalb der Sicht, Obergrenze), wird nicht gefunden (-1,
  also unverschattet).
- Harte Schatten, keine weiche Kante und keine Penumbra. Für Nebel genügt das, für Oberflächen gibt es die normale Beleuchtung.
