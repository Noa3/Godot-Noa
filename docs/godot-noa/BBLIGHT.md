# BBLight: Licht in Echtzeit ohne Vorberechnung

BBLight (Budget Based Light) ist der Name für alles, was Godot-Noa an Echtzeit-Beleuchtung
ohne Baken (Lightmaps) dazubaut. Das Ziel: indirektes Licht, das auf normalen Karten läuft,
sich mit der Szene ändert, möglichst wenig leckt und sich über ein Zeitbudget skalieren lässt.
Quellen sind nur öffentliche Paper, Vorträge und Dokumentation. Es wird kein Unity- oder
Unreal-Code angesehen oder kopiert.

## Kurzfassung

- **Godot hat schon eine Echtzeit-GI: SDFGI.** Sie ist von der Idee her nah an dem, was
  Lumen im Software-Modus und Unitys Surface-Cache-GI tun (Distanzfeld der Szene, Licht-Cache,
  Sonden). BBLight baut deshalb **kein zweites System daneben**, sondern verbessert SDFGI
  Schritt für Schritt an den Stellen, an denen es sichtbar schwächelt.
- **Stufe 1 (dieser PR): Sichtbarkeitstest für die Sonden.** Weniger Lichtlecken durch
  Wände, Decken und Böden. Abschaltbar, ohne Wirkung auf bestehende Projekte.
- Ein **komplett neues System** (Surface Cache mit Karten pro Mesh, Bildschirm-Sonden,
  Mesh-Distanzfelder) wäre Monate Arbeit und würde die Renderer-Dateien so stark verändern,
  dass jedes Godot-Update zum Konflikt wird. Das empfehle ich **nicht** als ersten Schritt.
  Einzelne Teile davon (Mesh-Distanzfelder, Detail-Pass) kommen als spätere Stufen, siehe unten.

## Was Godot (dieser Fork) heute hat

Geprüft an Quellcode und Klassenreferenz, nicht aus dem Gedächtnis.

| Verfahren | Was es kann | Wo es sichtbar schwächelt |
|---|---|---|
| **SDFGI** (nur Forward+) | Echtzeit, keine Vorberechnung. Kaskaden von 128³-Distanzfeld um die Kamera, Licht-Cache je Zelle, Sonden alle 16 Zellen (bei 0,2 m Zelle also alle 3,2 m) mit je 16 bis 128 Strahlen pro Frame, zeitlich gemittelt. Dynamische Lichter gehen. | Nur statische Geometrie trägt bei: **bewegte Objekte werfen kein Licht zurück und verdecken keins** (steht so in der Klassenreferenz). **Lichtlecken** durch dünne Wände, besonders im Inneren. Die eingebaute Gegenmaßnahme `use_occlusion` macht dunkle Flecken. Grob: Sonden alle 3,2 m, kleine Details im indirekten Licht fehlen. Teuer für iGPUs und Handys, nur Forward+. |
| **VoxelGI** | Gebacken, aber dynamische Objekte können beitragen. | Eine Box pro Volumen, Vorberechnung nötig, skaliert nicht auf große Welten. |
| **LightmapGI** | Beste Qualität, billig zur Laufzeit. | Nur statisch, Backen dauert, nicht für prozedurale oder veränderte Welten. |
| **SSIL / SSAO / SSR** | Feine Details nah an der Oberfläche. | Nur, was auf dem Bildschirm zu sehen ist, kurze Reichweite. Ersetzen keine GI. |
| **Pfadverfolgung** (Fork, NVIDIA-Port) | Richtig, auch dynamisch und ohne Lecks. | Braucht Raytracing-Hardware und viel Rechenzeit, für schwächere Karten keine Lösung. |

Daraus ergeben sich die Lücken, die BBLight schließen soll:

1. Lichtlecken (leicht zu sehen, sehr störend in Innenräumen).
2. Bewegte Objekte tragen nichts bei (Türen, Fahrzeuge, Figuren mit hellen Flächen).
3. Zu wenig feines indirektes Licht (Ecken, unter Möbeln).
4. Langsame Reaktion auf Lichtänderungen bei niedriger Strahlenzahl.
5. Für schwache Karten gibt es nichts Brauchbares außer Lightmaps.

## Welcher Ansatz? Die Alternativen

| Ansatz | Bild | Aufwand | Konflikt mit Godot-Updates | Urteil |
|---|---|---|---|---|
| **SDFGI ausbauen** (gewählt) | gut, wo es heute schwächelt | klein bis mittel je Stufe | gering (ein Compute-Shader, ein paar Einstellungen) | **ja** |
| Surface Cache + Bildschirm-Sonden (Lumen-Stil) | sehr gut | sehr groß: Karten je Mesh, Atlas, Cache-Beleuchtung, Mesh-Distanzfelder, Denoiser | hoch (Szenen-Shader, Mesh-Import, Renderer) | nein, erst wenn Noa es ausdrücklich will |
| DDGI mit Distanz-Momenten (Majercik et al.) | gut gegen Lecks | mittel | mittel | passt schlecht: SDFGI-Sonden speichern wenige Strahlen als SH, für die Momente bräuchte man mehr |
| Radiance Cascades in 3D | vielversprechend | groß, Forschungsstand | mittel | beobachten, nicht bauen |
| Nur Bildschirm-Raum (SSGI) | mäßig | klein | gering | gibt es mit SSIL schon |
| Hardware-Raytracing für Sondenstrahlen | exakt, dynamisch | mittel, hängt am Pfadverfolgungs-Thread | gering | **später als Backend**, nur auf RT-Karten |

## Stufenplan

| Stufe | Inhalt | Aufwand | Stand |
|---|---|---|---|
| 1 | **Sondensichtbarkeit**: weniger Lecks | klein | **dieser PR** |
| 2 | **Zeitbudget**: Qualitätsstufen und ein Regler, der Strahlen, Konvergenzzeit, Kaskaden und Halbauflösung an eine Ziel-Bildzeit anpasst; Einbindung in die Qualitätsstufen (`RenderQuality`) | klein bis mittel | nächste Stufe |
| 3 | **Bewegte Objekte**: Mesh-Distanzfelder (Rang 8 in BILDQUALITAET.md) für wenige große bewegliche Objekte, einfach beleuchtet | groß | Noa entscheidet, ob |
| 4 | **Detail-Pass**: kurze Strahlen im Distanzfeld je Pixel bei halber oder Viertel-Auflösung, zeitlich gemittelt, über die vorhandene SSIL-Entrauschung | mittel bis groß | später |
| 5 | **RT-Backend**: Sondenstrahlen per Ray Query auf RT-Karten, SDF auf allen anderen | mittel | nach der Pfadverfolgung |

Stufe 3 und 4 sind die, die das Bild am meisten verbessern und am meisten Aufwand haben.
Bis dahin wird SDFGI nicht ersetzt, sondern bleibt der Unterbau.

## Stufe 1: Sondensichtbarkeit

**Problem.** SDFGI mischt für jeden Bildpunkt die 8 Sonden der umgebenden Zelle nach Abstand
und nach der Seite der Fläche. Eine Sonde hinter einer dünnen Wand zählt trotzdem voll mit.
Dadurch läuft helles Licht von draußen in einen geschlossenen Raum.

**Lösung.** Das Distanzfeld, gegen das die Sonden ohnehin verfolgt werden, ist im GI-Pass schon
gebunden. Für jede der 8 Sonden wird ein kurzer Strahl vom Bildpunkt zur Sonde durch das Feld
gelaufen (Sphere Tracing). Gemessen wird, **wie viel Weg im Festkörper liegt**, nicht wie nah
der Strahl an einer Fläche vorbeigeht. Ein Strahl, der den Boden nur streift, ist in Ordnung,
einer, der durch eine Wand geht, nicht. Das hält das Ergebnis glatt und ohne Muster im
Sondengitter. Ab etwa 1 Zelle Festkörper wird die Sonde ausgeblendet, ab 2 Zellen ist sie weg.

Zwei Details, die nötig waren:

- **Strahlstart abseits der Wand.** Ein Bildpunkt sitzt auf seiner Wand, an einer Ecke auf zwei
  oder drei. Der Strahl startet deshalb ein Stück weit entlang des Anstiegs des Distanzfelds
  (einmal je Bildpunkt, nicht je Sonde), sonst zählen die eigenen Wände als Hindernis und an
  den Ecken entstehen helle oder dunkle Linien. Der Anstieg wird über zwei Zellen gemessen,
  weil die Voxel neben einer Wand eine etwa eine Zelle dicke Schicht mit flachem Feld bilden.
- **Rückfall.** Ist keine einzige Sonde sichtbar (Bildpunkt direkt an einem großen Objekt),
  wird weich auf das normale SDFGI-Ergebnis zurückgeblendet. Es bleibt stetig statt schwarz.

**Einstellungen** (Projekteinstellungen, `rendering/global_illumination/bblight/`):

| Name | Standard | Wirkung |
|---|---|---|
| `enabled` | aus | Schalter. Aus = Bild wie bisher, kein Mehraufwand. |
| `quality` | 1 | Schritte je Strahl: Niedrig 6, Mittel 10, Hoch 16, Ultra 24. Im offenen Raum reichen 1 bis 3 Schritte, die Obergrenze zählt nur in verwinkelten Szenen. |
| `strength` | 1.0 | 0 = wirkungslos, 1 = Sonden hinter Wänden fast ganz weg. |

Die Werte werden jeden Frame gelesen, ein Spiel kann sie also zur Laufzeit mit
`ProjectSettings.set_setting()` umschalten (Spieler-Schalter). Das Modul `render_quality`
kann sie später in seine Stufen aufnehmen.

**Raus aus dem Build.** `scons bblight=no` lässt den Code und den Shader-Teil weg
(`BBLIGHT_DISABLED`). Im Build-Profil-Editor gibt es dazu die Option `bblight`; sie gilt als
benutzt, wenn `rendering/global_illumination/bblight/enabled` an ist, sonst lässt ein
schlanker Export-Build sie weg (gleiches Muster wie `raytracing`).

**Bestehende Projekte.** Standard ist aus. Mit `enabled = false` ist der Push-Constant-Wert 0
und der Shader überspringt alles; ein Lauf mit und einer ohne Schalter unterscheiden sich im
Test um höchstens 1/255 (Rauschen der Sonden). Das Compat- und Mobile-Rendering sind nicht
betroffen (SDFGI gibt es dort nicht).

**Grenzen.**

- Wirkt nur dort, wo SDFGI wirkt: Forward+, statische Geometrie im Distanzfeld.
- Das Feld ist so fein wie die Zelle der Kaskade (Standard 0,2 m in Kaskade 0). Wände, die
  dünner als etwa eine Zelle sind, sperren nur teilweise. Das ist bei SDFGI auch sonst so
  (Klassenreferenz: Wände dick genug machen).
- An einzelnen Ecken bleibt eine dünne, schwache Linie (Zellgröße), siehe Bild.
- Kosten: bis zu 8 Strahlen je Bildpunkt im GI-Pass. Gemessen ist nur in der Cloud mit
  Software-Vulkan, die echte Bildzeit auf der RTX 5090, 3080 und der iGPU fehlt noch.

## Test (Stand 2026-12-26)

Gebaut und gelaufen in der Cloud-VM mit Software-Vulkan (lavapipe, kein echter Grafikchip).
Projekt: `tests/bblight`.

```
godot --path tests/bblight --rendering-driver vulkan --rendering-method forward_plus -- --bb=1 --out=an.png
godot --path tests/bblight --rendering-driver vulkan --rendering-method forward_plus -- --bb=0 --out=aus.png
```

Weitere Argumente: `--quality=<0..3>`, `--strength=<f>`, `--door` (Tür in der Vorderwand),
`--cam=<in|out|door>`, `--thin=<m>` (Wanddicke, Standard 0,3), `--frames=<n>`. Das Skript
schreibt `MEAN_LUMA`, die mittlere Helligkeit des Bildes.

Die Szene: ein 6 × 6 × 3 m großer Raum mit 0,3 m dicken Wänden auf einem sonnenbeschienenen
Boden, Kamera innen. Ohne Tür sieht der Raum innen nur seine eigenen dunklen Wände, jedes Licht
im Bild ist also Leck.

| Fall | BBLight aus | BBLight an (Mittel) |
|---|---|---|
| Raum zu, Wand 0,3 m | 0,0202 | **0,0023** |
| Raum zu, Qualität Niedrig / Hoch / Ultra | | 0,0049 / 0,0024 / 0,0023 |
| Raum zu, Wand 0,2 m | 0,0597 | 0,0229 |
| Raum zu, Wand 0,1 m (halbe Zelle) | 0,0971 | 0,0351 |
| Raum mit Tür, Blick in den Raum | 0,0524 | 0,0494 |
| Raum mit Tür, Blick zur Tür | 0,0869 | 0,0884 |
| Außenansicht auf den Raum | 0,7533 | 0,7545 |

Heißt: Lecks gehen um etwa 85 bis 90 Prozent zurück, wo SDFGI die Wand sehen kann, und was
wirklich Licht bekommt (Raum mit Tür, Außenansicht) bleibt fast gleich hell. Vergleichsbild:
`/mnt/project-files/bblight/bblight-lichtlecks-vergleich.png` (obere Reihe 6-fach aufgehellt).
Ohne `BBLIGHT_VISIBILITY` im Shader übersetzt das Programm fehlerfrei und liefert das Bild
wie bisher.

Nicht getestet: echte GPU und Bildzeit, Mehrfachansicht (VR), Half-Resolution-GI,
Zusammenspiel mit `use_occlusion`, große Szenen mit mehreren Kaskaden-Übergängen,
Atmosphäre, Gelände (BBTerrain) und Wetter. Gelände mit Höhen aus dem Shader wird von SDFGI
nicht voxelisiert, dort ändert BBLight nichts (offener Punkt aus dem Gelände-Thread).

## Dateien

- `servers/rendering/renderer_rd/shaders/environment/gi.glsl`: `bblight_*`-Funktionen und
  Einbindung in `sdfvoxel_gi_process` (alles unter `BBLIGHT_VISIBILITY`).
- `servers/rendering/renderer_rd/environment/gi.cpp/.h`: Einstellungen lesen, Push-Constant
  (`bblight_steps`, `bblight_strength` in den vorher ungenutzten Feldern), Define.
- `servers/rendering/rendering_server.cpp`, `doc/classes/ProjectSettings.xml`: Einstellungen.
- `SConstruct`, `editor/settings/editor_build_profile.*`: Build-Schalter `bblight`.
- `tests/bblight`: Testprojekt.
