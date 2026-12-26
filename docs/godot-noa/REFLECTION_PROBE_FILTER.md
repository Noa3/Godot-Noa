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

Ergebnis in der Cloud: Die Probe filtert in der Software so breit wie gemeint (Mitte des Raums: Decke plus Rückwand 83 % nach Monte Carlo, gemessen etwa 90 %); weder der schnelle Filter noch Importance Sampling ist dort stark zu eng.

PC (RTX 3080, Forward+, Rauheit 0,5 / 0,8 / 0,9 / 1,0): `always` Fehler 0,0753 / 0,0726 / 0,0600 / 0,0442, gesamt 0,0630; `once` 0,0512 / 0,0244 / 0,0403 / 0,0525, gesamt 0,0421. Rohwerte Raum `always` 0,6724 / 0,3372 / 0,1683 / 0,1683, `once` 0,6514 / 0,3095 / 0,1500 / 0,1470, weiß 1,000 / 0,5271 / 0,2664 / 0,2664. Das ist bis auf die vierte Stelle dasselbe wie in der Cloud: **die Filterung der Probe ist auf der GPU nicht zu eng**, die gröbste Stufe ist auf beiden Geräten gleich. Deshalb ändert dieser PR die Engine nicht.

Der Widerspruch aus `tests/probe_roughness` bleibt (PC 0,105, Cloud 0,191 bei Rauheit 1,0, die Frame-Zahl ändert in der Cloud nichts: 2, 4, 10 und 60 Frames geben dieselben Werte). Da die Stufe selbst gleich ist, liegt der Unterschied im Aufbau dieser Szene oder beim Nachschlagen auf dem Boden (Box-Projektion, Material des Bodens), nicht im Filter. Der PC-Wert gleicht dem eines Spiegels: er ist die Deckenhelligkeit (0,0931 bei Decke 0,1) und bei weißer Decke 0,8879, wie sie die Cloud bei kleiner Rauheit liefert. Die Eingrenzung steht in der Prüfliste unten.

## Offen: Boden in `tests/probe_roughness` auf der GPU

Bitte am PC (Forward+), jeweils mit `--raw`:

```
godot --path tests/probe_roughness --rendering-method forward_plus -- --raw --rough=0.9,0.95,0.99,0.995,1.0
godot --path tests/probe_roughness --rendering-method forward_plus -- --raw --rough=0.9,0.995,1.0 --once
godot --path tests/probe_roughness --rendering-method forward_plus -- --raw --rough=0.9,0.995,1.0 --nobox
godot --path tests/probe_roughness --rendering-method forward_plus -- --raw --rough=1.0 --frames=120
```

Cloud (Forward+, Gesamtfehler je Rauheit, Boden 0,3 bis 1,0 siehe Test): `always` 0,9: 0,147, 0,995: 0,165, 1,0: 0,199; `once` 0,9: 0,083, 0,995: 0,127, 1,0: 0,132. In der Cloud fällt der Wert zwischen Rauheit 0,995 (x = −4,5: 0,50) und 1,0 (0,19) stark ab, weil die Stufe 5 noch von der Position abhängt und die Stufe 6 flach ist. Zeigt der PC schon bei 0,9 bis 0,995 den Deckenwert, ist die Stufe an der Stelle des Bodens falsch; kommt er erst bei 1,0, liegt es am Nachschlagen bei genau `sqrt(1,0) · 6 = 6,0`; hilft `--frames=120`, war die Probe noch nicht fertig.
