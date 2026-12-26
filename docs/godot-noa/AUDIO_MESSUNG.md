# Audio: Messung vieler Quellen

Messaufbau: Cloud-Container, 4 Kerne, Build `target=editor optimize=speed`, `--headless --audio-driver Dummy`, `Engine.max_fps = 60`.
n Player (`AudioStreamPlayer3D`, WAV mono 44,1 kHz, Schleife, Standardwerte) werden gestartet, 3 s Pause, dann 8 s CPU-Zeit je Thread aus `/proc/self/task/*/stat`. Angaben in Prozent eines Kerns. Messskript: `tools/godot-noa/audio_bench/`.

Ausgangslage (Stand vor den Optimierungen):

| Quellen | Fall | Audio-Thread | Hauptthread | Summe |
|---|---|---|---|---|
| 0 | - | 0 | 0,6 | 0,6 |
| 100 | nah | 6,9 | 1,5 | 8,4 |
| 100 | fern (max_distance 100, Quellen 300 m weg) | 2,6 | 1,1 | 3,7 |
| 100 | leise (-80 dB) | 7,7 | 1,6 | 9,4 |
| 500 | nah | 29,1 | 9,1 | 38,2 |
| 500 | fern | 12,5 | 5,0 | 17,5 |
| 500 | leise | 26,9 | 8,9 | 35,8 |
| 2000 | nah | 61,7 | 75,0 | 136,7 |
| 2000 | fern | 43,2 | 49,3 | 92,4 |
| 2000 | leise | 58,4 | 76,7 | 135,1 |

Befunde:

- Eine leise Quelle (-80 dB, null Lautstärke auf allen Kanälen) kostet genauso viel wie eine nahe. Der Mixer dekodiert und mischt jede laufende Wiedergabe in jedem Schritt, auch mit Lautstärke 0.
- Eine Quelle außerhalb von `max_distance` wird weiter dekodiert, nur der Mischteil fällt weg (rund 60 % der Kosten bleiben).
- Der Hauptthread rechnet für jede Quelle in jedem Mischschritt die Position, das Panning und die Bereichsabfrage neu (bei 2000 Quellen 75 % eines Kerns).
- Je Quelle und Schritt wird die Speaker-Matrix (`Spcap`) neu aufgebaut, mit Speicherzuweisung.
