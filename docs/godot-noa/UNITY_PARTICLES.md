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
| Main: Duration, Looping, Start Delay | `ParticleSystem3D`: `duration`, `looping`, `start_delay` | ja | **neu** (PR 3) |
| Main: Prewarm | `ParticleSystem3D.prewarm` | nah | nur, wenn die Engine selbst emittiert (keine Bursts) |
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
| Main: Max Particles | `ParticleSystem3D.max_particles` | ja | reserviert nur, was gebraucht wird |
| Main: Play On Awake, Stop Action | `ParticleSystem3D.play_on_awake`, Signal `finished`; `Play/Stop/Pause/Clear/Emit` | nah | Stop Action (Destroy/Disable) fehlt: auf `finished` reagieren |
| Main: Culling Mode | `visibility_aabb`; die Engine pausiert Unsichtbares von selbst | nah | „Nachholen“ fehlt (Unitys „Pause and Catch-up“) |
| Emission: Rate over Time | `ParticleSystem3D.rate_over_time` | nah | feste Rate, Kurve über die Dauer fehlt |
| Emission: Bursts (Zeit, Anzahl, Zyklen, Intervall, Wahrscheinlichkeit) | `ParticleSystem3D.bursts` (`ParticleBurst`) | ja | **neu** (PR 3) |
| Emission: Rate over Distance | `ParticleSystem3D.rate_over_distance` | nah | pro Bild gebündelt, nicht entlang des Wegs verteilt |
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
| Velocity over Lifetime: Speed Modifier | `speed_modifier_curve` | ja | **neu** (PR 2) |
| Limit Velocity over Lifetime | `velocity_limit_curve` (Obergrenze der Geschwindigkeit), `damping` | nah | Unitys "Dampen" und Achsen einzeln fehlen |
| Inherit Velocity | `inherit_velocity_ratio` | nah | nur Konstante |
| Lifetime by Emitter Speed | - | fehlt | selten |
| Force over Lifetime (X/Y/Z, Local/World) | `force_curve`, `force_scale`, `particle_flag_force_local_space` | ja | **neu** (PR 2); "Randomize" fehlt |
| Color over Lifetime | `color_ramp` | ja | |
| Color by Speed | `color_by_speed_ramp`, `color_by_speed_range` | ja | **neu** (PR 2) |
| Size over Lifetime | `scale_curve` (auch XYZ) | ja | |
| Size by Speed | `scale_over_velocity` | nah | |
| Rotation over Lifetime | `angular_velocity` + Kurve | ja | |
| Rotation by Speed | `rotation_by_speed_curve`, `rotation_by_speed_range` | ja | **neu** (PR 2) |
| External Forces (Wind Zones) | - | fehlt | Wind-Kit-Paket prüfen |
| Noise (Strength, Frequency, Scroll, Damping, Octaves) | `noise_*` (und das alte `turbulence_*`) | nah | **neu** (PR 2), eigene Rechnung (Wertrauschen), Unitys genaue Formel ist nicht dokumentiert; Remap, Quality, Strength-Kurve, Rotation/Size Amount fehlen |
| Collision: Planes / World | `GPUParticlesCollision3D` (SDF, Heightfield, Box, Sphere) | nah | keine Physik-Körper; Bounce, Dampen: ja |
| Collision: Lifetime Loss, Kill | `collision_mode` (Hide on contact) | nah | |
| Triggers | - | fehlt | PR 6 geprüft |
| Sub Emitters (Birth, Collision, Death) | `sub_emitter_*` | nah | Manual und "Inherit" fehlen |
| Texture Sheet Animation: Grid, Whole Sheet | `anim_speed`, `anim_offset`, `particles_anim_h_frames` im Material | nah | Import rechnet Zyklen um |
| Texture Sheet Animation: Single Row, Random Row | `anim_row_mode`, `anim_rows`, `anim_row` | ja | **neu** (PR 2) |
| Lights | - | fehlt | selten und teuer, später |
| Trails (Ratio, Lifetime, Width, Color) | `trail_enabled`, `trail_lifetime`, Ribbon-/Tube-Mesh | nah | |
| Custom Data | - | fehlt | `userdata`, später |
| Renderer: Billboard, Mesh | `draw_pass_1`, `BILLBOARD_PARTICLES` | ja | |
| Renderer: Stretched Billboard (Length Scale, Speed Scale) | `particle_flag_stretch_to_velocity`, `stretch_length_scale`, `stretch_speed_scale` + `transform_align = Z_BILLBOARD_Y_TO_VELOCITY` | ja | **neu** (PR 2); Material ohne Billboard-Modus |
| Renderer: Horizontal / Vertical Billboard | `QuadMesh.orientation = FACE_Y` / `BILLBOARD_FIXED_Y` | ja | |
| Renderer: Sort Mode, Min/Max Size, Pivot, Flip | `draw_order` | nah | Rest fehlt |
| Renderer: Material, Cast/Receive Shadows | Material, `GeometryInstance3D` | ja | |

## Stand dieses PR (Formen)

Das Partikelmaterial hat fünf neue Formen (Kegel, Halbkugel, Kreis, Kante, Rechteck) und den Schalter `particle_flag_direction_from_shape`. Bei Unity bestimmt die Form die Startrichtung (Kugel: nach außen, Kegel: im Öffnungswinkel, Box: geradeaus). Godots `direction` und `spread` gelten dann nicht mehr, die Startgeschwindigkeit (`initial_velocity_min/max`) bleibt. Dazu gibt es `emission_randomize_direction`, `emission_spherize_direction` und `emission_randomize_position` wie im Shape-Modul von Unity.

Bestehende Projekte ändern sich nicht: alle neuen Werte sind aus, die alten Formen werden nur anders gerechnet, wenn der Schalter an ist, und die Zufallsreihenfolge der alten Formen bleibt gleich (alte Spielstände mit festem Seed sehen gleich aus).
Der Shader enthält den neuen Code nur, wenn eine neue Form oder der Schalter gewählt ist.

Test: `tests/unity_particles/shapes_test.gd` rendert jede neue Form von der Seite (Befehl steht im Kopf der Datei) und speichert ein Bild.

## Stand PR 2 (Module im Material)

Neu im `ParticleProcessMaterial`, Gruppe "Unity Modules": Force over Lifetime, Speed Modifier, Color by Speed, Rotation by Speed, Noise, Texture-Sheet-Zeilen und gestrecktes Billboard. Alle sind aus, solange nichts gesetzt ist; der Shader enthält ihren Code nur, wenn sie benutzt werden (je ein Bit im Shader-Schlüssel, die Struktur bleibt unter 64 Bit).

Wichtig für den Bau von Hand und den Import:
- **Kurven brauchen den richtigen Wertebereich.** `Curve` klemmt auf `min_value`/`max_value` (Standard 0 bis 1). Eine Kraft von 4 m/s² oder 720 Grad/s braucht `max_value = 4` beziehungsweise `720`, sonst wird sie auf 1 abgeschnitten. Der Import setzt den Bereich aus den Unity-Kurven.
- **Gestrecktes Billboard** braucht `GPUParticles3D.transform_align = Z_BILLBOARD_Y_TO_VELOCITY` und ein Material ohne Billboard-Modus (die Engine dreht das Quad zur Kamera und entlang der Geschwindigkeit, das Partikelmaterial stellt die Länge).
- **Texture Sheet Zeilen:** `anim_rows` muss gleich `particles_anim_v_frames` des Materials sein.

Test: `tests/unity_particles/modules_test.gd` (zwölf Zellen mit je einem Modul und seinem Gegenstück ohne), Bilder für Vulkan und OpenGL in `/mnt/project-files/unity-particles/`.

## Stand PR 3 (`ParticleSystem3D`)

Neuer Knoten im Modul `particle_system` (`module_particle_system_enabled=no` schaltet ihn ab): ein `GPUParticles3D`, der den Zeitablauf des Unity-Systems fährt. Das Aussehen kommt weiter vom Partikelmaterial; der Knoten entscheidet, **wann** emittiert wird.

- **Zwei Wege:** Ohne Bursts und ohne `rate_over_distance` emittiert die Engine selbst (gleichmäßig, `rate_over_time` je Sekunde, billigster Weg). Mit Bursts, `rate_over_distance` oder nach `emit()` emittiert der Knoten jedes Partikel selbst mit `emit_particle()`. Die eigene Emission der Engine ist dann aus: Godot schaltet sie beim ersten `emit_particle()` ohnehin ab und räumt alle Partikel weg, beides gleichzeitig geht nicht.
- **Platz:** `amount` wird aus Rate, Bursts und `lifetime` geschätzt (höchstens `max_particles`). `lifetime` muss die längste Lebensdauer sein; kürzere macht `lifetime_randomness` am Material.
- **Compatibility-Renderer (OpenGL):** kann keine Partikel von Hand emittieren. Dort fährt der Knoten die Bursts über die Engine-Emission: ein einzelner, nicht schleifender Burst wird zu `one_shot` + `explosiveness 1` (Zeitpunkt = `start_delay` + Burst-Zeit), alle anderen Bursts werden gleichmäßig über die Schleife als zusätzliche Rate verteilt (richtige Menge, nicht der richtige Augenblick). `rate_over_distance` und `emit()` tun dort nichts; der Knoten warnt im Editor und einmal zur Laufzeit.
- **Von `GPUParticles3D` versteckt:** `emitting`, `amount`, `amount_ratio`, `one_shot`, `explosiveness`, `preprocess` (gehören dem Zeitablauf).
- **API wie Unity:** `play()`, `stop(behavior)`, `pause()`, `clear()`, `emit(count)`, `is_playing()`, `is_paused()`, `is_stopped()`; Signal `finished`, wenn nach dem Ende eines nicht schleifenden Systems alle Partikel verschwunden sind. `pause()` setzt `speed_scale` auf 0, bis `play()` weitermacht.
- **Vorschau im Editor:** `edit_preview` lässt das System im Editor laufen und startet es bei jeder Änderung neu. Die Wiedergabe-Knöpfe der `GPUParticles3D`-Leiste wirken nicht auf den Zeitablauf dieses Knotens (Vorschau im Editor ist noch ohne eigene Leiste).

Test: `tests/unity_particles/timeline_test.gd` (Rate, einzelner Burst, drei Bursts mit Zyklen, Rate over Distance, Startverzögerung, `emit()`), Bilder in `/mnt/project-files/unity-particles/` (`zeitlinie-vulkan-lavapipe.png`, `zeitlinie-opengl-llvmpipe.png`).

## Stand PR 5 (Tempo)

Zuerst gemessen, dann gebaut. Die Cloud hat nur eine Software-GPU (lavapipe): die absolute Bildzeit sagt dort nichts über eine echte Grafikkarte, belastbar sind Verhältnisse, Zeichenaufrufe und die CPU-Zeit des Renderers. Messwerkzeuge: `tests/unity_particles/bench_many.gd` (viele Systeme) und `bench_spawn.gd` (Effekte oft erzeugen).

| Messung | Ergebnis |
| --- | --- |
| 300 Systeme (je 20 Partikel) im Bild | 300 Zeichenaufrufe |
| dieselben 300 Systeme außerhalb der Sicht | 0 Zeichenaufrufe, Bildzeit wie ohne Systeme |
| 1000 `ParticleSystem3D` (Zeitablauf, Bursts) außerhalb der Sicht | nicht messbar mehr als ohne (Bildzeit 7 gegen 8 ms) |
| 300 Systeme sichtbar, Bursts von Hand emittiert gegen Engine-Emission | rund 30 % mehr Bildzeit (Software-GPU, nur als Richtwert) |
| 6 Effekte je Bild (je 3 Systeme) erzeugen und nach 1,2 s freigeben | CPU-Zeit des Renderers 3,25 ms je Bild |
| dieselbe Last über `ParticlePool` | 0,51 ms je Bild (rund 6-mal weniger) |

**Was die Engine schon tut:** Systeme außerhalb der Sicht und fertige Systeme werden nicht berechnet (der Renderer fordert die Berechnung nur für sichtbare Instanzen an und überspringt inaktive). Das ist Unitys „Culling Mode“; es muss nicht nachgebaut werden. Auch „GPU wo möglich“ gilt: `ParticleSystem3D` und der Import erzeugen `GPUParticles3D`; die CPU-Partikel bleiben für Skripte, die Partikel lesen.

**Neu:** `ParticlePool` (Modul `particle_system`): hält Instanzen einer Effekt-Szene bereit, `spawn(transform)` startet eine neu, fertige Effekte gehen von selbst zurück, `release()` und `auto_release_time` für Endlos-Effekte, bei vollem Pool wird die älteste Instanz wiederverwendet. Test: `tests/unity_particles/pool_test.gd` (ohne Fenster).

**Bewusst nicht gebaut:**
- *Zeichenaufrufe zusammenfassen:* jedes System hat eigene Puffer und einen eigenen Rechenschritt; zusammenfassen hieße den Partikel-Teil des Renderers umbauen. Ohne echte Grafikkarte nicht zu messen, deshalb erst am PC messen (`bench_many.gd`, `--count=1000`), dann entscheiden.
- *Abstands-Stufen (weniger Partikel in der Ferne):* ohne GPU-Messung nicht zu belegen.
- *Von Hand emittierte Partikel außerhalb der Sicht verwerfen:* ausprobiert (Sichtbarkeitsmelder am Knoten), im Test kein sichtbarer Unterschied, wieder verworfen.

## Stand PR 6 (Spawn wie im VFX Graph)

`ParticleSystem3D` bekommt die Begriffe des Spawn-Kontexts aus Unitys VFX Graph (Loop Duration, Loop Count, Delay Before/After Loop, Variable Spawn Rate):

| Neu | Wirkung |
| --- | --- |
| `loop_count` | Zahl der Schleifen, danach hört das System auf (`finished` kommt nach der letzten Lebensdauer). 0 = ohne Ende. |
| `delay_before_loop`, `delay_after_loop` | Pause vor und nach jeder Schleife, in der nichts emittiert wird. `start_delay` bleibt die einmalige Wartezeit nach `play()`. |
| `rate_curve` | Faktor auf `rate_over_time` über die Zeit der Schleife (x 0 bis 1). Variable Spawn Rate. |

Die Engine-Emission wird in den Pausen aus- und danach wieder eingeschaltet, deshalb brauchen Pausen und Schleifenzahl keinen Handbetrieb. Nur die Kurve braucht ihn (die Engine kann die Rate nicht ändern). Compatibility-Renderer: Kurve wird durch ihren Mittelwert ersetzt (Warnung im Inspektor). Test: `tests/unity_particles/spawn_test.gd` zählt Partikel-Pixel (Pause ohne Partikel, spätere Rate über 3-mal der frühen, Schleifenzahl 2 endet nach rund 1,8 s). Unity-Terminologie siehe `VFX_GRAPH_STUDIE.md`. Einen eigenen Spawn-Reiter im Shader-Editor gibt es nicht: die Felder stehen im Inspektor von `ParticleSystem3D`, das ist die Stelle, an der der Zeitablauf wohnt.

## Plan der weiteren Schritte

1. ~~**PR 2, Material:**~~ Kraft über Lebensdauer, Speed Modifier, Farbe und Rotation nach Tempo, Noise, Texture-Sheet-Zeilen, gestrecktes Billboard (dieser Stand).
2. ~~**PR 3, `ParticleSystem3D`:**~~ Dauer, Schleife, Startverzögerung, Bursts, Rate over Distance, `Play/Stop/Pause/Emit/Clear` (dieser Stand; die C#-Schicht aus PR 7 kann darauf aufsetzen).
3. **PR 4, Import:** `.unity`/`.prefab` lesen (`ParticleSystem`, `ParticleSystemRenderer`), Kurven und Verläufe in Texturen backen, den Rest im Importbericht nennen. Baut auf `modules/unity_import` (PR 7) auf.
4. ~~**PR 5, Tempo:**~~ gemessen, `ParticlePool` gebaut, Rest begründet offen (dieser Stand).
5. ~~**VFX Graph:**~~ Studie fertig, siehe `VFX_GRAPH_STUDIE.md` (Abbildung auf den Graph-Editor, Lücken, Vorschlag in Schritten). Bauen erst nach Noas Entscheidung.
