# Flächenlichter und eigene `light()`-Funktionen

## Befund

Eine eigene `light()`-Funktion in einem Spatial-Shader wird für `AreaLight3D` **nicht** aufgerufen, außer der Shader benutzt eines der Flächenlicht-Built-ins (`LIGHT_IS_AREA`, `LIGHT_AREA_DIFFUSE_MULTIPLIER`, `LIGHT_AREA_SPECULAR_MULTIPLIER`, `LIGHT_AREA_SOLID_ANGLE`). Ohne sie nimmt die Engine für Flächenlichter den Standardpfad (LTC-Lambert mal `ALBEDO` plus LTC-Glanz), und alles, was `light()` schreibt, fehlt: Glanzlappen, Streuterme, Verdeckung über `ATTENUATION`. Das ist das Verhalten von Upstream (`#if defined(LIGHT_CODE_USED) && defined(AREA_LIGHT_CODE_USED)` in `scene_forward_lights_inc.glsl`, im Merge von Upstream übernommen), kein Fehler der Fork. Richtungs-, Omni- und Spotlichter rufen `light()` immer auf.

Folge im Alter-Mann-Benchmark: die Szene hat nur Flächenlichter, deshalb waren `scatter`, `primary_strength`, `occlusion_strength` und alle anderen Parameter aus `light()` des `StrandHairMaterial` ohne Wirkung; der Bart war reines Lambert.

## Welche Materialien der Fork betroffen waren

| Material | `light()` | Zustand |
|---|---|---|
| `StrandHairMaterial` | ja | betroffen, jetzt mit Flächenlicht-Pfad |
| `SheenMaterial` | ja | betroffen, jetzt mit Flächenlicht-Pfad |
| `SkinMaterial` (v1/v2, Schweiß), `TranslucentMaterial`, `IridescentMaterial`, `EyeMaterial`, `HairMaterial` (alt) | nein | nicht betroffen: nutzen Standardpfad, `BACKLIGHT`, `SSS_*`, Render-Modi |

## So schreibt man `light()` für Flächenlichter

Neu: `LIGHT_AREA_SOLID_ANGLE` (float): Raumwinkel in Steradiant, unter dem der schattierte Punkt das Flächenlicht sieht, 0 bei allen anderen Lichtern. Er wird nur berechnet, wenn der Shader ihn liest (Forward+, Mobile, Compatibility).

- `LIGHT` zeigt zum Mittelpunkt des Lichts und ist bei Flächenlichtern **nicht normiert**: `vec3 l = normalize(LIGHT);`.
- Die Formel für ein Punktlicht (`f * LIGHT_COLOR * ATTENUATION / PI` für Diffus, `brdf * LIGHT_COLOR * ATTENUATION` für Glanz) gilt für ein Flächenlicht mit der Intensität Strahldichte mal Raumwinkel: mit `LIGHT_IS_AREA ? LIGHT_AREA_SOLID_ANGLE : 1.0` multiplizieren (Diffus mit `/ PI`, wie bei Punktlichtern).
- Wer nur Lambert will: `LIGHT_AREA_DIFFUSE_MULTIPLIER` (Formfaktor, ersetzt `n_dot_l / PI`).
- **Große Lichter**: Lappen nur zum Mittelpunkt auszuwerten macht Glanzlichter zu scharf. Wenn die Glanzbreite eines Modells eine Gauß-Verteilung ist, die Breite um die Lichtgröße verbreitern: `sigma = 0.25 * sqrt(LIGHT_AREA_SOLID_ANGLE / PI)` (Standardabweichung der Lichtrichtung entlang der Strähne, halbiert durch `theta_h = (theta_i + theta_o) / 2`), `breite' = sqrt(breite^2 + sigma^2)`. Die Gauß-Dichte ist normiert, die Energie bleibt.

```glsl
void light() {
    vec3 l = normalize(LIGHT);
    float scale = LIGHT_IS_AREA ? LIGHT_AREA_SOLID_ANGLE : 1.0;
    DIFFUSE_LIGHT += max(dot(NORMAL, l), 0.0) * LIGHT_COLOR * ATTENUATION * scale / PI;
}
```

Ein Hinweis im Shader-Editor wurde nicht gebaut: der Editor weiß nicht, ob die Szene Flächenlichter hat, und die Warnung träfe jeden `light()`-Shader. Diese Seite ist der Ort für den Hinweis.

## Messung (`tests/hair_strands --scene=area`, Cloud)

Strähne, Licht 1,5 m entfernt, 40° seitlich und um theta geneigt; Quadrat von 0,5 bis 2 m Kantenlänge (Raumwinkel 0,11 bis 1,25 sr). Referenz: dasselbe Haarmodell in GDScript über 40 x 40 Punkte des Lichts gemittelt (Raumwinkel gewichtet), Einheiten mit einem Licht von 0,04 m kalibriert. Verhältnis gerendert / Referenz:

| Auswertung | Forward+ | Compat | Mobile |
|---|---|---|---|
| nur zum Mittelpunkt | 0,65 bis 1,05 | 0,65 bis 1,05 | 0,74 bis 1,06 |
| verbreitert (im Shader) | 1,00 bis 1,01 | 1,00 bis 1,02 | 0,97 bis 1,14 |

Das größte Licht (2 m, 1,25 sr) zeigt den Unterschied am deutlichsten: Mittelpunkt allein 0,65 bis 0,77 der Referenz bei Neigung 0 und 15 Grad, verbreitert 1,00. Die Verbreiterung ist die einfache Lösung; ein repräsentativer Punkt wurde nicht gebaut, weil sie schon innerhalb von 2 % an der Referenz liegt (Forward+ und Compat). Mobile liegt bei großen Lichtern bis 14 % darüber: sein Flächenlicht-Standardpfad (Dämpfung, Raumwinkel) weicht dort selbst von Forward+ ab, das ist nicht die Verbreiterung.

Grenzen: Compat hat keine Flächenlicht-Schatten; Flächenlicht-Texturen (`area_texture`) werden vom Haar wie ein gleichmäßiges Licht behandelt; der Pfadverfolger kennt `light()` ohnehin nicht (siehe `RAYTRACING.md`).
