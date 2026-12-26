# Reflexions-Probe: Filterung der gröberen Stufen

Auslöser: Bei Rauheit 1,0 liefert die Probe auf der echten GPU (RTX 3080) auf dem ganzen Boden nur die Helligkeit der Decke (0,105 bei Decke 0,1), in der Software (lavapipe) etwa 10 % mehr von den Seitenwänden (0,191). Siehe [REFLECTION_PROBE_ROUGHNESS.md](REFLECTION_PROBE_ROUGHNESS.md), dort steht auch die Korrektur der ersten Deutung („enger als ein Cosinus-Lappen“, falsch gerechnet).

## Wie die Probe filtert (Quellcode)

- `UPDATE_ALWAYS`: ein Compute-Pass, `octmap_filter.glsl` (schneller Filter nach Activision, 8 Abtastungen, mit `rendering/reflections/sky_reflections/fast_filter_high_quality` 32). Er liest die verkleinerte Octmap (160 × 160, 5 Mips) und schreibt die Atlas-Mips 1 bis 6. Die Koeffiziententabelle hat nur Stufen bis 5 (`min(mip_level, 5)`), und in der nicht-hochwertigen Variante kommt ein „Hack“ dazu: `sample_level += mip/5`.
- `UPDATE_ONCE`: je Stufe ein Pass `octmap_roughness.glsl` mit GGX-Importance-Sampling, `sample_count = min(ggx_samples, 64)`.
- Nachschlagen (`reflection_process`): `lod = sqrt(roughness) * 6`; die Stufe m ist mit Alpha (m/6)² gefiltert, gelesen wird bei `sqrt(r)·6`, also ist Alpha der Stufe gleich der Material-Rauheit r. Forward+ mischt vorher `ref_vec` mit Gewicht Rauheit⁴ zur Normalen.
- Beide Wege, Format (RGBA16F oder RGB10_A2), Raster- oder Compute-Variante und Gerät sind Quellen für Unterschiede. Der Raster-Weg wird nur genommen, wenn die Render-Puffer kein Speicher-Bild können oder das Octmap-Format nicht unterstützt wird; die Cloud und der PC nehmen beide den Compute-Weg (nach Quelltext).

## Messung: `tests/probe_filter`

Probe in der Mitte eines geschlossenen Raums ohne Box-Projektion, sechs Wände mit bekannter, verschiedener Helligkeit (+x 0,5, −x 1,0, +y 0,1, −y 0,3, +z 0,7, −z 0,2), acht schräge Metallflächen (Kamera weit weg, jede Fläche sieht in eine andere Richtung). Referenz: Importance Sampling mit GGX-Alpha gleich Rauheit um R = N = V, Gewicht N·L, R vorher mit Rauheit⁴ zur Normalen gemischt, Engine und Referenz auf den Raum mit allen Wänden 1,0 bezogen. Ausgabe: Fehler (mittlere Abweichung) je Rauheit und gesamt; mit `--raw` die Rohwerte der ersten Fläche (sie schaut senkrecht nach oben, bekommt also die Decke).

Cloud (Software-Vulkan, Forward+, Fehler gegen diese Referenz):

| Modus | Rauheit 0,3 / 0,6 / 0,8 / 1,0 | gesamt |
|---|---|---|
| `--mode=always` (schneller Filter) | 0,081 / 0,078 / 0,073 / 0,044 | 0,069 (Lauf mit anderen Rauheiten: 0,063) |
| `--mode=always` mit `fast_filter_high_quality` | | 0,037 |
| `--mode=once` (Importance Sampling) | 0,073 / 0,038 / 0,026 / 0,053 | 0,047 (0,046) |
| Mobile, `--mode=always` | | 0,074 |

Rohwerte der ersten Fläche (Raum, Rauheit 0,5 / 0,8 / 0,9 bis 1,0): always 0,672 / 0,337 / 0,168, once 0,651 / 0,309 / 0,150 (bei 1,0 0,147). Ab Rauheit 0,9 sind die Werte konstant, weil die Stufen 5 und 6 an der Stelle schon gleich flach sind.

Ergebnis in der Cloud: Die Probe filtert in der Software so breit wie gemeint (Mitte des Raums: Decke plus Rückwand 83 % nach Monte Carlo, gemessen etwa 90 %); weder der schnelle Filter noch Importance Sampling ist dort stark zu eng. Die Beobachtung vom PC (praktisch gar keine Filterung bei Rauheit 1,0) ist in der Cloud nicht nachzustellen. Ein Fix am Shader ohne Messung auf der GPU wäre geraten, deshalb ändert dieser PR die Engine nicht.

## Was der PC prüfen soll

```
godot --path tests/probe_filter --rendering-method forward_plus -- --mode=always --raw --rough=0.5,0.8,0.9,1.0
godot --path tests/probe_filter --rendering-method forward_plus -- --mode=once   --raw --rough=0.5,0.8,0.9,1.0
```

Cloud-Sollwerte: `always` gesamt etwa 0,06 bis 0,07, `once` etwa 0,05; Rohwert Rauheit 1,0 (erste Fläche, Raum): always 0,168, once 0,147; weiße Wände 0,266. Auf der GPU weicht es ab, wenn die Rohwerte deutlich zur Deckenhelligkeit 0,1 hin gehen (Raum ≈ 0,10 statt 0,15 bis 0,17) oder der Gesamtfehler bei `always` über 0,1 liegt. Danach `fast_filter_high_quality=true` (Zeile unter `[rendering]` in `tests/probe_filter/project.godot`: `reflections/sky_reflections/fast_filter_high_quality=true`) und `--mode=once` gegeneinander lesen: ist nur `always` zu eng, liegt es am schnellen Filter auf der GPU; sind beide zu eng, an den Mips der verkleinerten Octmap oder am Nachschlagen.
