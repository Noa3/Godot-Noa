# Unity-Partikelsysteme in Godot-Noa

Ziel: Effekte aus Unity-Projekten sehen in Godot-Noa richtig aus, neue Effekte sind genauso bequem zu bauen, und alles läuft so schnell wie möglich.
Wir bauen kein zweites Partikelsystem. Das eingebaute Unity-System (Shuriken, "Particle System") wird auf `GPUParticles3D` und `ParticleProcessMaterial` abgebildet. Was Godot nicht kann, kommt in das Partikelmaterial oder in einen kleinen Knoten. Das Material erzeugt seinen Shader nur aus dem, was eingeschaltet ist, ungenutzte Teile kosten also nichts.
Der VFX Graph (GPU, Unity 6) ist ein eigener Schritt danach (siehe unten).

Quellen: Unity-Handbuch (Dokumentation der Module) und eigene Messungen. Kein Unity-Code, nichts aus Unitys Binärdateien.

## Umrechnung (gilt für Import und Bau von Hand)

- **Z-Achse:** Unity ist linkshändig, Godot rechtshändig. Der Import spiegelt Z. Die Achse, entlang der Unitys Formen (Kegel, Kante, Rechteck ...) strahlen, ist `+Z`; in Godot ist das lokal **`-Z`** (die "Blickrichtung", wie bei `Camera3D`). Unitys Standard-Rotation `(-90, 0, 0)` ("nach oben") wird dadurch ohne Sonderfall richtig übernommen.
- **Schwerkraft:** `Gravity Modifier × Physics.gravity` wird zu `gravity = Vector3(0, -9.81 × Modifier, 0)` (Welt-Richtung, nicht lokal).
- **Simulationsraum:** `Local` ist `local_coords = true`, `World` ist `false`. `Custom` gibt es nicht (Hinweis im Importbericht).
- **Einheiten:** Winkel in Grad, wie in Godot. Unity-Größe (`Start Size`) ist die Kantenlänge des Quads: das Quad im `draw_pass_1` muss 1 × 1 groß sein, dann stimmt die Größe.

## Tabelle: Unity-Modul gegen Godot

Spalte "Stand": **ja** = gleiches Ergebnis, **nah** = ähnlich, Unterschiede in der Spalte "Anmerkung", **fehlt** = gibt es nicht, Plan in der letzten Spalte.

| Unity-Modul / Wert | In Godot-Noa | Stand | Anmerkung / Plan |
|---|---|---|---|
| Main: Duration, Looping, Start Delay | `one_shot`, `emitting` | fehlt | Knoten `ParticleSystem3D` (PR 3) |
| Main: Prewarm | `preprocess` | ja | |
| Main: Start Lifetime (Konstante) | `lifetime` | ja | |
| Main: Start Lifetime (zwei Konstanten) | `lifetime_randomness` | ja | |
| Main: Start Lifetime (Kurven) | - | nah | Mittelwert, Import meldet es |
| Main: Start Speed (Konstante / zwei Konstanten) | `initial_velocity_min/max` | ja | |
| Main: Start Size (auch 3D) | `scale_min/max`, `use_scale_3d` | ja | |
| Main: Start Rotation (auch 3D) | `angle_min/max`, `use_rotation_3d` | ja | |
| Main: Start Color (Konstante, zwei Farben, Verlauf) | `color`, `color_initial_ramp` | ja | |
| Main: Gravity Modifier | `gravity` | ja | |
| Main: Simulation Space Local / World | `local_coords` | ja | |
| Main: Simulation Space Custom | - | fehlt | selten |
| Main: Simulation Speed | `speed_scale` | ja | |
| Main: Max Particles | `amount` | nah | siehe Emission |
| Main: Play On Awake, Stop Action | `emitting`, Signal `finished` | nah | `ParticleSystem3D` (PR 3) |
| Main: Culling Mode | `visibility_aabb` | nah | Pausieren/Nachholen: PR 5 |
| Emission: Rate over Time | `amount / lifetime` | nah | feste Rate, Kurve über die Dauer fehlt |
| Emission: Bursts (Zeit, Anzahl, Zyklen, Intervall, Wahrscheinlichkeit) | nur `explosiveness` | fehlt | `ParticleSystem3D` (PR 3) |
| Emission: Rate over Distance | - | fehlt | `ParticleSystem3D` (PR 3) |
| Shape: Sphere | `EMISSION_SHAPE_SPHERE` + `particle_flag_direction_from_shape` | ja | **neu**: Richtung aus der Form |
| Shape: Hemisphere | `EMISSION_SHAPE_HEMISPHERE` | ja | **neu** |
| Shape: Cone (Base / Volume, Angle, Radius, Length, Arc, Thickness) | `EMISSION_SHAPE_CONE` | ja | **neu**, Länge 0 = Base |
| Shape: Box, Rectangle | `EMISSION_SHAPE_BOX`, `EMISSION_SHAPE_RECTANGLE` | ja | **neu**, Box nur Volumen |
| Shape: Circle (Radius, Arc, Thickness) | `EMISSION_SHAPE_CIRCLE` | ja | **neu**, Arc-Modus nur "Random" |
| Shape: Edge | `EMISSION_SHAPE_EDGE` | ja | **neu**, Richtung `-Z` (Unity-Richtung nach Handbuch nicht ausdrücklich belegt) |
| Shape: Donut | - | fehlt | selten |
| Shape: Mesh, MeshRenderer, SkinnedMeshRenderer, Sprite | `EMISSION_SHAPE_POINTS` / `DIRECTED_POINTS` | nah | Import backt Punkte aus dem Mesh |
| Shape: Randomize Direction, Spherize Direction, Randomize Position | `emission_randomize_direction`, `emission_spherize_direction`, `emission_randomize_position` | ja | **neu** |
| Velocity over Lifetime: Linear (X, Y, Z, Local / World) | `directional_velocity_curve` | ja | |
| Velocity over Lifetime: Orbital, Radial | `orbit_velocity`, `radial_velocity` | nah | |
| Velocity over Lifetime: Speed Modifier | - | fehlt | PR 2 |
| Limit Velocity over Lifetime | `velocity_limit_curve`, `damping` | nah | PR 2 prüft |
| Inherit Velocity | `inherit_velocity_ratio` | nah | nur Konstante |
| Lifetime by Emitter Speed | - | fehlt | selten |
| Force over Lifetime | `gravity`, `linear_accel`, `radial_accel`, `tangential_accel` | nah | X/Y/Z-Kurven fehlen, PR 2 |
| Color over Lifetime | `color_ramp` | ja | |
| Color by Speed | - | fehlt | PR 2 |
| Size over Lifetime | `scale_curve` (auch XYZ) | ja | |
| Size by Speed | `scale_over_velocity` | nah | |
| Rotation over Lifetime | `angular_velocity` + Kurve | ja | |
| Rotation by Speed | - | fehlt | PR 2 |
| External Forces (Wind Zones) | - | fehlt | Wind-Kit-Paket prüfen |
| Noise (Strength, Frequency, Scroll, Damping, Octaves) | `turbulence_*` | nah | PR 2 |
| Collision: Planes / World | `GPUParticlesCollision3D` (SDF, Heightfield, Box, Sphere) | nah | keine Physik-Körper; Bounce, Dampen: ja |
| Collision: Lifetime Loss, Kill | `collision_mode` (Hide on contact) | nah | |
| Triggers | - | fehlt | PR 6 geprüft |
| Sub Emitters (Birth, Collision, Death) | `sub_emitter_*` | nah | Manual und "Inherit" fehlen |
| Texture Sheet Animation: Grid, Whole Sheet | `anim_speed`, `anim_offset`, `particles_anim_h_frames` im Material | nah | Import rechnet Zyklen um |
| Texture Sheet Animation: Single Row, Random Row | - | fehlt | PR 2 |
| Lights | - | fehlt | selten und teuer, später |
| Trails (Ratio, Lifetime, Width, Color) | `trail_enabled`, `trail_lifetime`, Ribbon-/Tube-Mesh | nah | |
| Custom Data | - | fehlt | `userdata`, später |
| Renderer: Billboard, Mesh | `draw_pass_1`, `BILLBOARD_PARTICLES` | ja | |
| Renderer: Stretched Billboard | - | fehlt | PR 2 (Speed Scale, Length Scale) |
| Renderer: Horizontal / Vertical Billboard | `transform_align`, Ausrichtung im Material | nah | |
| Renderer: Sort Mode, Min/Max Size, Pivot, Flip | `draw_order` | nah | Rest fehlt |
| Renderer: Material, Cast/Receive Shadows | Material, `GeometryInstance3D` | ja | |

## Stand dieses PR (Formen)

Das Partikelmaterial hat fünf neue Formen (Kegel, Halbkugel, Kreis, Kante, Rechteck) und den Schalter `particle_flag_direction_from_shape`. Bei Unity bestimmt die Form die Startrichtung (Kugel: nach außen, Kegel: im Öffnungswinkel, Box: geradeaus). Godots `direction` und `spread` gelten dann nicht mehr, die Startgeschwindigkeit (`initial_velocity_min/max`) bleibt. Dazu gibt es `emission_randomize_direction`, `emission_spherize_direction` und `emission_randomize_position` wie im Shape-Modul von Unity.

Bestehende Projekte ändern sich nicht: alle neuen Werte sind aus, die alten Formen werden nur anders gerechnet, wenn der Schalter an ist, und die Zufallsreihenfolge der alten Formen bleibt gleich (alte Spielstände mit festem Seed sehen gleich aus).
Der Shader enthält den neuen Code nur, wenn eine neue Form oder der Schalter gewählt ist.

Test: `tests/unity_particles/shapes_test.gd` rendert jede neue Form von der Seite (Befehl steht im Kopf der Datei) und speichert ein Bild.

## Plan der weiteren Schritte

1. **PR 2, Material:** Kraft über Lebensdauer (X/Y/Z-Kurven), Speed Modifier, Limit Velocity, Farbe und Rotation nach Tempo, Noise nach Unitys Parametern, Texture Sheet (Single / Random Row), Stretched Billboard.
2. **PR 3, `ParticleSystem3D`:** Dauer, Schleife, Start-Verzögerung, Bursts, Rate over Distance, `Play/Stop/Pause/Emit/Clear` wie bei Unity (für die C#-Schicht aus PR 7).
3. **PR 4, Import:** `.unity`/`.prefab` lesen (`ParticleSystem`, `ParticleSystemRenderer`), Kurven und Verläufe in Texturen backen, den Rest im Importbericht nennen. Baut auf `modules/unity_import` (PR 7) auf.
4. **PR 5, Tempo:** viele kleine Systeme, Schlafen und Culling außerhalb des Bildes, Pool, gemeinsame Draw Calls. Erst messen.
5. **VFX Graph:** zuerst prüfen, wie viel sich auf den Graph-Editor (VisualShader, Partikel-Knoten aus PR 123) abbilden lässt. Quellen nur Handbuch und frei lizenzierte Beispiele.
