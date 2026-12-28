# Burley-Diffus: Energie (Punkt 7)

Befund aus [MATERIAL_CHECKS.md](MATERIAL_CHECKS.md), Punkt 7: Der Standard-Diffusmodus `DIFFUSE_BURLEY` (Disney, `fd90 = 0,5 + 2·Rauheit·cos²(L,H)`) ist nicht renormalisiert. Eine weiße, raue Fläche gibt mehr Licht zurück, als sie bekommt, vor allem am Rand der Silhouette.

## Messung

`tests/burley_energy`: Weiße, nichtmetallische Flächen ohne Spekular werden von **einer** Richtungslichtquelle zur Zeit beleuchtet, aus 600 Richtungen gleichmäßig über die Kugel (Fibonacci). Je Fläche werden die Pixelwerte mit ihrem Raumwinkel summiert, das ist die Albedo für den Blickwinkel der Kamera. Eine Lambert-Fläche mit gleicher Neigung (Albedo genau 1) ist die Einheit. Ausgegeben wird die Albedo des Burley-Terms, Zeilen = Rauheit, Spalten = NdotV.

```
godot --path tests/burley_energy --rendering-method forward_plus --rendering-driver vulkan -- --lights=600
godot --path tests/burley_energy --rendering-method mobile       --rendering-driver vulkan -- --lights=600
godot --path tests/burley_energy --rendering-method gl_compatibility --rendering-driver opengl3 -- --lights=600
```

Einstellung ein: `rendering/shading/burley_diffuse/energy_conserving=true` unter `[rendering]` in `project.godot`. `--lambert` benutzt Lambert statt Burley und muss überall 1,000 ausgeben (Probe des Messaufbaus).

Messwerte (Software-Renderer, alle drei Renderer stimmen auf ±0,003 überein, hier Forward+):

| Rauheit | aus: NdotV 1,0 | 0,4 | 0,1 | 0,05 | ein: 1,0 | 0,4 | 0,1 | 0,05 |
|---|---|---|---|---|---|---|---|---|
| 0,25 | 0,991 | 0,975 | 0,847 | 0,790 | 0,988 | 0,970 | 0,838 | 0,782 |
| 0,5 | 1,006 | 1,013 | 1,022 | 1,015 | 0,997 | 0,991 | 0,966 | 0,951 |
| 0,75 | 1,021 | 1,051 | 1,204 | 1,248 | 1,001 | 1,001 | 1,020 | 1,023 |
| 1,0 | 1,036 | 1,089 | 1,392 | 1,488 | 1,001 | 0,999 | 0,988 | 0,987 |

Der größte Wert sinkt von 1,488 auf 1,023. Die Zahlen 1,04 und 1,38 aus dem Befund (Rauheit 1, frontal und NdotV 0,1) stimmen.

## Änderung

Der Burley-Term wird mit einem Faktor `1 / (1 + Überschuss(Rauheit, NdotV))` multipliziert. Der Überschuss ist die numerisch berechnete Albedo minus 1, angenähert durch ein Polynom in Rauheit und `1 − NdotV` (`tests/burley_energy/fit_burley.py`, Koeffizienten in `burley_energy_factor()` in `scene_forward_lights_inc.glsl` und `scene.glsl`). Wo die Albedo unter 1 liegt (glatte Flächen, Rauheit 0,25: bis 0,79 am Rand, das ist die ursprüngliche Verdunkelung des Modells), bleibt sie unverändert, es wird nur Überschuss entfernt. Der Faktor hängt nur von Blickwinkel und Rauheit ab, kostet ein Polynom je Licht und gilt in Forward+, Mobile und Compatibility gleich.

Nicht geändert: indirektes Licht (Ambient, Lightmaps) ist Lambert, die anderen Diffusmodi und das SSS-Wrap-Licht ändern sich nicht.

Eingeschaltet über `rendering/shading/burley_diffuse/energy_conserving`: aus bei bestehenden Projekten (sie sehen aus wie vorher), an bei neuen Projekten (`EditorNode::get_initial_settings()`). Neustart nötig.

## Verworfen

Die Frostbite-Variante (Lagarde 2014: `fd90 = 0,5·Rauheit + 2·Rauheit·cos²`, mal `lerp(1, 1/1,51, Rauheit)`) hat bei Rauheit 1 nur 0,69 Albedo frontal und würde jede raue Fläche sichtbar dunkler machen. Der Überschuss-Faktor lässt alles, was nicht zu hell war, wie es ist.

## Restfehler

Die Näherung liegt bis 2,3 % über 1 (Rauheit 0,75, NdotV 0,05) und bis 1,5 % darunter (Rauheit 1). Die Messung selbst hat durch die 8-Bit-Pixel etwa ±0,003.
