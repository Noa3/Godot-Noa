# Compatibility: Schatten werfende Lichter zu hell

## Befund

Im Compatibility-Renderer ist eine Fläche unter einem Licht mit Schatten heller als in Forward+ und Mobile (Beispiel: graue Ebene, eine Sonne mit Schatten: Grünkanal 0,79 statt 0,68).

## Ursache (im Code bestätigt)

Compatibility rendert direkt in einen sRGB-kodierten 8-Bit-Puffer. Der Fragment-Shader (`drivers/gles3/shaders/scene.glsl`) rechnet das Basis-Licht (Umgebung, Lichter ohne Schatten) in linearem Raum, wendet Belichtung und Tonemapper an und **kodiert es nach sRGB**. Licht mit Schatten (jede Sonne mit Schatten, Omni und Spot mit Schatten) wird als "additiver Durchgang" berechnet, **einzeln nach sRGB kodiert** und auf den schon kodierten Wert addiert (`frag_color.rgb += additive_light_color`). Die Summe zweier sRGB-Werte ist größer als der sRGB-Wert der Summe, also zu hell. Der Fehler wächst mit dem Anteil des Schattenlichts, Nebel verschlimmert ihn (der Nebelanteil wird getrennt gemischt).

Der erste additive Durchgang läuft im selben Shader-Aufruf wie das Basis-Licht (Durchgang 0), weitere Schattenlichter sind eigene Zeichenaufrufe mit Blend-Add auf den schon kodierten Puffer.

## Gemessen (Software-OpenGL und Software-Vulkan, graue Ebene, Mittelpixel, Grünkanal)

| Fall | Forward+ | Compat aus | Compat an (neu) |
|---|---|---|---|
| 1 Sonne ohne Schatten | 0,675 | 0,675 | 0,675 |
| 1 Sonne mit Schatten | 0,675 | 0,792 | **0,675** |
| 1 Omni mit Schatten | 0,424 | 0,529 | **0,424** |
| Sonne mit Schatten + zweite Sonne ohne | 0,792 | 1,000 | **0,792** |
| 2 Sonnen mit Schatten | 0,792 | 1,000 | 1,000 |
| 3 Omni mit Schatten | 0,702 | 1,000 | 1,000 |

Mit Tonemapper ACES/Filmic, Nebel und Transparenz stimmt "an" exakt mit derselben Szene ohne Schatten überein (Referenz: 0,831 / 0,961 / Nebel 0,655-0,682-0,710 / 0,443; "aus" liegt bei 0,898 / 1,000 / 0,918-0,973-1,000 / 0,514).

## Lösung als Teilfix (Einstellung `rendering/gl_compatibility/linear_shadowed_light_sum`, Standard aus)

Im ersten Durchgang wird das Schattenlicht zum Basis-Licht addiert, solange beides noch linear ist, danach einmal Belichtung, Tonemapper und sRGB-Kodierung (neue Spezialisierung `ADDITIVE_LINEAR_SUM` in `scene.glsl`, gesetzt in `rasterizer_scene_gles3.cpp` für Durchgang 0). Kosten pro Pixel: keine zusätzlichen Anweisungen (eine Kodierung weniger), keine zusätzlichen Zeichenaufrufe, kein zusätzlicher Speicher. Das behebt den häufigen Fall: **eine** Sonne mit Schatten, oder, ohne Sonne mit Schatten, ein Schatten-Omni oder -Spot.

Nicht behoben: zweites und weitere Schattenlichter auf demselben Objekt (eigene Durchgänge, siehe Tabelle).

## Was eine vollständige Lösung kosten würde

Eine richtige Summe über mehrere Durchgänge braucht einen linearen Puffer mit mehr als 8 Bit (RGBA16F oder R11G11B10F, in WebGL 2 und auf Handys nur mit der Erweiterung `EXT_color_buffer_float` oder `EXT_color_buffer_half_float`) und einen Auflösungsdurchgang über das ganze Bild, der Belichtung, Tonemapper und sRGB anwendet. Alle Stellen, die heute sRGB-kodiert schreiben, müssten linear schreiben (Himmel, Nebel, Transparenz, Glow, 2D-Hintergrund). Das ist groß (mehrere Dateien und alle Nachbearbeitungen), kostet Speicher und Bandbreite (doppelt so breit, ein zusätzlicher Vollbilddurchgang) und trifft genau die schwache Hardware, für die Compatibility da ist. Alternative ohne Puffer: mehr Schattenlichter in den ersten Durchgang ziehen. Das geht für Sonnen (ein Schattenatlas), nicht für Omni (je Licht eine Würfeltextur), und braucht mehr Texturplätze und eine größere Shader-Variante.

Empfehlung: Teilfix einschalten (Standard später auf an, wenn auf dem PC bestätigt), die vollständige Lösung nur, wenn mehrere Schattenlichter in Compatibility-Spielen wichtig werden.

## Prüfen

Testprojekt `tests/compat_light_sum` (Ebene plus Lichter, Mittelpixel auslesen). Mit `--sun=1|0|none --sun2=… --omni=N --omni_shadow=1 --tonemap=N --fog=1 --transparent=1` in Compat und Forward+ ausführen und die Zeile `PIXEL` vergleichen.

With `rendering/gl_compatibility/hdr_look` on, the first shadowed light is summed linearly as well, even when this setting is off (see `COMPAT_HDR_LOOK.md`).
