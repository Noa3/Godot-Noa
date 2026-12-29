# BBLight: Licht in Echtzeit ohne Vorberechnung

BBLight (Budget Based Light) ist der Name für alles, was Godot-Noa an Echtzeit-Beleuchtung
ohne Baken (Lightmaps) dazubaut. Das Ziel: indirektes Licht, das auf normalen Karten läuft,
sich mit der Szene ändert, möglichst wenig leckt und sich über ein Zeitbudget skalieren lässt.
Quellen sind nur öffentliche Paper, Vorträge und Dokumentation. Es wird kein Unity- oder
Unreal-Code angesehen oder kopiert.

Eine Übersicht aller GI-Wege im Quellcode (Kosten, Schwächen, Empfehlung zur Basis) steht in
[GI_REVIEW.md](GI_REVIEW.md) (englisch).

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
| 2 | **Zeitbudget**: eine Leiter mit 5 GI-Stufen und ein Regler, der anhand der gemessenen GPU-Zeit eine Stufe wählt; eingebunden in die Qualitätsstufen Low bis Ultra (`RenderQuality`) | klein bis mittel | **eigener PR, auf PR 151 gestapelt** |
| 3a | **Bewegte Objekte, Verdeckung**: die Formen aus `SDFShadowProxy3D` (PR 270) werden jeden Frame ins Distanzfeld geschrieben | klein | **eigener PR, auf PR 154 gestapelt, enthält PR 270** |
| 3b-1 | **Automatische Proxies**: jedes bewegte Mesh (GI-Modus Dynamisch) bekommt selbst einen Kasten, nichts von Hand | klein | **eigener PR, auf PR 319 gestapelt** |
| 3c | **Bewegte Objekte werfen Licht zurück** und werfen Schatten in die GI-Lichttexturen | mittel | **eigener PR, auf 3b-2 (dritte Scheibe) gestapelt** |
| 3b-2 | **Bewegte Objekte, Mesh-Distanzfelder** (Rang 8 in BILDQUALITAET.md) für kleine und bewegliche Objekte mit eigener Form | groß | nach 3a, Noa hat zugestimmt |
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
  oder drei. Der Strahl startet deshalb eine Zelle weiter entlang der Flächennormale (die immer
  zur offenen Seite zeigt), sonst zählen die eigenen Wände als Hindernis. (Die erste Fassung schob den
  Start entlang des Anstiegs des Distanzfelds; an Ecken hat der Anstieg keine klare Richtung und der Start
  landete in der Wand. Auf echter Hardware zeigten sich dadurch Linien von einer Zelle Breite an allen
  Raumkanten.) Festkörper zählt nur, wenn der Strahl wirklich darin liegt, nicht schon in der Nähe einer
  zweiten Wand.
- **Nie ganz null.** Das Gewicht einer Sonde fällt stetig mit der Länge im Festkörper (eine Zelle: 1/64). Sind in einer Ecke
  alle Sonden gesperrt, gewinnen die am wenigsten gesperrten, statt dass auf das normale SDFGI-Ergebnis
  zurückgefallen wird (das leckt dort).
- **Sonden im Festkörper** (die Mitte einer dünnen Wand) bleiben dunkel (Integrationsshader, nur mit BBLight) und
  zählen beim Nachschlagen nicht. Ihre Strahlen begännen im Festkörper und läsen je nach Rundung des gefilterten Feldes
  das Licht der Außenseite: auf einer RTX 3080 leckte das bei 0,3 m Wand das Fünffache gegenüber Software-Vulkan.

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

## Stufe 2: Zeitbudget und Qualitätsleiter

**Idee.** SDFGI kostet je nach Karte und Szene sehr unterschiedlich viel. Statt einer festen Einstellung
gibt es eine **Leiter mit 5 Stufen**, und ein kleiner Regler wählt anhand der gemessenen GPU-Zeit die
höchste Stufe, die ins Budget passt. Das Budget (`rendering/global_illumination/bblight/time_budget_ms`
oder `RenderQuality.gi_budget_ms`, 0 = aus) gilt für die ganze Bildzeit, verändert wird aber nur die GI.

| Stufe | Strahlen je Sonde und Frame | GI-Auflösung | Licht-Update | BBLight-Qualität |
|---|---|---|---|---|
| 0 | 8 | halb | 16 Frames | Niedrig |
| 1 | 16 | halb | 8 Frames | Niedrig |
| 2 | 16 | voll | 4 Frames | Mittel |
| 3 | 32 | voll | 2 Frames | Hoch |
| 4 | 32 | voll | 2 Frames | Ultra |

Die Werte sind eine **erste Schätzung** und warten auf Messungen auf echten Karten. Nicht auf der Leiter:
Konvergenzzeit (Umschalten baut SDFGI neu auf, das gäbe ein Ruckeln und kurzes Dunkel) und Kaskaden
(hängen am `Environment`). Die Konvergenzzeit legt deshalb die Qualitätsstufe fest.

**Qualitätsstufen.** Die Leiter gilt nur, wenn das Projekt sie einschaltet:
`rendering/quality/gi_ladder_from_level` (0 = aus, Standard; 1 bis 4 = Low bis Ultra, ab dieser Stufe aufwärts).
**Aus** verhält sich alles wie vor BBLight: SDFGI nur ab Ultra, mit den Projekteinstellungen für
Update-Geschwindigkeit und Auflösung, BBLight bleibt wie im Projekt eingestellt. **An:** Low Stufe 0,
Medium Stufen 0 bis 1 (15 Frames Konvergenz), High Stufen 0 bis 3 und Ultra Stufen 0 bis 4 (10 Frames), SDFGI
ist ab der gewählten Stufe erlaubt, und die Stufen schalten den BBLight-Sichtbarkeitstest ein und stellen beim
Wechsel zu `LEVEL_CUSTOM` die Werte des Projekts wieder her. Wie bisher gilt eine Stufe nur, wenn das
`Environment` SDFGI selbst anschaltet. Die 3D-Vorlagen können die Leiter für High einschalten, sobald die
GPU-Zeiten pro Stufe bekannt sind. (Entscheidung des Koordinators 2026-12-26: bestehende Projekte behalten
Aussehen und Kosten.)

**Regler** (`modules/render_quality/gi_budget.h`, ohne Engine-Abhängigkeit, getrennt testbar):
- Gleitender Mittelwert der GPU-Zeit (Zeitkonstante 0,5 s).
- Runter: Mittelwert eine Sekunde über dem Budget, bei mehr als 150 Prozent des Budgets schon nach 0,3 s.
- Rauf: Mittelwert mindestens 4 s unter 75 Prozent des Budgets. Der Schritt ist auf Probe: geht das Bild
  danach wieder übers Budget, wird er zurückgenommen und der nächste Versuch wartet doppelt so lange (bis 64 s).
- Nach jedem Schritt wird der Mittelwert kurz nicht beachtet (1,5 s, bei stark überzogenem Budget 0,5 s).
- Liefert der Treiber keine GPU-Zeit, wird das Budget nach 300 Frames mit einer Warnung ignoriert.

**Test.**
- Simulation des Reglers ohne Engine: doctest-Fälle in `modules/render_quality/tests/test_gi_budget.h`, laufen mit `scons tests=yes`
  und `godot --test --test-case="*GI budget*"` (fünf Testfälle: pendelt sich ein, fällt bei schwererer Szene, steigt langsam wieder, schnell bei starker
  Überschreitung, aus bei Budget 0, wenig Wechsel bei Rauschen.)
- In der Engine (Software-Vulkan, die dortige GPU-Zeit liegt bei 100 bis 400 ms): `--level=4 --budget=200`
  in `tests/bblight` geht von Stufe 4 auf Stufe 1, probiert Stufe 2 und bleibt dort. Mit
  `GODOT_NOA_FAKE_GPU_MS=14 ... --budget=16.6` (vorgetäuschte Zeit, 3 ms je Stufe) landet es nach 7 s auf Stufe 0.
- Stufen setzen die Werte (mit `--ladder=1`, der Vorgabe von `--level`): Level 2/3/4 melden Stufe 1/3/4, Level 1 Stufe 0; mit `--ladder=0` melden alle Level keine Stufe; `--back` stellt die
  Projektwerte wieder her; Level 0 mit Budget lässt die BBLight-Einstellungen des Projekts in Ruhe.
- Nicht getestet: echte GPU-Zeiten und ob die Stufenwerte auf RTX 5090, 3080 und iGPU sinnvolle Abstände
  haben (Bildzeit je Stufe messen und die Tabelle anpassen), VR, Wechsel der Szene mit anderem `Environment`.

## Stufe 3a: bewegte Objekte verdecken Licht

SDFGI kennt nur statische Geometrie. Ein Auto, das in einer Tür steht, ändert am indirekten Licht nichts.
Stufe 3a schreibt die einfachen Formen der Knoten `SDFShadowProxy3D` (Kasten, Kugel, Kapsel, PR 270) jeden Frame
in das Distanzfeld jeder Kaskade. Alles, was das Feld liest, sieht sie dadurch ohne eigenen Code: die Sondenstrahlen
(`sdfgi_integrate.glsl`), der BBLight-Sichtbarkeitstest (`gi.glsl`) und die Fernschatten aus PR 61.

**Ablauf je Frame** (`GI::SDFGI::bblight_restore_dynamic` und `bblight_stamp_dynamic`):
1. Das statische Feld der Kaskaden, die letzten Frame beschrieben wurden, wird aus einer Sicherungskopie zurückgespielt.
2. Das normale SDFGI läuft wie bisher (Kaskaden verschieben, Feld neu berechnen, Licht aktualisieren). Es sieht nie ein Objekt.
3. Für jede Kaskade mit mindestens einem Objekt in Reichweite: Kopie des statischen Felds sichern, dann ein Compute-Pass
   (`bblight_stamp.glsl`), der je Voxel den Abstand zu den Formen berechnet und `min(alt, neu)` schreibt.
   Voxel, deren Mitte weniger als eine halbe Zelle von der Fläche entfernt ist, zählen als fest, damit auch Objekte
   unter einer Zelle Größe Strahlen aufhalten.

**Was es kann und was nicht.**
- Bewegte Objekte verdecken Licht: Sonden hinter ihnen sehen weniger Himmel und weniger helle Flächen, Sonden in ihnen
  fallen im Sichtbarkeitstest weg. Der Raum hinter einem Kasten in der Tür wird dunkler, wenn er davor steht, und hell,
  wenn er weg ist.
- Sie werfen **kein Licht zurück** (kein Abprall von einem roten Auto) und bekommen im Feld kein Licht: für Strahlen sind sie
  schwarz. Das kommt mit 3b. Direktes Licht und Schatten kommen weiter von den Shadow Maps.
- Die Sonden mitteln über `frames_to_converge` Frames (5 bis 30), die Wirkung folgt dem Objekt also mit diesem Nachlauf.
- Die Form ist nur so genau wie die Proxies (Kasten, Kugel, Kapsel), nicht das Mesh.
- Objekte kleiner als etwa eine drittel Zelle der Kaskade (8 bis 16 m Zellen in den äußeren Kaskaden) werden dort übersprungen.

**Einstellung.** `rendering/global_illumination/bblight/dynamic_objects` (Standard aus, braucht `bblight/enabled`). Aus heißt: kein
Pass, keine Kopie, keine zusätzliche Textur. Mit `scons bblight=no` ist der Code gar nicht im Build.

**Zeitbudget.** Die BBLight-Qualität (die Leiter aus Stufe 2 setzt sie je Stufe) begrenzt den Aufwand:

| BBLight-Qualität | Proxies (nächste zur Kamera) | Kaskaden (feinste zuerst) |
|---|---|---|
| Niedrig (Stufe 0 und 1) | 4 | 2 |
| Mittel (Stufe 2) | 8 | 3 |
| Hoch (Stufe 3) | 16 | 4 |
| Ultra (Stufe 4) | 32 | alle |

Dazu kommen Proxies, die zu klein oder zu weit weg für eine Kaskade sind, und die gar nicht bearbeitet werden. Ohne Proxy in der Szene
kostet Stufe 3a nichts. Mit Objekten ist der Preis ein Lesen und Schreiben des Felds (2 MB je Kaskade) plus die Kopie.
Echte GPU-Zeit: nicht gemessen, nur auf Software-Vulkan (dort etwa +45 ms bei 3 Kaskaden und einem Kasten, das sagt
über echte Karten wenig).

**Test.** `tests/bblight` mit `--door --cam=door --bb=1 --dyn=1|2 --sweep=4`: ein Kasten (GI-Modus aus, mit Proxy) fährt durch
die Tür. `--dyn=2` ist derselbe Kasten ohne Stempeln. Bild: `bblight-bewegte-objekte-vergleich.png`. Mittlere Helligkeit,
Blick von innen: ohne Objekt 0,0494, Kasten in der Tür und Stempeln aus 0,0494 (identisch), Stempeln an **0,0227**.
Der Bau mit `bblight=no` übersetzt und liefert das alte Bild.

**Nicht getestet:** echte GPU und Bildzeit, `y_scale` 50 % und 100 % (getestet nur mit dem Standard 75 %), gedrehte Kästen und
Kapseln, mehr als eine Kamera, VR, Zusammenspiel mit Gelände, Atmosphäre und Wetter (die liefern keine Proxies).

## Stufe 3b-1: Proxies automatisch

Entwickler müssen keine Proxies von Hand setzen. Jedes sichtbare `MeshInstance3D` mit GI-Modus **Dynamisch** (das ist die
Einstellung, die Godot schon für bewegte Objekte vorsieht) bekommt einen Kasten, der den Mesh-Grenzen folgt (gedreht und
skaliert mitgeführt, jeden Frame). Code: `modules/sdf_proxies/sdf_auto_proxies.cpp`, hängt am Leerlauf-Rückruf des SceneTree.

- Einstellung `rendering/global_illumination/bblight/auto_proxies` (Standard an, wirkt nur mit `bblight/dynamic_objects`).
  Ist `dynamic_objects` aus, wird nichts verfolgt und kein Proxy angelegt.
- **Abschalten je Objekt:** anderer GI-Modus, Meta `bblight_no_proxy = true`, oder ein eigener `SDFShadowProxy3D` als Kind
  (der gilt dann statt des automatischen).
- Test: `--dyn=1 --auto=1` (Kasten ohne Proxy-Knoten, GI-Modus Dynamisch): Innenhelligkeit 0,0227, Bild für Bild gleich
  wie mit Hand-Proxy. `--auto=2` (Meta gesetzt): 0,0494 wie ohne Objekt.
- Grenzen: Kästen blockieren bei Figuren oder L-förmigen Objekten zu viel (Figuren: siehe unten).
  Der Weg zu echten Mesh-Distanzfeldern (3b-2) bleibt: Feld je Mesh beim Import (32³), Atlas, Stempeln per Texturzugriff statt Formel.

## Stufe 3b-1b: Nachbesserungen an den automatischen Proxies

- **Kapseln für Figuren.** Hat das Mesh ein `Skeleton3D` (Skelettpfad, sonst der Elternknoten), bekommt es statt des Kastens bis zu
  8 Kapseln entlang der langen Knochen (länger als 12 % der Mesh-Höhe, längste zuerst), Radius 6 % der Höhe. Das sind Faustwerte
  und müssen an echten Figuren nachgestellt werden. Test: Figur 0,8 x 1,8 x 0,3 m in der Tür, Innenhelligkeit ohne Objekt 0,0494,
  als Kasten 0,0241, mit Skelett-Kapseln **0,0363** (blockiert weniger, wie gewollt). Ohne brauchbare Knochen: Kasten.
- **Aufwand.** Jedes Mesh wird nur alle 30 Frames voll geprüft (verteilt, Sichtbarkeit, GI-Modus, Kinder, Abstand zur Kamera,
  jenseits von 500 m kein Proxy). Jeden Frame werden nur Meshes mit Proxy nachgeführt. Je Mesh und Frame bleibt ein Vergleich in
  einer Liste.
- **Slim-Build.** Ein Build mit Profil behält das Modul `sdf_proxies`, solange die Option `bblight` im Profil an ist (das ist sie,
  wenn das Projekt `bblight/enabled` einschaltet), auch wenn `SDFShadowProxy3D` nirgends vorkommt. Technik: `must_keep(env)` in
  der `config.py` des Moduls, ausgewertet in der SConstruct. Wer `bblight/enabled` erst zur Laufzeit per Skript setzt, wird wie bei
  BBLight selbst nicht erkannt.

## Stufe 3b-2, erste Scheibe: Distanzfeld je Mesh

Ein Mesh, das kein Kasten ist (L-Form, Ring, Bogen), bekommt ein echtes Distanzfeld statt des Kastens. Das Feld ist ein Würfel
aus 32 mal 32 mal 32 Werten (8 Bit, 0,5 = auf der Fläche) über den Mesh-Grenzen plus 10 % Rand, vorzeichenbehaftet.
- **Backen** (`modules/sdf_proxies/mesh_sdf.cpp`): Abstand zum nächsten Dreieck, Vorzeichen über eine Strahlparität. Läuft in einem
  Hintergrund-Job des `WorkerThreadPool`, einmal je Mesh-Ressource (alle Instanzen teilen es). Bis es fertig ist, gilt der Kasten.
  Bis 20 000 Dreiecke (Brute Force, sonst bleibt es beim Kasten). Ein Feld wird nur behalten, wenn das Mesh weniger als 70 %
  seiner Grenzbox füllt, sonst reicht der Kasten.
- **Stempel-Pass:** neue Form 3 im Shader, liest das Feld per Textur (bis 8 verschiedene Felder je Frame, der Rest bleibt Kasten).
  Außerhalb der Feldbox gilt Abstand zur Box plus Randwert. Fernschatten (PR 61/270) sehen das Feld als seine Box.
- Einstellungen: `bblight/mesh_fields` (Standard an, wirkt mit `auto_proxies`), `bblight/bake_fields_at_runtime` (Standard aus).
- **Nie beim ersten Gebrauch im fertigen Spiel:** Backen läuft nur im Editor (und in Spielen, die aus dem Editor starten) oder wenn
  `bake_fields_at_runtime` an ist. Ein exportiertes Spiel backt nichts; Meshes ohne fertiges Feld behalten Kasten oder Kapseln.
  **Noch offen:** das Feld beim Export mitliefern (Import-Pipeline, komprimiert im Import-Cache). Bis dahin haben exportierte Spiele
  nur Kästen und Kapseln, das Licht dort ist also einfacher als im Editor. Das muss vor dem Merge der Reihe gelöst sein oder
  deutlich dokumentiert werden.
- Test (`tests/bblight`, Software-Vulkan, `--lshape=1 --nosun`, nur Himmelslicht, Blick ins Zimmer): Innenhelligkeit ohne Objekt
  0,0090; L als **statische Referenz** (SDFGI voxelisiert es selbst) 0,0029; L als Distanzfeld **0,0029**; L als Kasten 0,0007
  (sperrt auch die Lücke). Mit Sonne ist die Referenz dunkler, weil das statische L auch den Sonnenfleck im Licht-Cache wegnimmt, das
  kann ein bewegtes Objekt nicht (kein Licht im Feld, siehe 3a).
- Nicht getestet: Bildzeit (Backen und Stempeln), große Meshes, gedrehte Instanzen, Meshes mit offenen
  Rändern (Vorzeichen per Parität wird dort falsch), mehr als 8 verschiedene Felder gleichzeitig.

## Stufe 3b-2, zweite Scheibe: Felder im Export, Speichergrenze, Skalierung

- **Dateien statt Backen im fertigen Spiel.** Das Feld eines Meshes liegt in `res://.godot/bblight_fields/<Schlüssel>.fld` (Zstandard,
  einige KB). Der **Schlüssel stammt aus dem Inhalt** des Meshes (Dreiecke und Formatversion): ein geändertes Mesh bekommt ein neues Feld.
  Zur Laufzeit lädt der Hintergrund-Job zuerst diese Datei; nur wo Backen erlaubt ist (Editor, oder `bake_fields_at_runtime`),
  wird gebacken und die Datei geschrieben. Ein exportiertes Spiel backt nie, ohne Datei bleibt der Kasten.
- **Export-Plugin** (`modules/sdf_proxies/editor/bblight_fields_export.cpp`, nur Editor-Build): läuft nur, wenn `bblight/enabled`,
  `dynamic_objects`, `auto_proxies` und `mesh_fields` an sind. Es lädt jede exportierte Szene, findet die bewegten Meshes mit
  GI-Modus Dynamisch (`SDFAutoProxies::wants_field`), backt fehlende Felder (in den Cache des Editors, damit der nächste Export sie
  wiederverwendet) und legt die Dateien ins Spiel. Meshes, die ein Kasten gut beschreibt (Füllgrad ab 70 %), bekommen keine Datei.
  Meshes, die erst zur Laufzeit entstehen, behalten Kasten oder Kapseln.
- **Getestet:** Lauf 1 backt und schreibt die Datei, Lauf 2 mit `--bake=0` (wie ein exportiertes Spiel) lädt sie und liefert dasselbe
  Bild (0,0029). Echter Export mit dem Editor-Build (`--export-pack`, Szene mit einem L-Mesh, GI-Modus Dynamisch): das Plugin backt das Feld (1,3 KB), legt
  es in den Cache und die Paketdatei enthält `.godot/bblight_fields/<Schlüssel>.fld`. Das geht auch **ohne Fenster** (`--headless --export-pack`),
  das Backen im Plugin braucht keine Grafikkarte, und mit oder ohne vorherigen `--import`. Prüfskript: `tests/bblight_export/check_export.sh <Editor-Build>`
  (Testprojekt mit einem L in einer Szene, einem importierten `.obj`-L und einem Kasten; erwartet 2 Dateien im Paket, der Kasten bekommt keine).
  Dass der Test `tests/bblight` keine Felder packt, ist richtig: dort entsteht das L erst zur Laufzeit und die Einstellungen werden erst im Skript gesetzt. **Nicht getestet:** dass ein Spiel aus diesem Paket das Feld lädt (das Laden aus einer
  Datei ist mit `--bake=0` getestet, das Lesen aus dem Paket nicht), Export für Android/Web.
- **Skinned Meshes** (Skin oder Skelett) bekommen nie ein Feld, sie behalten Kapseln.
- **Skalierung und Spiegelung:** das Feld wird mit dem Betrag der Skalierung gestreckt, Entfernungen mit der kleinsten Achse
  (nie zu groß geschätzt). Test: Skalierung (1; 0,8; 1,2) liefert 0,0029 wie die statische Referenz. Spiegelung (-1; 1; 1) liefert
  dasselbe Bild (0,0055) wie ein von Hand gespiegeltes Mesh, die Handhabung der negativen Skalierung stimmt also. Das Feld liegt bei dieser
  Lage (Säule rechts in der Tür) mit 0,0055 gegen 0,0074 der statischen Referenz etwa 25 % darunter, bei der Säule links bei 0,0029 gegen 0,0029;
  Ursache später gefunden, siehe unten (Abstandsboden).
- **Speichergrenze:** Felder dürfen zusammen `bblight/field_memory_mb` (Standard 16) belegen, danach bleibt es beim Kasten.
  Auf der Grafikkarte werden die Texturen der Felder, die lange nicht gebraucht wurden, wieder freigegeben (ab 64 zwischengespeicherten).
  Der erste Entwurf (bis 8 Felder je Frame als eigene Texturen, die nächsten zur Kamera) ist durch einen echten Atlas ersetzt, siehe unten.

## Stufe 3b-2, dritte Scheibe: Abstandsboden, Atlas, ruhige Auswahl

- **Abstandsboden.** Das Feld statischer Meshes hält den Abstand zur nächsten festen Voxelmitte, ein Nachbar eines festen Voxels ist also
  mindestens eine Zelle entfernt. Der Stempel schrieb dort kleinere Werte, der Strahltest (Treffer unter 0,05 Zellen) reichte dadurch bis
  eine Zelle weiter hinaus als bei statischer Geometrie, und das Feld sperrte mehr als die Referenz. Jetzt: fest, wenn die Voxelmitte höchstens
  eine halbe Zelle von der Fläche liegt, sonst mindestens 1,0. Test: Säule rechts in der Tür, Referenz gegen Feld bei Verschiebungen um -0,05, 0 und 0,05 m:
  0,0074/0,0074, 0,0074/0,0079, 0,0079/0,0079 (vorher 0,0074/0,0055). Die Reste liegen je nach Lage auf beiden Seiten, ein Vorzeichen ist nicht
  mehr zu sehen. Die Säule links lag schon vorher gleich (0,0029).
- **Atlas statt acht Texturen.** Alle Felder liegen in einer 3D-Textur (4 x 4 x 4 Plätze à 32³ = 2 MB). Ein Feld behält seinen Platz,
  solange es gebraucht wird, es gibt also keine Auswahl je Frame und nichts blinkt. 64 verschiedene Felder gleichzeitig; ein Platz wird nur
  wiederverwendet, wenn er seit 120 Frames nicht gebraucht wurde. Wer keinen Platz bekommt, bleibt beim Kasten (mit `--verbose` steht
  „no free atlas slot“ im Protokoll). 50 bewegte Objekte, die dasselbe Mesh benutzen, brauchen genau einen Platz. Test: 21 verschiedene Felder
  bekommen je einen Platz, nichts wird neu vergeben, das Bild der Tür bleibt gleich (0,0029 gegen 0,0030).
- **Ruhige Proxy-Auswahl.** Es werden höchstens 4/8/16/32 Proxies je Qualität geschrieben (die nächsten zur Kamera). Ein Proxy, der letztes Mal
  dabei war, zählt als 25 % näher, damit Objekte an der Grenze nicht von Frame zu Frame ein- und ausgetauscht werden und das Licht flackert.
  Mehr Objekte als das Limit: die fernsten fehlen, ohne zu springen.

## Stufe 3c: bewegte Objekte werfen Licht zurück

Bis Stufe 3b waren bewegte Objekte schwarze Verdecker: Strahlen blieben an ihnen hängen und lasen dort ein Licht von null (oder das
Licht, das benachbarte Wände in die Luftvoxel „geblutet“ haben). Jetzt sind sie Flächen mit eigener Farbe.

- **Reihenfolge je Frame.** Davor: Objekte der letzten Frame aus dem Feld nehmen, `update_cascades`, `pre_process_gi`. Neu: **Stempeln vor
  dem Direktlicht** (`update_light`). Der Strahltest für die Sonne und andere Lichter im Direktlicht-Pass sieht die Objekte jetzt, sie werfen
  also Schatten auf die GI-Flächen. Das war vorher nicht so: ein Kasten in der Tür ließ 6 bis 10 Mal mehr Licht in den Raum als eine
  statische Kiste an derselben Stelle (Mittel 0,0235 gegen 0,0023). Danach `update_light`, danach der **Licht-Pass**.
- **Licht-Pass** (`bblight_stamp.glsl`, Variante `MODE_BOUNCE`, `bblight_light_dynamic()`): je Kaskade ein Durchlauf über das Gitter.
  Für jedes Voxel im Objekt und im Ring um die Fläche (bis 1,75 Zellen), das in der statischen Welt Luft ist: Normale aus dem Gefälle des Abstands,
  Albedo des nächsten Proxys (aus dem Material des Meshes, sonst Grau), Licht wie im Direktlicht-Pass von SDFGI: Sonne, Punkt- und
  Spotlichter aus derselben Lichtliste (Flächenlichter nicht), Schatten per Strahl im statischen Feld (ohne die Objekte), dazu das Sondenlicht auf
  den Seiten, die die Sonne nicht trifft (Mehrfachreflexion mit `bounce_feedback`). Geschrieben wird im selben Format wie SDFGI (RGBE9995 und
  ein Gewicht je Richtung), die Sondenstrahlen lesen es ohne Änderung.
- **Sichern und Zurücksetzen.** Die drei Lichttexturen der Kaskade werden nach `update_light` kopiert und am Anfang der nächsten Frame
  zurückkopiert, wie das Distanzfeld. Kosten: ein Durchlauf über 128³ je Kaskade plus drei Kopien von zusammen etwa 20 MB je Kaskade.
  Speicher für die Sicherung wird erst angelegt, wenn die Einstellung an ist und ein Objekt in der Kaskade steht.
- **Einstellung** `rendering/global_illumination/bblight/bounce_light` (Standard an, wirkt nur mit `dynamic_objects`). Aus: Objekte
  verdecken und werfen Schatten, aber keine Farbe zurück.
- **Messung** (Software-Vulkan, nur Vergleich der Bilder). Raum mit Tür, Kasten in der Tür:
  statische Kiste 0,0023, bewegter Kasten mit Rückstrahlen 0,0026, ohne 0,0024 (vorher 0,0235). L-Mesh ohne Sonne: Referenz 0,0029, bewegt
  0,0029. Außen, rotes Objekt (2 m Kasten) im Sonnenlicht neben dem Haus, Unterschied zur Szene ohne Rückstrahlen im roten Kanal:
  Boden neben dem Objekt +0,67 (statische Referenz +0,61), Hauswand nahe dem Objekt +0,12 gegen +1,02, Tür/Innenraum +0,43 gegen +3,51.
  Das Licht in der Nähe stimmt also, das Fernfeld (Licht, das über die Schattenseite des Objekts und mehrere Sprünge weit kommt) ist mit etwa 12 %
  der Referenz zu schwach. Die Ursache ist nicht gefunden; geprüft und ausgeschlossen: Zahl der Seiten (alle sechs gültig ändert fast nichts),
  Schattenprüfung (aus: nur Nahfeld stärker), Sondenindex (gleiche Rechnung wie im Direktlicht-Pass).
- **Grenzen.** Objekte verdecken sich beim Licht nicht gegenseitig (die Schattenprüfung läuft im statischen Feld). Nur die eigene Kaskade
  wird für den Schatten abgetastet, ein Strahl, der sie verlässt, zählt als frei. Nur Sonne, Punkt und Spot, keine Flächenlichter, keine
  Eigenleuchten. Das Licht auf statischen Flächen aktualisiert SDFGI nur alle paar Frames (`frames_to_update_lights`): wandert ein Objekt
  fort, bleibt sein Schatten auf dem GI-Licht so lange stehen.

### Stufe 3c, Nachmessung nach den ersten PC-Werten

Die ersten Zahlen in der Cloud (Boden daneben +0,67 gegen +0,61 der statischen Referenz) waren ein Messfehler: bei Sonne 1,5 war der Boden im
Bild ausgebrannt. Richtig gemessen (Pixel unter 235, ohne die Kiste selbst, rote Kiste gegen statische rote Kiste, Rot-Kanal) lag das erste Licht
am Boden bei etwa dem 2,2-Fachen und im Fernfeld bei 12 bis 35 %. Der Auszug der Lichttextur zeigte: die Schattenseiten stimmten, die Sonnenseiten
waren etwa doppelt so hell. Ursache: der Schattenmarsch der Objekte begann 1,5 Zellen vor der Fläche im Feld ohne die Objekte, der Direktlicht-Pass
beginnt an der Fläche selbst, im Feld mit den Objekten, und nimmt den kleinsten Abstand auf dem Weg als weichen Schatten (flach auftreffendes Licht
wird dadurch schwächer). Jetzt macht der Licht-Pass dasselbe, und der Ring um die Fläche ist wie bei SDFGI die 26 Nachbarn (bis 1,25 Zellen).

Danach: Mittel über das Bild ohne die Kiste, bewegt gegen statisch: 0,98 (Kiste nahe der Tür) und 0,93 (Kiste weiter weg). Am Boden neben der Kiste
etwa das 1,2-Fache. Im Fernfeld (Tür/Innenraum, 3 bis 8 m entfernt) kommt weiter zu wenig an (Kiste nahe: 44 %, weit: etwa 8 bis 15 %). Der Auszug
der Lichttextur zeigt gleiche Schattenseiten wie bei der statischen Kiste, die Ursache liegt also nicht im geschriebenen Licht, sondern im Weg dorthin.
Offen. Wiederholen mit `tests/bblight/compare_bounce.sh <godot> [x,y,z] [Sonne]`.

Zweite Nachmessung (PC und Cloud gegeneinander): `compare_bounce.sh` druckt in Debug- und Editor-Builds zusätzlich die Summe der Sondenhelligkeit
je Kaskade (Rot minus Grün, bewegt gegen statisch). Der PC (RTX 3080) liefert dort 0,74 / 0,86 / 1,08 (Kaskade 0 bis 2) und 0,69 im Bild, die Cloud
0,68 / 0,85 / 1,2: die Sonden stimmen überein, die Bildmittelung in der Cloud (0,98) war zu gnädig. Das Verhältnis hängt aber stark daran, wie die
Kiste auf den Voxeln liegt: stehen ihre Flächen genau auf Zellgrenzen (Position 1,8 / 1,0 / 4,8 bei Zellen von 0,2 m), liegt es bei 0,67 bis 0,75, bei
um Zentimeter verschobener Kiste zwischen 0,67 und 0,95 (Sonden) und 0,9 bis 1,6 (Bild). Es ist also kein fester Faktor, und eine einzelne Lage sagt
wenig: immer mehrere Lagen mitteln. Die Lichttexturen zeigen, dass bei Gleichstand (Zellmitte genau eine halbe Zelle von der Fläche) der erste
Voxel außerhalb auch als fest gilt; der Lichtring ist dann eine Zelle dicker und innen gefüllt, und im ersten festen Voxel ist das Licht nach oben
dreimal schwächer als bei der statischen Kiste.

Helligkeitsboden auf dem PC: Mit allen Grafik-PRs im Build sind die Absolutwerte dort höher (Tür-Test ohne Objekt 0,0384 gegen 0,0185, Leck-Test ohne BBLight
0,0981 gegen 0,0203, mit 0,0538 gegen 0,0023). Eingrenzen mit `tests/bblight/main.gd`: `--sky=<f>` skaliert das Himmelslicht (0 = schwarz),
`--dumpenv` schreibt alle helligkeitsrelevanten Einstellungen (Environment, Kamera-Attribute, Viewport, `rendering/`) nach `user://env_dump.txt`, zwei Builds
lassen sich dann mit `diff` vergleichen.

## Known open issues (state 2026-12-26, English on purpose: shared with the other threads)

Everything below is off by default (`bblight/enabled`, `dynamic_objects`) or only active with BBLight on, so none of it
changes an existing project. Measured on the PC unless noted.

- **Thin walls still leak a little.** Closed test room, sun on, mean luminance inside, stock SDFGI to BBLight, measured
  on the PC with PR 394 @5d617d5fca: 0.3 m wall 0.098 to 0.020, 0.2 m 0.128 to 0.063, 0.1 m 0.181 to 0.108. Cause of
  the difference between cloud and PC: lavapipe samples 3D textures nearest. With `BBLIGHT_EMU=1` (debug builds,
  filters by hand) the cloud reproduces the PC within 10 %, so the following was developed there. Two changes on
  the probe rays, both only with BBLight on: a ray hit counts one cell before the surface (no slipping into a wall one
  or two cells thick), and the face of a hit that counts is the one that looks at the ray (the light cache stores
  the share of each face, but in a thin wall the gradient of the field is flat or points to the outer face). Cloud
  with `BBLIGHT_EMU=1`, stock to old BBLight to new: 0.3 m 0.095 / 0.018 / 0.006, 0.2 m 0.126 / 0.057 / 0.028, 0.1 m
  0.176 / 0.096 / 0.068. Where walls are thick enough to have no leak, light is not lost: door scene with 0.6 m walls
  stock 0.0374, new 0.0365; with 1.0 m walls stock 0.0258, new 0.0301. What stays: what the light cache holds for
  a wall thinner than a voxel cannot be split between its two faces, and the voxelization of an exactly cell-aligned
  thin wall can have a hole in its middle. For walls of 0.1 m the real answer is the ray-traced probe update (plan:
  `bblight/rt_probes`). Recommended wall thickness for the default 0.2 m cell: 0.2 m and more.
- **A moving object blocks light only about 42 % as much as the same static shape** in the PC door test (L-shaped
  object, 385 to 394). Cloud: equal. Cause open.
- **Bounce from a moving object is 20 to 25 % too weak** (PC sweep over 8 positions: image 0.72, probes 0.80 of a
  static box of the same colour). Cause open; light-texture sums show the ring of voxels one cell too thick.
- **GPU time and memory per rung of the quality ladder are guesses**, not measured on a real card.
- **The debug dump** (`bblight_debug_dump`, `BBRAYLOG`, debug views, `BBLIGHT_*` environment variables) is for debug
  builds only and hard-wired to `tests/bblight`. It is removed before a release.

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

## RT probes and direct shading (English)

Setting `rendering/global_illumination/bblight/rt_probes` (Off, Auto, On; default Off) traces the SDFGI probe rays against the scene
acceleration structure of the ray tracing builds instead of marching the SDF. The SDF path stays the fallback: without ray query support,
with `raytracing=no`, or when the RT variant of `sdfgi_integrate.glsl` does not compile. Auto is On except on CPU devices.

`rt_probes_shading` decides how a hit is lit:

- **Cached**: the hit reads the SDFGI light cache of the finest cascade that holds it, a little inside the surface. One cached colour
  exists per voxel and face, so a wall thinner than a voxel still shares light between its two faces, and moving or skinned objects, moving
  lights and emissive surfaces only show up after the cache caught up.
- **Direct** (default; it only matters when `rt_probes` is on, which stays Off by default): the hit is shaded where it lands. Albedo and emission come from the hit material (bindless textures), light from the lights of
  SDFGI (directional, omni, spot and area lights; area lights use the same LTC diffuse integral as the scene lighting, scaled like it (colour times pi, integral divided by 2 pi: a factor 0.5 on the raw integral, 1 / 2 pi in physical light units), with the shadow ray going to a random point of the light per probe ray and frame) with a shadow ray for each of the four strongest lights at that point, and
  bounce light from last frame's probes with the same albedo feedback as the light cache. The 8 probes around the hit are blended and a probe
  that the hit cannot see (a ray to it is blocked) is left out, so thin walls do not pass light. Nothing is shared between two faces, so
  walls of any thickness do not leak, and what moves, switches or glows is in the probes after a few frames.

Luma in this document: `MEAN_LUMA` of the test is the mean of the encoded (sRGB) picture values, not of the light. For dark scenes (values below about
0.04) the two agree, for bright ones ratios of encoded means are not energy ratios (a picture twice as bright in light is about 1.4 times in encoded values). Since
2026-12-27 the test also prints `MEAN_LUMA_LIN` (mean of the linear light); numbers below and in older sections are encoded means unless they say linear, so read
the percentages of the bright scenes as rough. Ratios in the dark scenes (thin walls, dark rooms) stand.

PC measurements (RTX 5090, Forward+, mean luma of the test room (encoded), path tracer as reference):
door 0.3 m path tracer 0.0865, stock 0.1349, direct 0.1117, cache 0.0887, SDF path 0.0681; door 0.6 m path tracer 0.0740, stock 0.0391, direct 0.0780,
cache 0.0551, SDF path 0.0373; thin walls 0.1 / 0.2 / 0.3 m without a door (path tracer 0): stock 0.181 / 0.128 / 0.098, direct 0.0013 / 0.0059 / 0.0073,
cache 0.204 / 0.064 / 0.014, SDF path 0.081 / 0.030 / 0.0065. Direct costs about 0.1 ms more than cached (0.4 against 0.3 ms per frame), the path tracer 2.6 to 5.3 ms.
Direct is the default shading because it is the closest to the path tracer in every scene we tried and does not leak; the SDF path stays the fallback without ray tracing hardware.
The bounce light of direct mode uses the environment's bounce feedback (0.5): it is 1.05x the path tracer at the 0.6 m door and 1.29x at the 0.3 m door, and no single value fits both.

Test options: `tests/bblight --rt=2 --rtshade=0|1 [--react=lamp|move --nosun] [--pt=4]` (path tracer as reference), scene options `--wallcol=r,g,b --room=w,h --lamp=energy --sky=f --sun=f --area=energy --areasize=m --areadrop=m --spot=energy --noambient --sunlightonly`, `MEAN_LUMA_LIN` for linear light. `tests/bblight/mini.tscn` is the one-light, one-wall scene for light energies. Cloud numbers (lavapipe with `BBLIGHT_EMU=1`) are guides, real
numbers come from the PC.

### Known limits of direct shading

- **Dark rooms next to a sunlit patch.** With dark walls (albedo 0.05), a 0.3 m wall with a door and a sunlit patch on the floor inside, SDFGI (stock and RT probes alike) lights
  the floor deeper in the room (cloud, encoded means: path tracer 0.0038, stock 0.0155, direct 0.0159; PC: 0.0035 / 0.0090 / 0.0092). A flat floor cannot be lit by a flat sunlit
  patch, but the probes' octahedral texels are coarse and smear the grazing light into the upward lobe. At a 0.6 m wall direct shows it more strongly than stock (cloud 0.0136
  against 0.0084, path tracer 0.0029) because direct sees the patch at full brightness, the light cache averages it over its voxels. The averages are 3 to 4 of 255 in the encoded
  picture, so it is only visible with auto exposure; accepted for now. It is not a leak through walls and not the sun disc of the sky (a light-only sun gives the same numbers).
- **Area lights and the path tracer.** The raster renderer treats an area light as a fixed-power Lambertian emitter (the radiance falls with the area, `area_normalize_energy`), checked against the
  analytic value in a minimal scene (`tests/bblight/mini.tscn`: one white wall, one light, no bounce; pixel = pi * energy / area * form factor * distance^(2 - attenuation)). The path
  tracer's area light does not depend on the size of the light and has no emission cosine: at a light 2 m from a wall it gives the same value for 0.5 to 3 m side lengths
  (raster: 0.49 / 0.46 / 0.38 / 0.29), and at the walls of a room it is up to 7 times brighter than the raster. Omni lights agree exactly (energy / distance with the default attenuation).
  Calibrate area lights against the raster renderer, not against the path tracer, until the path tracer is fixed.
  Stock SDFGI (`sdfgi_direct_light.glsl`) uses the raw LTC integral without the factor, so its area lights are twice the raster value; left alone so that existing projects keep their look.
  With the sun and a door (cloud, linear light, `MEAN_LUMA_LIN`), RT direct is 1.3 to 2 times the path tracer, and the excess depends on the cell size (cells 0.4 / 0.2 / 0.1 m: about 2.0 / 1.8 / 1.3 times), so it is the probe smearing described above and not a mistake in the shading energy. Test numbers printed as `MEAN_LUMA` are encoded: 0.140 against 0.108 is about 1.8 times in linear light.

### RT probes and the light list

The RT probe rays shade a hit with the lights of SDFGI. The light lists of the cascades leave out lights above their maximum cascade (`sdfgi_max_cascade`, default 2), so
the list of the outermost cascade is empty of positional lights with the default of four cascades. The RT probes therefore use a list of their own (every light that reaches the outermost cascade,
`bblight_rt_lights_buffer`). Before, spot, omni and area lights gave no bounce light in RT mode with four cascades (a test with three cascades, like `tests/bblight`, did not show it;
`tests/bblight_spot` has the default four).

### Known limits of direct shading

- **Dark rooms next to a sunlit patch.** With dark walls (albedo 0.05), a 0.3 m wall with a door and a sunlit patch on the floor inside, SDFGI (stock and RT probes alike) lights
  the floor deeper in the room (cloud, encoded means: path tracer 0.0038, stock 0.0155, direct 0.0159; PC: 0.0035 / 0.0090 / 0.0092). A flat floor cannot be lit by a flat sunlit
  patch, but the probes' octahedral texels are coarse and smear the grazing light into the upward lobe. At a 0.6 m wall direct shows it more strongly than stock (cloud 0.0136
  against 0.0084, path tracer 0.0029) because direct sees the patch at full brightness, the light cache averages it over its voxels. The averages are 3 to 4 of 255 in the encoded
  picture, so it is only visible with auto exposure; accepted for now. It is not a leak through walls and not the sun disc of the sky (a light-only sun gives the same numbers).
- **Area lights and the path tracer.** The raster renderer treats an area light as a fixed-power Lambertian emitter (the radiance falls with the area, `area_normalize_energy`), checked against the
  analytic value in a minimal scene (`tests/bblight/mini.tscn`: one white wall, one light, no bounce; pixel = pi * energy / area * form factor * distance^(2 - attenuation)). The path
  tracer's area light does not depend on the size of the light and has no emission cosine: at a light 2 m from a wall it gives the same value for 0.5 to 3 m side lengths
  (raster: 0.49 / 0.46 / 0.38 / 0.29), and at the walls of a room it is up to 7 times brighter than the raster. Omni lights agree exactly (energy / distance with the default attenuation).
  Calibrate area lights against the raster renderer, not against the path tracer, until the path tracer is fixed.

### Dropped experiment: depth moments

Branch `claude/bblight-rt-depth` keeps a variant that stores, per probe, a mean and a mean square of the ray distance (Chebyshev test as in
DDGI) to cut light leaks at double walls and corners. It costs 1.5 MB per cascade and one extra ray, and it did not replace the "count the hit one
cell earlier" trick of the SDF path (thin wall 0.1 / 0.2 / 0.3 m: 0.070 / 0.029 / 0.006 with maps against 0.068 / 0.028 / 0.006 without) nor
did it help at a 0.6 m door or a double wall. It was dropped in favour of direct shading and is kept only as a reference, there is no pull request.
