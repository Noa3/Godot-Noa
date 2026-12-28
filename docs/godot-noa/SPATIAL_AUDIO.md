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

## Verdeckung durch Wände (AudioOcclusion3D / AudioOcclusion2D)

Ein Kindknoten eines `AudioStreamPlayer3D` (auch `AudioShapePlayer3D`) oder `AudioStreamPlayer2D`. Pro Hörer werden Strahlen vom Hörer zur Quelle durch die Physikwelt geschickt und die durchquerten Wände gezählt (nach jedem Treffer geht der Strahl hinter der Wand weiter, höchstens `max_walls`). Jede Wand macht den Klang um `volume_per_wall_db` leiser (3D zusätzlich dumpfer, `filter_per_wall_db`, über den Dämpfungsfilter des Players). Mit `ray_count` > 1 gehen weitere Strahlen neben die Quelle, das Ergebnis ist der Mittelwert, ein Klang halb hinter einer Ecke ist also nur halb verdeckt. Der Wert wird über `smoothing` (Standard 0,15 s) angeglichen, es gibt kein Knacken.

- Ohne den Knoten ändert sich nichts. `enabled = false` kostet nichts.
- Quellen außerhalb von `max_distance` schicken keine Strahlen.
- Die Fläche, auf der die Quelle sitzt, zählt nicht (`source_clearance`).
- Budget: `audio/occlusion/max_queries_per_frame` (Standard 64) für alle Knoten zusammen. Neue Quellen kommen zuerst dran, das Auffrischen bekannter Werte darf höchstens die Hälfte nutzen. Bei mehr Knoten als das Budget erlaubt, wird seltener aufgefrischt. Der Wert zwischendurch bleibt, geglättet.
- Eigene Knoten für andere Effekte (zum Beispiel Räume) können von `AudioSourceModifier3D/2D` erben.

Messung (Dummy-Treiber, Sinus plus 6 kHz, Wand zwischen Hörer und Quelle, Wand wird bei 2 s entfernt und bei 4 s wieder eingesetzt):

| | Pegel (RMS) | Hochton-Anteil |
|---|---|---|
| ohne Wand | 0,1036 | 0,0609 |
| mit Wand | 0,0379 (-8,7 dB) | 0,0073 (-18 dB) |

Der Übergang dauert etwa 0,5 s ohne Sprung. 2D: -6 dB pro Wand, ebenso glatt. 400 verdeckte Quellen: Physikschritt 1,1 ms im Mittel mit Budget 64, alle Werte nach etwa 5 s bekannt.

## Lautsprechermodus und Kopfhörer

**Wählbarer Modus.** `audio/driver/speaker_mode` (Standard „Automatisch“) oder zur Laufzeit `AudioServer.set_speaker_mode_override(mode)`. Das Spiel mischt dann für Stereo, 3.1, 5.1 oder 7.1 und rechnet das Ergebnis auf die Kanäle des Geräts um (`servers/audio/audio_speaker_convert.*`): mehr Kanäle als das Gerät werden abgemischt (Mitte und hintere Kanäle mit 0,707 nach links und rechts, den Subwoofer-Kanal lässt man weg, weil Godots LFE jeden 3D-Ton voll bekommt), weniger Kanäle spielen nur über die vorderen Lautsprecher. So kann ein Spiel eine Lautsprecherwahl anbieten, und ein Entwickler ohne 5.1-Anlage hört, wie sein Mix auf zwei Lautsprechern klingt. Ohne die Einstellung ändert sich nichts.

Gemessen (Dummy-Treiber, Quelle hinten links, Effektivwerte je Ausgangskanal):

| Fall | L | R | C | LFE | RL | RR |
|---|---|---|---|---|---|---|
| Gerät 5.1, automatisch | 0,082 | 0,000 | 0,023 | 0,259 | 0,219 | 0,109 |
| Gerät Stereo, Spiel 5.1 | 0,253 | 0,094 | | | | |
| Gerät 5.1, Spiel Stereo | 0,219 | 0,139 | 0 | 0 | 0 | 0 |

(0,253 = 0,082 + 0,707 · 0,023 + 0,707 · 0,219, die Abmischung stimmt.)

**Mitte und LFE je Quelle.** `AudioStreamPlayer3D.surround_center_level` und `surround_lfe_level` (0 bis 1, Standard 1). Mitte 0,5 halbiert den Mittenkanal (0,158 auf 0,079), LFE 0 schaltet den Subwoofer für diesen Ton ab. Für Busse kommt das mit dem Mixer-Thread.

**Kopfhörer-Modus.** `audio/general/3d_binaural_headphones` (aus) oder `AudioServer.set_binaural_headphones(true)`. Bei Stereo-Ausgabe bekommt jede 3D-Quelle Laufzeit und Dämpfung zwischen den Ohren: das abgewandte Ohr hört später (bis ca. 0,66 ms, Woodworth-Formel) und dumpfer (Tiefpass bis ca. 1,8 kHz bei seitlichen Quellen), Quellen von hinten sind auf beiden Ohren etwas dumpfer. Breite Quellen (`spread`) bekommen weniger davon. Musik, Oberflächentöne, 2D-Töne und Busse bleiben unberührt. Das ist die leichte Variante ohne gespeicherte Kopfmodelle (keine Lizenzfrage); Steam Audio (HRTF) wäre die genauere hinter derselben Einstellung.

Gemessen (Sinus 440 Hz + 6 kHz, Quelle 3 m rechts): linkes Ohr 30 Samples (0,68 ms) später und 6-kHz-Anteil -11 dB gegenüber rechts. Beim Kreisen einer Quelle um den Hörer (2 m, 3 s je Runde) wird der Pegelverlauf nicht rauer als ohne Modus (zweite Differenz 502 gegen 500, links). Kosten: 500 gleichzeitig hörbare 3D-Stimmen 26,4 % → 37,8 % eines Kerns im Audio-Thread (ca. +0,02 % je Stimme).

**Nicht gemacht.** Eine Aufweitung für zwei Lautsprecher (Crosstalk-Auslöschung) ist nicht dabei: sie klingt nur auf der Mittelachse gut, und ein Mid/Side-Effekt für Busse gibt es schon (`AudioEffectStereoEnhance`).

**Test.** `tools/godot-noa/speaker_test` (siehe README dort): spielt jeden Lautsprecher mit eigener Anzahl Pieptöne und schreibt den Namen auf den Bildschirm, mit Auswahl des Modus und des Kopfhörer-Modus.
