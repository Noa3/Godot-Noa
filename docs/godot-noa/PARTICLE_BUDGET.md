# Partikel in der Ferne ausdünnen und Obergrenze fürs Spiel

Zwei Dinge gegen zu viele Partikel auf einmal. Beides arbeitet mit der vorhandenen `amount_ratio`-Ausdünnung (siehe unten), braucht keinen neuen Rechenschritt und ändert nichts an Partikelsystemen, die nicht ausgedünnt werden.

## Was ist neu

| Was | Wo | Standard |
|---|---|---|
| **Abstands-Ausdünnung:** je weiter ein System von der Kamera weg ist, desto weniger Partikel sendet es | Projekteinstellungen `rendering/particles/distance_reduction/*` | **aus** (bestehende Projekte sehen aus wie vorher) |
| **Obergrenze fürs ganze Spiel:** Summe der erwarteten lebenden Partikel über alle Systeme, die in diesem Bild simuliert werden | `rendering/particles/budget/max_particles` | **1 000 000**, 0 = keine Grenze |
| Pro System abschalten | `GPUParticles3D.distance_reduction` | an (wirkt nur, wenn Abstand oder Grenze etwas reduzieren) |
| Zur Laufzeit ändern | `RenderingServer.particles_set_budget()`, `particles_set_distance_reduction_enabled()`, `particles_set_distance_reduction_range()` | |
| Prüfen, was ein System gerade wirklich sendet | `GPUParticles3D.get_applied_amount_ratio()` | |

Einstellungen der Abstands-Ausdünnung: `start_distance` (30 m, bis hier volle Menge), `end_distance` (120 m, ab hier das Minimum), `min_ratio` (0,15). Dazwischen läuft die Kurve weich (smoothstep).

## So arbeitet es

- Jedes System, das in diesem Bild simuliert wird, bekommt ein Verhältnis. Es ist `amount_ratio` des Entwicklers mal dem Abstandsfaktor. Ohne Abstands-Ausdünnung und unter der Grenze ist es **genau** `amount_ratio`, wie vorher.
- Ist die Summe `amount × Verhältnis` über der Grenze, wird ein gemeinsamer Faktor λ gesucht, sodass die Summe die Grenze trifft. Jedes System bekommt `Verhältnis × λ^Exponent`. Der Exponent ist groß für weit entfernte und kleine Systeme, klein für nahe und große. **Ferne und kleine Effekte geben also zuerst und am meisten ab**, nahe große am wenigsten. Kein System fällt wegen der Grenze unter 2 % seines Wertes. Systeme mit `distance_reduction = false` und 2D-Partikel zählen mit, werden aber nicht reduziert.
- **Kein Springen:** Das Verhältnis wird in der Engine bei jedem Neustart eines Partikels gewürfelt (`AMOUNT_RATIO`). Partikel, die schon leben, werden nie angefasst. Wird das Verhältnis kleiner, wird das System über eine Lebensdauer hinweg dünner. Dazu glättet die Engine den Wert mit rund 0,4 s Zeitkonstante.
- Beim ersten Überschreiten der Grenze (und bei jeder neuen Grenze) steht **einmal** eine Warnung im Debugger.
- Der Abstand ist der Abstand der Kamera zur nächsten Stelle der Sichtbarkeits-AABB des Systems (bei mehreren Kameras die nächste). Wer eine sehr große AABB setzt, sieht sein System deshalb als "nah". Der Abstand kommt aus dem Bild davor.

## Was es nicht tut

- Es spart **keine** Rechen- und Zeichenaufrufe: Puffer, Rechenschritte und Zeichenaufrufe bleiben auf `amount` Plätzen (das ändert der andere Teil dieser Arbeit, siehe PARTICLE_LIVE_ONLY.md, falls vorhanden). Gespart wird, was von lebenden Partikeln abhängt: gefüllte Pixel, Mischen, Beleuchtung, Prozess-Shader-Arbeit der lebenden Partikel.
- Eigene Prozess-Shader dünnen nur aus, wenn sie `AMOUNT_RATIO` lesen (`ParticleProcessMaterial` tut das).
- GPUParticles2D wird nicht ausgedünnt.

## Empfehlung für neue Projekte

Die Abstands-Ausdünnung verändert das Aussehen ferner Effekte, deshalb ist sie für bestehende Projekte aus. Für **neue** Projekte würde ich sie einschalten (Projektvorlagen setzen `rendering/particles/distance_reduction/enabled=true`): Der Verlust ist bei 30 bis 120 m kaum zu sehen und die Szene bleibt bei vielen Effekten flüssiger. Das ist noch nicht eingebaut, es ist Noas Entscheidung.

## Gemessen (Cloud, Software-GPU, nur Zählwerte und Verhältnisse)

Szene `tests/particles_bench` `--case=far`: 60 Systeme mit je 500 Plätzen (30 000), in Reihe von 6 m bis 240 m vor der Kamera, ungeschattete Billboard-Quads.

| Lauf | lebende Partikel (aus dem Puffer gelesen) | Bildzeit (Software-GPU, nur relativ) |
|---|---|---|
| beides aus | 30 000 | 61,5 ms |
| Abstands-Ausdünnung an (30/120 m, 0,15) | 12 115 | 42,6 ms |
| nur Grenze 12 000 | 11 942 und 12 043 | 41,9 ms |

Bild-Vergleich (fester Seed, `--fixed-fps 60`, Bild 240): Im Bereich der nahen Systeme (unter 30 m) sind **0 von rund 9 000 Partikel-Pixeln** verschieden, im Fernbereich 77 von 1 700. Die Zahlen sind ein erster Anhaltspunkt; wie viel das auf einer echten Karte spart, zeigt erst der PC.

Test: `godot --path tests/particles_bench res://budget_test.tscn` (11 Prüfungen: aus = wie vorher, Abstandskurve, Ausnahme pro System, Grenze trifft ±5 %, ferne geben mehr ab, Grenze aufgehoben = zurück).

## Messen auf dem PC (RTX 5090)

```
# ohne Ausdünnung
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --seconds=10
# mit Ausdünnung: in tests/particles_bench/override.cfg
#   [rendering]
#   particles/distance_reduction/enabled=true
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --seconds=10
# nur Grenze
godot --path tests/particles_bench --gpu-profile -- --case=far --systems=200 --amount=2000 --budget=100000 --seconds=10
```

Die Szene schreibt `BENCH case=far ... frame_ms=...` und mit `--gpu-profile` die GPU-Zeit je Durchgang. `override.cfg` danach wieder löschen.
