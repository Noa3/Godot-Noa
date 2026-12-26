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

## Stille Quellen und Stimmenlimit: Standard für neue Projekte

Messung auf Noas PC (Dummy-Treiber, 2000 Quellen, Hauptthread + Audio-Thread in % eines Kerns, vor und nach PR 224): hörbar 56,6 + 53,5 vor, 3,1 + 53,4 nach; außer Reichweite 44,7 + 33,4 vor, 2,2 + 27,6 nach; still 52,1 + 54,0 vor, 2,1 + 51,1 nach. Der Hauptthread ist gelöst, der Audio-Thread ist der Rest, weil `audio/voices/virtual_loops` standardmäßig aus ist.

Cloud-Messung mit allen Einstellungen (2000 Quellen, `bench.gd`), Hauptthread + Audio-Thread:

| Fall | Einstellungen | Ergebnis |
|---|---|---|
| still (-80 dB) | Standard (aus, -120 dB) | 6,4 + 59,2 |
| still | `virtual_loops` an, Schwelle -120 | 6,1 + 60,2 (hilft nicht: -80 dB ist nicht null) |
| still | `virtual_loops` an, Schwelle -80 | 7,9 + 16,8 |
| still | `virtual_loops` an, Schwelle -70 | 7,5 + 3,2 |
| außer Reichweite (100 m) | aus / an mit -70 | 6,1 + 38,7 / 6,5 + 1,0 |

`virtual_loops` allein reicht also nicht: Quellen, die nur leise gestellt sind (z. B. `volume_db = -80`), sind nicht exakt null und werden erst mit `inaudible_threshold_db` ab -70 übersprungen. -70 dB liegt unter der Auflösung von 16 Bit und ist unter jedem Nutzsignal nicht zu hören. Darum bekommen **neue Projekte** beide Werte vom Projektassistenten (`audio/voices/virtual_loops = true`, `audio/voices/inaudible_threshold_db = -70`); bestehende Projekte behalten ihre Einstellung (aus, -120), eine Vorlage kann beides überschreiben.

Hörbare Quellen (2000 nahe Quellen, `virtual_loops` an, Schwelle -70), Hauptthread + Audio-Thread, je nach `audio/voices/max_real_voices`:

| Limit | Hauptthread | Audio-Thread |
|---|---|---|
| keins | 5,5 % | 60,4 % |
| 256 | 8,7 % | 19,1 % |
| 128 | 11,2 % | 14,1 % |
| 64 | 10,7 % | 8,7 % |
| 32 | 10,9 % | 6,7 % |

Der Hauptthread steigt bei einem Limit etwas (die Sortierung der 2000 Meldungen je Bild). Mit 500 Quellen: 28,7 % ohne Limit, 4,4 % mit 64.

**Empfehlung:** Desktop 128 (bei 2000 Quellen 14 % eines Kerns im Audio-Thread), Telefon 32 (7 % in der Cloud, Telefonkerne sind langsamer, darum 32 und auf dem Gerät prüfen). Dazu `max_per_sound` 8 bis 16, damit zum Beispiel 50 gleiche Schritte nicht alle Stimmen belegen. Das Limit bleibt standardmäßig aus (0), weil es hörbar ist; die Zahlen stehen in der Beschreibung der Einstellung.
