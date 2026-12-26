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

## Nach den Änderungen dieses PRs

Gleicher Aufbau. Spalten: Audio-Thread / Hauptthread, Prozent eines Kerns.

| Quellen | Fall | vorher | nach Stufe 1 (immer an) | mit `audio/voices/virtual_loops` und `inaudible_threshold_db = -70` |
|---|---|---|---|---|
| 500 | nah | 29,1 / 9,1 | 25,1 / 1,9 | 26,7 / 2,2 |
| 500 | fern | 12,5 / 5,0 | 10,5 / 2,0 | 0 / 2,5 |
| 500 | leise (-80 dB) | 26,9 / 8,9 | 27,1 / 2,1 | 1,3 / 3,0 |
| 2000 | nah | 61,7 / 75,0 | 59,8 / 5,8 | 62,7 / 6,5 |
| 2000 | fern | 43,2 / 49,3 | 39,5 / 6,0 | 1,0 / 7,6 |
| 2000 | leise (-80 dB) | 58,4 / 76,7 | 59,5 / 5,1 | 3,6 / 7,0 |

Was gemacht wurde:

1. **Suche in der Wiedergabeliste** (`AudioServer::_find_playback_list_node`) lief für jeden Aufruf durch die ganze Liste. Jetzt merkt sich die Wiedergabe ihren Eintrag. Das machte den Hauptthread bei vielen Quellen quadratisch langsam (2000 Quellen: 75 % auf 6 %). Gleicher Klang.
2. **Unveränderte Updates auslassen:** steht der Hörer still, schickt der Player nichts mehr an den Audio-Server (jeder Aufruf legt Speicher an). Gleicher Klang.
3. **Stille Pegel überspringen** und gleichbleibende Pegel ohne Rampe mischen. Exakt gleicher Klang (bei Nullpegel entfällt nur das Addieren von null; ein NaN aus dem Stream vergiftet den Bus nicht mehr).
4. **Lautsprecher-Tabelle (Spcap)** wird einmal gebaut statt bei jedem Update.
5. **Virtuelle Schleifen** (`audio/voices/virtual_loops`, Standard aus): eine Schleife mit Pegel null wird weder dekodiert noch gemischt. Kommt sie zurück, springt sie dorthin, wo sie jetzt wäre (geprüft: Position nach dem Zurückkommen gleich der einer ständig hörbaren Kontrollquelle). Für WAV (PCM, vorwärts), Ogg Vorbis und MP3. `audio/voices/inaudible_threshold_db` setzt zu leise Quellen auf exakt null (Standard -120 dB, weit unter dem Hörbaren; um -70 dB sparen große Szenen viel).

Übrig bleibt: viele *nahe, hörbare* Quellen kosten wie bisher (Dekodieren und Mischen). Dafür kommen Priorität und Grenzen (maximale echte Stimmen, maximale Stimmen je Klang).

## Stimmenlimit und Priorität

`audio/voices/max_real_voices` (alle 2D/3D-Player) und `audio/voices/max_per_sound` (gleicher Stream, z. B. 8 gleiche Schritte), beide Standard 0 = kein Limit. `AudioStreamPlayer2D/3D.priority` (0 = wichtigste, Standard 128). Es zählen zuerst die Priorität, dann die Lautstärke am Hörer; wer schon echt ist, bleibt (Bonus 1,4), damit zwei gleich laute Stimmen nicht jedes Bild wechseln. Stumm gestellte Stimmen laufen leise weiter (Schleifen werden mit `virtual_loops` nicht einmal dekodiert) und sind rechtzeitig wieder da.

Test (Cloud): 100 gleiche Töne in 2 bis 101 m Abstand, RMS der Aufnahme: alle 100 = 0,889; nur die 8 nächsten existieren = 0,3661; alle 100 mit `max_per_sound=8` = 0,3661; dasselbe, aber die fernste Quelle hat Priorität 0 = 0,3249 (die fernste ersetzt die achte).

## Kopfhörer-Modus (`audio/general/3d_binaural_headphones`)

500 hörbare 3D-Quellen, Dummy-Treiber: Audio-Thread 26,4 % ohne, 37,8 % mit Kopfhörer-Modus (je Stimme eine Verzögerung für beide Ohren und je ein Tiefpass). Hauptthread unverändert (2,2 % / 2,3 %). Bei 2000 Quellen 55,9 % gegen 64,7 %.
