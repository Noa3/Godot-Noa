# Materialien, Schatten und Reflexionen: Prüfung und Rangliste

Stand: Quellcode von Godot 4.9-dev (master des Forks). Alles hier ist am Code gelesen. Zahlen sind mit kleinen Python-Rechnungen (Monte-Carlo-Integration der Beleuchtungsformeln) und, wo vermerkt, mit Testbildern belegt. Die Rangliste ist nach Nutzen für das Bild geordnet, nicht nach Aufwand.

Regel für alles hier: Ein Fix, der das Bild verändert, ist eine **Einstellung**, die für bestehende Projekte **aus** ist und für neue Projekte **an**, wo es sinnvoll ist (Liste `EditorNode::get_initial_settings()`).

## Was schon gut ist (nicht anfassen)

- Forward+ gleicht Mehrfachstreuung aus (DFG-Textur, `get_energy_compensation`), hat Spekular-Verdeckung, Clearcoat, Anisotropie, Roughness-Limiter gegen Glitzern (er sieht auch die Normal-Map).
- Der Import erzeugt auf Wunsch Rauheits-Mipmaps aus der Normal-Map (`Image::generate_mipmap_roughness`, Toksvig-artig) und erhält die Alpha-Abdeckung in Mipmaps.
- Normal-Maps werden mit unnormalisierter TBN nach MikkTSpace angewendet.

## Rangliste

| # | Befund | Stelle im Code | Wirkung | Aufwand | Risiko |
|---|---|---|---|---|---|
| 1 | **Mobile und Compatibility haben keine Mehrfachstreuung.** Raue Metalle sind dort zu dunkel, in Forward+ nicht. Der Unterschied zwischen den drei Renderern ist sichtbar. | `scene_forward_mobile.glsl` (`light_compute(..., hvec3(1.0), ...)`), `drivers/gles3/shaders/scene.glsl` (`light_compute`, kein `energy_compensation`) | Weißer-Ofen-Test: eine weiße Metallkugel müsste überall 1,0 zeigen. Ohne Ausgleich fällt sie bei Rauheit 1,0 auf etwa 0,3 bis 0,45. | S | niedrig (Einstellung, aus für alte Projekte) |
| 2 | **Weiche Direktionallicht-Schatten mischen über die ganze Kaskade**, nicht nur am Ende. Die Kaskade 1 liefert nur am Anfang scharfe Schatten, am Ende gilt schon die gröbere Kaskade 2. Alle anderen Pfade (harte Schatten, Mobile, Compatibility) mischen nur auf den letzten 10 %. | `scene_forward_clustered.glsl`, Zweig `sc_use_directional_soft_shadows() && softshadow_angle > 0`, `blend = smoothstep(0.0, split_offsets.x, depth_z)` | mittlere Entfernungen bekommen unnötig unscharfe und flimmernde Schatten, sobald `blend_splits` an ist | S | niedrig |
| 3 | **Spekular-Verdeckung hängt an der Helligkeit des Umgebungslichts**, nicht an der Verdeckung. Ist das Umgebungslicht dunkel (Nacht, kleine Ambient-Energie), verschwinden Reflexionen von Himmel und Probes auch bei AO = 1. | `scene_forward_clustered.glsl` und `scene_forward_mobile.glsl`, Zweig ohne `BENT_NORMAL_MAP_USED`, "Luminance of ambient light" mit Zauberzahl 10 | Reflexionen auf nicht-metallischen Flächen fehlen in dunkel beleuchteten Szenen. Absichtlich für Innenräume mit GI, falsch für Himmelslicht. | M | mittel (ändert Bild, braucht Einstellung) |
| 4 | **Triplanar-Normal-Maps sind falsch ausgerichtet.** Die drei Projektionen werden in der Tangentenebene des Netzes gemischt, nicht in der Ebene der Projektion. Auf Klippen, CSG und Gelände zeigen Beulen in falsche Richtungen. | `scene/resources/material.cpp`: `triplanar_texture()` und `NORMAL_MAP = triplanar_texture(texture_normal, ...)` | falsche Beleuchtung aller Triplanar-Materialien mit Normal-Map | M | mittel (ändert Bild) |
| 5 | **Detail-Normal-Map ersetzt die Haupt-Normal-Map**, statt sich daraufzulegen (`mix` der kodierten Normalen). Wo das Detail deckt, ist die Grundform weg. | `material.cpp`, `detail_norm = mix(NORMAL_MAP, detail_norm_tex.rgb, detail_tex.a)` | Details wirken flach oder zerstören die Form der Grund-Normal-Map | S | mittel (ändert Bild); `MaterialKey` hat kaum freie Bits, daher Projekteinstellung |
| 6 | **DFG-Textur und direktes Licht passen nicht zusammen.** Die Textur nutzt eine einfache Schlick-GGX-Verdeckung mit k = α/2, das direkte Licht die höhenkorrelierte. Die Albedo E weicht bei Rauheit 1 um bis zu 27 % ab (0,56 statt 0,76 bei streifendem Blick), der Ausgleich ist dort zu stark. | `integrate_dfg.glsl` (`geometry_schlick_ggx`) | raue Metalle an streifenden Kanten zu hell | S | niedrig bis mittel (ändert Forward+-Bild leicht) |
| 7 | **Burley-Diffus erzeugt Energie.** Die Standardmethode (`DIFFUSE_BURLEY`) ist nicht renormalisiert: bei Rauheit 1 ist die Albedo 1,04 frontal und 1,38 bei streifendem Blick. | `scene_forward_lights_inc.glsl`, `DIFFUSE_BURLEY` | weiße raue Flächen leuchten an Rändern zu hell | S | mittel (jedes Material ändert sich, Künstler sind es gewohnt). **Umgesetzt** als Einstellung (aus für alte, an für neue Projekte): [BURLEY_DIFFUSE.md](BURLEY_DIFFUSE.md) |
| 8 | **Mobile und Compatibility haben keine Mehrfach-Aufprall-Verdeckung** (`multi_bounce_occlusion` gilt nur in Forward+, so steht es auch in der Doku). Helle Wände wirken in Ecken zu dunkel. | `scene_forward_mobile.glsl` und `scene.glsl`, `ambient_light *= ao` | helle Innenräume auf Mobile | S | niedrig (Einstellung existiert schon) |
| 9 | **Reflexions-Probes: Box-Projektion ohne Rauheit.** Auch raue Flächen bekommen die scharfe Box-Projektion, dadurch wandern verwaschene Reflexionen. | `scene_forward_lights_inc.glsl`, `reflection_process` | schwach, nur in Innenräumen mit Box-Probes | M | niedrig. **Nachgemessen, nicht bestätigt:** siehe [REFLECTION_PROBE_ROUGHNESS.md](REFLECTION_PROBE_ROUGHNESS.md) |
| 10 | **Mobile: Division durch Rauheit** in der Verdeckung mit Bent-Normal (`/ roughness`), bei Rauheit 0 sind NaN möglich. | `scene_forward_mobile.glsl`, `BENT_NORMAL_MAP_USED` | selten, nur mit Bent-Normal-Map | XS | niedrig |

Noch nicht geprüft und deshalb nicht in der Liste: SSR-Rauschen und Lücken (der Rauheits-Abfall bei 0,6 bis 0,7 ist fest), Schatten-Bias für Omni und Spot, Texturkompressions-Qualität im Import.

## Punkt 1: Mehrfachstreuung für Mobile und Compatibility

Projekteinstellung `rendering/lights_and_shadows/multiscatter_specular/enabled`. Standard **aus**, in neuen Projekten **an**. Forward+ macht es immer, die Einstellung hat dort keine Wirkung.

- Beide Renderer haben keine DFG-Textur. Sie bekommen deshalb eine Polynom-Anpassung (15 Koeffizienten) an dieselbe Richtungs-Albedo, die `integrate_dfg.glsl` berechnet. Der mittlere Fehler des Ausgleichsfaktors liegt unter 2 %, im schlechtesten Fall (streifender Blick bei mittlerer Rauheit) bei etwa 10 %.
- Der Faktor ist wie in Forward+ `1 + f0 * (1 / E - 1)` (Filament). Er gilt für direktes Licht (alle Lichtarten) und für das indirekte Spekular-Licht.
- Kosten: etwa 25 Rechenbefehle je Pixel, nur wenn die Einstellung an ist.
- Test: `tests/multiscatter_specular` (Weißer-Ofen-Test). Gemessen mit Software-Vulkan (lavapipe) und Software-OpenGL (llvmpipe), mittlere Helligkeit der zehn Kugeln (Rauheit 0,1 bis 1,0) im Verhältnis zur Welt. Ideal ist überall 1,000.

| Renderer, Einstellung | Rauheit 0,1 | 0,3 | 0,5 | 0,7 | 0,9 | 1,0 |
|---|---|---|---|---|---|---|
| Forward+ (immer an) | 0,988 | 0,988 | 0,988 | 0,988 | 0,988 | 0,988 |
| Mobile, aus | 0,921 | 0,820 | 0,718 | 0,555 | 0,497 | 0,444 |
| Mobile, an | 1,000 | 1,000 | 1,000 | 1,000 | 1,000 | 1,000 |
| Compatibility, aus | 0,950 | 0,839 | 0,722 | 0,566 | 0,507 | 0,452 |
| Compatibility, an | 1,000 | 1,000 | 1,000 | 1,000 | 1,000 | 1,000 |

Nur direktes Licht (Sonne, schwarze Welt, Option `--light`), Helligkeit der Kugeln:

| Renderer, Einstellung | 0,1 | 0,3 | 0,5 | 0,7 | 0,9 | 1,0 |
|---|---|---|---|---|---|---|
| Forward+ | 0,051 | 0,259 | 0,524 | 0,739 | 0,918 | 0,973 |
| Mobile, aus | 0,050 | 0,255 | 0,489 | 0,583 | 0,441 | 0,375 |
| Mobile, an | 0,050 | 0,256 | 0,523 | 0,736 | 0,910 | 0,971 |
| Compatibility, aus | 0,030 | 0,241 | 0,483 | 0,584 | 0,445 | 0,376 |
| Compatibility, an | 0,030 | 0,242 | 0,516 | 0,731 | 0,908 | 0,972 |

Bild: `/mnt/project-files/materialien/weisser-ofen-drei-renderer.png`. Mobile liegt mit der Einstellung innerhalb von 1 % bei Forward+. Compatibility ist bei kleiner Rauheit dunkler, weil ihr Glanzlicht anders geformt ist (nicht Teil dieses PR).
- Test starten: `godot --path tests/multiscatter_specular --rendering-method mobile -- --frames=20 [--light] [--out=bild.png]`. Die Einstellung steht in `project.godot` des Testprojekts.

Neu bauen oder neu fitten: die Koeffizienten stammen aus einer Anpassung an die Tabelle der DFG-Textur. Wer `integrate_dfg.glsl` ändert (Punkt 6), muss sie neu anpassen.

## Flächenlicht mit Textur (AreaLight3D)

Siehe `AREA_LIGHT_SURFACE.md`. Behoben mit Einstellung `rendering/lights_and_shadows/area_light/accurate_texture`: Forward+ und Mobile erzeugten die kleineren Bildstufen mit verschiedenen Weichzeichnern, und die Textur wurde als ein Punktzugriff gelesen (Farbaufteilung bei starkem Kontrast ungenau). Offen: Compatibility beleuchtet nicht mit dem Bild und hat keine Schatten.
