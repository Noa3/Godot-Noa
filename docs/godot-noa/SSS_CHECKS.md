# Subsurface Scattering: Prüfung und Verbesserung

Geprüft wurde, was Godot hat, mit dem Test `tests/sss` (Forward+, Software-Vulkan in der Cloud, nur Werte und Bilder, keine Zeiten).

## Was Godot hat

| Teil | Wo | Renderer |
|---|---|---|
| Weichzeichner im Bild (Diffusionsprofil, 3 Stufen, Haut-Profil mit breiterem Rot) | `shaders/effects/subsurface_scattering.glsl`, getrennte Diffus-/Spekular-Puffer | nur Forward+ |
| Transmittance (Licht scheint durch dünne Teile): Dicke aus der Schattenkarte, Gauß-Abfall `exp(-(8,25·z/Tiefe)²)` | `scene_forward_lights_inc.glsl` | Forward+ und Mobile |
| Compatibility | nichts | – |
| Kosten | zwei Compute-Durchgänge in voller Größe, je Stufe 5 bis 12 Abtastungen je Seite | – |

## Messungen

1. **Vertikal ist der Kern 1,78-mal schmaler als horizontal.** Der Schritt wird in UV-Einheiten gerechnet, bei 16:9 ist eine UV-Einheit in y weniger Pixel als in x. Rotes Leuchten hinter der Hell-Dunkel-Grenze einer Kugel, Pixel von der Grenze: Licht von der Seite 0:0,0074 8:0,0030 24:0,0010; Licht von oben 0:0,0041 8:0,0010 16:0,0000. Der Fleck ist eine Ellipse.
2. **Licht läuft über Tiefenkanten.** Rote Kugel (SSS) vor großer grüner Kugel (SSS): auf der grünen Kugel steigt Rot an der Kante bis 0,237 (linear), sichtbar als heller Saum um die rote Kugel. Es gibt keinen Tiefenvergleich, nur der Alpha-Kanal (kein SSS-Material) stoppt die Abtastung.
3. **Transmittance geht** und ist stabil, wenn die Tiefe zur Dicke passt. Blatt, Licht von hinten, Schatten an: Mitte 0,0103 (aus) → 0,4125 (an). Kerze mit Licht dahinter: sichtbarer orangefarbener Schein. Ohr des Kopfes: Rot 0,28 → 0,71. Fallen: ohne Schatten am Licht gibt es keine Transmittance (die Dicke kommt aus der Schattenkarte); die Tiefe ist die Dicke, bei der das Licht ganz weg ist, geteilt durch etwa 8 (Tiefe 0,5 lässt nach rund 6 cm nichts mehr durch); die Standard-Schattenverschiebung 0,05 zählt bei sehr dünnen Teilen als Dicke mit.
4. **Texturschärfe:** der Weichzeichner mischt auch die Albedo-Textur (Standardwerte): Kontrast eines feinen Karomusters bleibt bei Haut-Profil 91 %, ohne Haut-Profil 82 %. Keine Änderung nötig; eine Trennung in Beleuchtung und Albedo bräuchte einen weiteren Puffer.
5. **Bewegung:** der Weichzeichner ist deterministisch (kein Zufall, kein Verlauf über Bilder), also stabil. Das Rauschen am Ohr-Rand im Kopfbild kommt von der Schattenkarten-Abtastung der Transmittance.
6. **Breite:** mit den Standardwerten (Skala 0,05, Tiefenmischung 0,01) ist die Breite fast fest in Bildpunkten (rund 40 px bei 1152 px Breite), unabhängig vom Abstand. Das ist ein künstlerischer Regler, nicht geändert.

## Verbesserung (zwei Projekteinstellungen, aus für bestehende Projekte, an für neue)

- `rendering/environment/subsurface_scattering/round_kernel`: der senkrechte Durchgang wird um das Seitenverhältnis breiter. Messung: Leuchten senkrecht gleich dem waagrechten (0:0,0074 4:0,0041 8:0,0030 16:0,0010).
- `rendering/environment/subsurface_scattering/depth_aware`: jede Abtastung bekommt einen Tiefenvergleich. Liegt sie hinter einem Tiefensprung (mehr als eine etwa 55 Grad schräge Fläche erklärt), wird ihre Farbe durch die Mittelpunktfarbe ersetzt, so bleibt die Energie und nichts läuft über die Kante. Messung: Leck 0,237 → 0,0016, Mittelwert über die grüne Kugel 0,00068 → 0,00000. Kosten: eine Tiefenabfrage mehr je Abtastung (am PC zu messen).

Bilder: `/mnt/project-files/sss/` (`leak_vorher_nachher.png`, `kopf.png`, `blatt_kerze.png`).

## Prüfen am PC

```
godot --path tests/sss --rendering-method forward_plus -- --scene=leak|glow|terminator|texture|leaf|candle|head [--trans=1] [--skin=0] [--out=x.png]
```
Einstellungen in `tests/sss/project.godot` (beide Zeilen `environment/subsurface_scattering/...` auf `true` stellen). Gefragt: Bildzeit des SSS-Durchgangs mit und ohne `depth_aware`, Blick auf Köpfe in Bewegung.

## Mobile und Compatibility: `wrap_light` (eigener PR, auf PR 311 gestapelt)

Mobile hat keinen Weichzeichner im Bild, Compatibility auch nicht. Neue Einstellung `rendering/environment/subsurface_scattering/wrap_light` (aus; an für neue Projekte): jedes Licht eines Materials mit SSS-Stärke > 0 bekommt ein Wrap-Diffuslicht je Farbkanal, normiert so, dass die voll beleuchtete Seite gleich bleibt und nur hinter der Hell-Dunkel-Grenze Licht dazukommt. Haut-Profil Rot 0,18, Grün 0,10, Blau 0,04 mal Stärke, sonst 0,1 mal Stärke. Gleicher Code in `scene_forward_lights_inc.glsl` (Mobile) und `scene.glsl` (Compatibility, nur Pro-Pixel-Beleuchtung).

Messung (Kugel von der Seite beleuchtet, Rot in linearen Werten, Abstand von der Mitte in Radien): ohne Wrap hinter der Grenze 0,0212 (nur Ambient); mit Wrap bei 0,0: 0,178, bei 0,15: 0,080, bei 0,40 wieder 0,0212 (Mobile und Compatibility liefern gleiche Werte). Mit Schatten am Licht reicht der Wrap kürzer (Mobile 0,065 statt 0,080 bei 0,15), weil der Schatten die Eigenfläche abschneidet: **Schattenkanten bleiben hart**, nur die Hell-Dunkel-Grenze wird weicher und wärmer. Kein Ersatz für den echten Weichzeichner, aber für Handys fast kostenlos. Bild: `/mnt/project-files/sss/wrap_light_mobile.png`. Am PC/Handy zu messen: Bildzeit mit und ohne.

## Transmittance: Dicke stimmt (`exact_thickness`, eigener PR, auf PR 311 gestapelt)

Befund: die Schattenkarte wird an einem Punkt gelesen, der um die "Transmittance-Verschiebung" des Lichts (0,05 m) in die Fläche geschoben ist, und die gemessene Strecke wird dann nur mit `abs()` benutzt. Ein dünnes Teil sieht darum immer "etwa 5 cm dick" aus, Tiefen im Zentimeterbereich bewirken nichts, und die Durchleuchtung ist nicht monoton in der Dicke. Messung (Platte, Licht dahinter, Tiefe 0,4, durchgelassenes Grün; Formel exp(-(8,25·d/Tiefe)²) = 1 / 0,84 / 0,35 / 0,014 bei 0 / 2 / 5 / 10 cm):

| Dicke | alt (Richtungslicht) | neu (Richtungslicht) | neu, relativ | neu (Omni), relativ |
|---|---|---|---|---|
| 0 cm | 0,228 | 0,413 | 1,00 | 1,00 |
| 2 cm | 0,361 | 0,351 | 0,85 | 0,84 |
| 5 cm | 0,392 | 0,143 | 0,35 | 0,34 |
| 10 cm | 0,081 | 0,006 | 0,014 | 0,014 |

Alt steigt von 0 bis 5 cm an (Spitze bei der Verschiebung) und ist bei 10 cm noch 6 % statt 1 %. Neu folgt der Formel. Einstellung `rendering/environment/subsurface_scattering/exact_thickness` (aus; an für neue Projekte): die Verschiebung mal Winkel zum Licht wird wieder zugerechnet. Gilt für Richtungs-, Omni- und Flächenlichter (Fläche nicht gemessen); Spotlichter unverändert (dort ist die Tiefe der Fläche nicht verschoben). Test: `--scene=slab --thick_cm=<n> [--light=omni] [--depth=0.4]`.

## Noch offen

Voreinstellungen für Transmittance (Haut, Wachs, Blatt, Marmor, Schnee mit Dicken in Zentimetern) und ein Hinweis im Inspector, wenn kein Licht Schatten wirft: auf dem Material-Typ-PR 116.
