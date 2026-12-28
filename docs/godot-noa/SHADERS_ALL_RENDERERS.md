# Godot-Noa: Shader schreiben, die in allen drei Renderern gleich aussehen

Forward+, Mobile und Compatibility sollen dasselbe Bild zeigen. Bei Shadern, die wir selbst schreiben (Materialtypen, Pakete, Module), ist das mehrfach schiefgegangen (Haar, Sheen, Haut-Kappen, Himmel). Immer dieselbe Ursache: **Compatibility rechnet im sRGB-Raum, Forward+ und Mobile rechnen linear.** Diese Seite sagt, was das für einen Shader heißt, und wie man es prüft.

## Was Compatibility anders macht (gemessen)

Messung mit `tests/compat_srgb_probe` (ein Quad je Konstrukt, `unshaded`, Mittelwert in linearem Licht; Cloud, Software-Vulkan/GL):

| Konstrukt im Shader | Forward+ | Mobile | Compat | Folge |
|---|---|---|---|---|
| `uniform vec4 c : source_color` = 0,5 -> `ALBEDO` | 0,212 | 0,212 | 0,216 | gleich |
| `uniform vec3 c` (ohne `source_color`) = 0,2 -> `ALBEDO` | 0,202 | 0,198 | **0,032** | lineare Zahl wird als sRGB gelesen |
| Textur mit `source_color` -> `ALBEDO` | 0,216 | 0,216 | 0,216 | gleich |
| Textur ohne `source_color` (Wert 0,5) -> `ALBEDO` | 0,503 | 0,503 | **0,216** | wie oben |
| `ALBEDO = vec3(0.8) * 0.5` (Skalar) | 0,402 | 0,397 | **0,133** | Faktor f wirkt wie f^2,2 |
| `EMISSION = vec3(0.2) * 2.0` | 0,402 | 0,397 | **0,133** | wie ALBEDO |
| `EMISSION = c.rgb` (`source_color`) | 0,212 | 0,212 | 0,216 | gleich |
| Vertexfarbe `COLOR.rgb` (0,5) -> `ALBEDO` | 0,497 | 0,497 | **0,212** | Zahl wird als sRGB gelesen |
| Alpha 0,5, Schwarz über Weiß | 0,503 | 0,503 | **0,212** | Mischen im sRGB-Raum: schwarze Schicht mit Alpha a behält (1-a)^2,2 |
| `hint_screen_texture` * 0,5 (Weiß dahinter) | 0,503 | 0,503 | **0,216** | Bildschirmtextur enthält sRGB-Werte |
| Himmel-Shader `COLOR` | linear | linear | sRGB | siehe `AtmosphereSkyMaterial` (Fixup am Ende) |

Merksatz: **In Compatibility ist alles, was ein Shader als Farbe schreibt oder liest (ALBEDO, EMISSION, COLOR, Bildschirmtextur, Himmel, Alpha-Mischung), ein sRGB-Wert. Nur die Eingänge der `light()`-Funktion und eingebaute Lichtfarben (BACKLIGHT, RIM_TINT, SSS-Farben) sind linear.** Reine Produkte zweier sRGB-Farben stimmen (a^2,2 * b^2,2 = (a*b)^2,2), alles andere nicht: Skalare, Summen, `mix`, Schwellen, Maskenwerte.

## Regeln

1. **Farben als `source_color` deklarieren** (Uniform und Textur). Dann sind `ALBEDO = tex * farbe` und `EMISSION = farbe` überall gleich.
2. **Skalare Faktoren auf ALBEDO/EMISSION** (Helligkeit, Abdunklung, Energie, Variation) in Compat mit `pow(f, 1.0 / 2.2)` umrechnen. Beispiel: `ALBEDO *= 1.0 - dunkel` wird in Compat zu `ALBEDO *= pow(1.0 - dunkel, 1.0 / 2.2)`. Für Faktoren über 1 genauso.
3. **Lineare Literale und selbst berechnete Farben** (Dünnschicht, Streulicht, Nebelfarbe aus Physik) vor `ALBEDO`/`EMISSION`/`COLOR` in Compat nach sRGB kodieren (`noa_encode`, unten).
4. **Eingebaute Lichtfarben** (`BACKLIGHT`, `RIM_TINT`-Farbe, `SSS_TRANSMITTANCE_COLOR`) sind in allen Renderern linear. Eine `source_color`-Uniform dafür in Compat erst dekodieren (`noa_decode`). `BACKLIGHT = ALBEDO * x` ist in Compat falsch, weil ALBEDO dort sRGB ist: Farbe aus der Quelle rechnen und dekodieren.
5. **Schwarze (oder sehr dunkle) Alpha-Schichten** (Nässe, Reifenspuren, Schmutz): Alpha in Compat mit `1.0 - pow(1.0 - a, 1.0 / 2.2)` anheben, dann bleibt (1-a) des Untergrunds übrig wie in Forward+. Farbige Schichten mischen in Compat anders (Kanten), das ist eine Renderergrenze; nur Deckkraft nahe 1 oder Schwarz lässt sich genau angleichen.
6. **Bildschirmtextur**: wer mit ihr rechnet (Wasser, Brechung), dekodiert nach dem Lesen und kodiert vor dem Schreiben, oder multipliziert nur mit `source_color`-Farben.
7. **Masken und Schwellen aus Texturwerten** (Helligkeit einer `source_color`-Textur - 0,5 und so weiter): Compat liefert sRGB-Werte, Forward+ lineare. Masken aus Datentexturen (ohne `source_color`) ziehen, oder in Compat vor dem Vergleich dekodieren.
8. **Vertexfarbe**: einmal festlegen, welcher Raum gemeint ist, und es dokumentieren. Unsere Ribbons lesen sie als sRGB (so, wie der Entwickler die Color eingibt) und dekodieren in Forward+/Mobile (`ribbon_vertex_color` in Spline Kit). Upstream (`StandardMaterial3D`, Trail3D) lässt sie roh, das bleibt so.
9. **Shader ohne Vorverarbeitung**: Code, den ein Modul direkt mit `RenderingServer::shader_set_code` setzt (SurfaceLayerMaterial, Himmel von AtmosphereSkyMaterial), läuft nicht durch den Shader-Präprozessor, `#if` geht dort nicht ("Unknown character #"). Dort die Compat-Zeile aus C++ einsetzen (Platzhalter im Shadercode, `OS::get_singleton()->get_current_rendering_method() == "gl_compatibility"`). Shader aus einer `Shader`-Ressource (ShaderMaterial, `ShaderPresetMaterial`) haben `#if`.
10. **Teilweise Deckkraft farbiger Schichten** (Alpha 0 bis 1 über beliebigem Untergrund) lässt sich in Compatibility nicht pauschal angleichen, weil das Ergebnis vom Untergrund abhängt (helle Schicht mit Alpha 0,085 über dunklem Boden: Forward+ 0,0423, Compat 0,0214). Das ist eine Renderergrenze; nur schwarze Schichten (Regel 5) und volle Deckkraft stimmen.
11. **Immer ein Test**: ein Konstrukt, das Sie neu einbauen, mit `tests/compat_srgb_probe` oder mit einer eigenen Szene in den drei Renderern messen (unten).

## Bausteine zum Einkopieren (Spatial-Shader)

```glsl
// linear -> Wert für ALBEDO / EMISSION / COLOR (in Forward+ und Mobile unverändert)
vec3 noa_encode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(vec3(1.055) * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - vec3(0.055), c * 12.92, lessThan(c, vec3(0.0031308)));
#else
	return c;
#endif
}
// source_color-Uniform -> lineare Zahl für BACKLIGHT, SSS_* und Rechnungen in light() (Compat: Uniform ist sRGB)
vec3 noa_decode(vec3 c) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return mix(pow((c + vec3(0.055)) / 1.055, vec3(2.4)), c / 12.92, lessThan(c, vec3(0.04045)));
#else
	return c;
#endif
}
// Faktor (Helligkeit, Abdunklung), der auf ALBEDO/EMISSION multipliziert wird
float noa_factor(float f) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return pow(max(f, 0.0), 1.0 / 2.2);
#else
	return f;
#endif
}
// Deckkraft einer schwarzen Schicht (Nässe, Spuren), damit der Untergrund (1 - a) behält
float noa_dark_alpha(float a) {
#if CURRENT_RENDERER == RENDERER_COMPATIBILITY
	return 1.0 - pow(max(1.0 - a, 0.0), 1.0 / 2.2);
#else
	return a;
#endif
}
```

`CURRENT_RENDERER == RENDERER_COMPATIBILITY` ist eine Vorverarbeitungs-Konstante der Spatial-Shader. Die vier Funktionen liegen auch als Datei `tests/compat_srgb_probe/noa_srgb.gdshaderinc` vor (in das Projekt kopieren und mit `#include` einbinden); `example_encoded.gdshader` und `example_dark_layer.gdshader` im selben Ordner zeigen sie in Benutzung und melden `ok` in allen drei Renderern (Cloud: 0,0999/0,1500/0,0497 gegen Compat 0,1022/0,1529/0,0529; schwarze Schicht Alpha 0,7 behält 0,3005 gegen 0,2961). Die Laufzeit-Konstante `OUTPUT_IS_SRGB` (true in Compat) tut dasselbe, auch in Visual-Shader-Knoten; nur in `#if` hilft sie nicht.

## Prüfen: tests/compat_srgb_probe

```bash
# alle eingebauten Konstrukte, Tabelle Forward+ / Mobile / Compat, Exit-Code 1 bei Abweichung
tests/compat_srgb_probe/run_all.sh bin/godot.linuxbsd.template_debug.x86_64
# eigener Shader (Datei), Parameter und Hintergrund frei
tests/compat_srgb_probe/run_all.sh bin/godot... -- --shader=mein.gdshader --param=farbe=0.5,0.5,0.5 --param=staerke=0.4 --backdrop=0.5 --light
```

`DIFF(compat)` heißt: der Mittelwert des Quads weicht in Compat um mehr als 8 % (oder 0,004) von Forward+ ab (`TOL=0.05` ändert die Schwelle). `--param=name=@grey` setzt eine mittelgraue Textur, `--light` stellt ein Richtungslicht dazu (für Shader mit `light()`). Für Objekte mit Mesh (Haut, Auge) bleibt der Weg der Materialtests (`tests/eye_lids`, `tests/sheen_cloth` usw.): dieselbe Szene in den drei Renderern, Zahlen vergleichen. Cloud-Zahlen sind Software-Rendering, die Prüfung auf dem PC ersetzt sie nicht, aber die Unterschiede zwischen den Renderern sind dort dieselben.

## Bitte prüfen: offene Zweige (nicht verändert)

Diese Shader stehen auf dem Integrationszweig `claude/integration-rendering-1` (PR 474), nicht auf master. Die Liste ist aus dem Code und der Tabelle oben gelesen, nicht gerendert. Zeilen beziehen sich auf den Zweig.

| Datei und Zeile | Befund | Wirkung in Compat |
|---|---|---|
| `modules/water/bb_water.cpp` 161-162 | `EMISSION = scene * transmittance * (1 - foam)`: `transmittance = exp(-seen/clarity * vec3(1, .45, .25))` ist ein Faktor | Wasser tiefer/dunkler und bläulicher als in Forward+ (Faktor^2,2); `noa_factor` je Kanal |
| `bb_water.cpp` 144-145 | `deep_color * 0.3`, `scene * 0.35` (von unten gesehen) | wie oben, zu dunkel |
| `bb_water.cpp` 159 | `col * fade` mit Skalar `fade` auf ALBEDO | Flachwasser-Albedo zu schwach |
| `bb_water.cpp` 194-195 | Overlay-Nebel `ALBEDO = fog_color`, `ALPHA = 1 - exp(-d * density)`: Alpha-Mischung | Unterwassernebel schwächer als in Forward+ (bei Alpha a: Quelle (1-a)^2,2) |
| `modules/terrain/bb_terrain.cpp` 172 | `ALBEDO = albedo * macro` (Skalar um 1) | Makro-Helligkeitsschwankung 2,2-fach stärker |
| `modules/fog_zones/fog_zone_3d.cpp` 345-346 | `ALBEDO = scatter / raw` ist eine lineare Rechnung, kein Kodieren | Nebelfarbe zu dunkel/gesättigt; vgl. Kodierung in `smoke_cloud_3d.cpp` 358 |
| `modules/light_beams/light_beam_3d.cpp` 309 | `ALBEDO = beam_color * sum / length` (Skalar, lineare Rechnung) | Strahl zu dunkel (Skalar^2,2); kodieren |
| `modules/smoke_clouds/smoke_cloud_3d.cpp` 358-360 | kodiert bereits (`smoke_out`) | in Ordnung; nur die Alpha-Mischung (`ALPHA = raw_alpha`) mischt in Compat im sRGB-Raum |
| `modules/terrain/bb_terrain_foliage.cpp` 68 | `ALBEDO = c.rgb` aus Textur | in Ordnung, wenn die Textur `source_color` ist |
