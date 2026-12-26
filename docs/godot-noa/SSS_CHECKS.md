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

## Noch offen

Mobile und Compatibility: günstige Haut-Beleuchtung (Wrap-Licht mit Farbe) als eigener PR, wenn sie lohnt.
