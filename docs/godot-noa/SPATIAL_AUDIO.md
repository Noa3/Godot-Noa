# Sound im Raum: Quellen entlang einer Linie oder in einem Volumen

Modul `spatial_audio`, Knoten `AudioShapePlayer3D` und `AudioShapePlayer2D`.

## Wofür

Ein Bach, eine Straße, eine Küste, Regen oder ein Wald sind keine Punkte. Mit `AudioStreamPlayer3D` müsste man hunderte Quellen setzen. `AudioShapePlayer3D` ist **eine** Quelle mit **einer** Stimme: sie spielt immer von dem Punkt ihrer Form, der dem Spieler am nächsten ist, und wandert mit.

## Benutzen

1. Knoten `AudioShapePlayer3D` anlegen, `stream` setzen (wie beim normalen Player).
2. `source_shape` wählen:
   - `Path`: `path_node` auf einen `Path3D` zeigen lassen (der Bach). Die Kurve und der Transform des Pfads zählen.
   - `Box`, `Sphere`, `Capsule`: das Volumen steckt im Knoten selbst (`size`, `radius`, `height`), im Editor mit Griffen einstellbar.
   - `Area`: `area_node` auf eine `Area3D` zeigen lassen, deren Formen zählen (nutzt den Physik-Server).
3. Alle anderen Eigenschaften (Dämpfung, `unit_size`, `max_distance`, Bus, Polyphonie) gelten wie beim normalen Player und beziehen sich auf den Abstand zum nächsten Punkt.

In 2D genauso mit `AudioShapePlayer2D` (`Path2D`, `Rect`, `Circle`, `Capsule`).

## Wie es klingt

- **Nahe Punkt folgt weich.** Der Abstand und die Richtung werden relativ zum Spieler geglättet (`follow_smoothing`, Standard 0,1 s). Wer neben dem Bach entlanggeht, hört keine Verzögerung. Springt der nächste Punkt (Kurve, zwei Arme eines Pfads), schwenkt der Klang in einem kurzen Bogen um den Spieler, ohne Knacken und ohne laut zu werden.
- **Breite.** Im Volumen kommt der Klang von überall (kein Panning). Nah an einer breiten Quelle ebenso, mit wachsendem Abstand wird er wieder richtungsbezogen. Wie breit die Quelle wirkt, steuert `spread_radius` (0 = automatisch: schmalster Teil des Volumens, bei Pfaden 2 m).
- Doppler und Abstrahlwinkel gibt es hier nicht (kein einzelner Ort oder keine einzelne Richtung).
- Ist die Form nicht nutzbar (kein Pfad gesetzt), verhält sich der Knoten wie ein normaler Player am Ort des Knotens.

## Technik

`AudioStreamPlayer3D` und `AudioStreamPlayer2D` haben einen kleinen Einhängepunkt (`_get_emitter_for_listener`), der pro Hörer Ort, Breite und eine zusätzliche Lautstärke/Filterung liefern darf. Ohne Unterklasse ändert sich nichts am Klang bestehender Projekte. Das Modul ist abschaltbar, ein exportiertes Spiel ohne diese Knoten enthält es nicht.

Dieselbe Stelle nutzt später die Verdeckung durch Wände (zusätzliche Dämpfung je Quelle).

## Messungen

Siehe `docs/godot-noa/AUDIO_MESSUNG.md` (Ausgangslage mit 100, 500 und 2000 Quellen).
