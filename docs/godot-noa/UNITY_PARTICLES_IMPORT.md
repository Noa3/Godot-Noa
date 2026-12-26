# Unity-Partikelsysteme importieren

Der Import von `.unity` und `.prefab` (Modul `unity_import`) wandelt jedes `ParticleSystem` samt `ParticleSystemRenderer` in einen `GPUParticles3D` um. Ist das Modul `particle_system` im Build, wird es ein `ParticleSystem3D` (Dauer, Bursts, Rate over Distance), sonst ein einfacher `GPUParticles3D`. Zu den Teilen im Material siehe `UNITY_PARTICLES.md` (Formen, Module, Zeitablauf).

Der Umwandler arbeitet nur mit Namen von Eigenschaften. Fehlt dem Build ein Teil (z. B. die neuen Emitter-Formen), nimmt er eine Näherung und sagt es im Import-Bericht.

## Was übernommen wird

| Unity | Godot |
| --- | --- |
| Duration, Looping, Prewarm, Start Delay, Play On Awake, Max Particles | `ParticleSystem3D.duration/looping/prewarm/start_delay/play_on_awake/max_particles` (ohne das Modul: `one_shot`, `preprocess`, `emitting`, `amount`) |
| Simulation Speed | `speed_scale` |
| Simulation Space Local/World | `local_coords` an/aus. Die Schwerkraft wird beim Import in den Raum des Emitters gedreht, damit sie wie in Unity nach unten zeigt (dreht der Emitter sich zur Laufzeit, dreht sie mit) |
| Start Lifetime, Speed, Size, Rotation (Konstante, zwei Konstanten) | `lifetime` (+ `lifetime_randomness`), `initial_velocity_min/max`, `scale_min/max`, `angle_min/max` (Bogenmaß wird zu Grad) |
| Start Color (Farbe, zwei Farben, Verlauf, Zufallsfarbe) | `color` oder `color_initial_ramp` |
| Gravity Modifier | `gravity` |
| Emission: Rate over Time, Rate over Distance, Bursts | `rate_over_time`, `rate_over_distance`, `bursts` (`ParticleBurst`) |
| Shape: Sphere, Hemisphere, Cone, Box, Circle, Edge, Rectangle, Donut (+ Position, Scale, Rotation, Randomize/Spherize Direction, Randomize Position) | `emission_shape` und die Eigenschaften aus PR 290; Position/Scale als `emission_shape_offset/_scale`, Rotation über einen Halte-Knoten; Donut wird ein flacher Ring |
| Size over Lifetime | `scale_curve` |
| Rotation over Lifetime | `angular_velocity_curve` |
| Color over Lifetime | `color_ramp` |
| Velocity over Lifetime (linear, Speed Modifier) | `directional_velocity_curve`, `speed_modifier_curve` |
| Force over Lifetime | `force_curve` |
| Noise | `noise_*` |
| Rotation by Speed, Color by Speed | `rotation_by_speed_*`, `color_by_speed_*` |
| Texture Sheet Animation (Raster, ganze Tafel, eine Zeile, Zufallszeile, Zyklen) | `particles_anim_h/v_frames` am Material, `anim_speed`, `anim_row_*` |
| Renderer: Billboard, Stretched Billboard, Horizontal Billboard, Mesh | Quad mit `BILLBOARD_PARTICLES`; Stretch über `transform_align` + Material ohne Billboard; Horizontal als flaches Quad; Mesh als Zeichen-Pass |
| Trails (je Partikel): Lifetime, Width over Trail | `trail_enabled`, `trail_lifetime` (Anteil der Lebensdauer mal Lebensdauer), Zeichen-Pass `RibbonTrailMesh` (Breite = größte Breite, Verlauf als Kurve des Meshes), Material mit `use_particle_trails`. Das Band ersetzt das gezeichnete Partikel (Unity zeichnet beides) und nimmt das Partikel-Material statt des Trail-Materials. Nicht übernommen: Ribbon-Modus, Ratio, Min Vertex Distance, Texture Mode, Color over Trail/Lifetime, „bleibt nach dem Partikel“ (steht im Bericht) |
| Material, Blend-Modus (Additiv, Subtraktiv, Multiplikativ, Alpha) | `StandardMaterial3D`, ungeschattet, Scheitelfarbe als Albedo, beidseitig |
| Culling | `visibility_aabb` wird aus Tempo, Lebensdauer, Schwerkraft und Form geschätzt (Godots Standard ist nur 8 m breit) |

Kurven werden an 65 Stellen abgetastet (Unity-Hermite-Splines), zwei Kurven im Zufallsmodus ergeben den Mittelwert. Der Wertebereich der `Curve` wird auf die Werte erweitert (sonst würde Godot sie auf 0 bis 1 kappen).

## Was nicht übernommen wird (steht im Import-Bericht)

Inherit Velocity, Lifetime by Emitter Speed, External Forces, Limit Velocity over Lifetime, Collision, Triggers, Sub Emitters, Lights, Custom Data, Size by Speed, Orbital/Radial Velocity, Mesh- und Sprite-Formen, getrennte Achsen bei Größe, Rotation und Noise, 3D-Startgröße und -rotation, Zufalls-Startverzögerung, Sortier-Modus, das Trail-Material des Renderers, Vertikal-Billboard (wird normales Billboard), Raum „Custom“ (wird lokal). Ohne `particle_system` im Build gehen außerdem Bursts, Rate over Distance und Startverzögerung verloren (Bursts werden als gleichmäßige Rate ausgegeben).

Die Meldungen erscheinen wie die übrigen des Unity-Imports als Warnung `[Unity import] <Datei>: ParticleSystem on '<Name>': ...`.

## Unsicher

Der Umwandler wurde nach dem dokumentierten Aufbau der Unity-Textserialisierung geschrieben und an einer selbst erzeugten Szene geprüft (`tests/unity_particles_import`, `make_sample.py`). Er ist **noch nicht** an einer echten, von Unity gespeicherten Datei gegengeprüft. Annahmen: Feldnamen der Module (`InitialModule`, `ShapeModule`, `EmissionModule` ...), `moveWithTransform: 1` bedeutet lokaler Raum, `startRotation` und Rotation over Lifetime sind im Bogenmaß, die Drehrichtung ist nicht verglichen, Noise-Stärke wird 1:1 als m/s übernommen (Unitys Rauschfunktion ist nicht öffentlich).

## Test

Im Editor-Build (der Import läuft nur dort):

```
godot --headless --import --path tests/unity_particles_import
godot --path tests/unity_particles_import res://test.tscn -- --out=/tmp/ptest
```

`make_sample.py` schreibt die Beispielszene neu (Springbrunnen, Explosion mit Bursts, Funken als Stretched Billboard, Rauch mit Noise und Kraft, gedrehte Box mit nicht unterstützten Modulen). `test.gd` gibt den Baum aus und speichert drei Bilder.
