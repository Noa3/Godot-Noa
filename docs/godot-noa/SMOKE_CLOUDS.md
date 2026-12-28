# Rauchwolken (`SmokeCloud3D`)

Teil des Plans „Volumetrisches Licht und Nebel“ (Noas Wunsch: eine Rauchgranate wie in CS2, mit eigener Farbe, die das Licht
von Mündungsfeuer und Umgebung teilweise zeigt). Stufe 1: die Wolke selbst. Stufe 2: Löcher durch Schüsse und Explosionen
in feiner Auflösung.

## Warum kein Partikelsystem

Eine Rauchgranate ist ein Volumen: man sieht nichts durch sie hindurch, sie füllt einen Raum und hört an Wänden auf. Mit
Partikeln braucht man sehr viele (Kosten, Löcher zwischen den Bildflächen) und sie wissen nichts von Wänden. Die Wolke hier ist
ein grobes 3D-Dichtegitter, das ein Shader mit Raymarching zeichnet, genau wie `FogZone3D` und `LightBeam3D`.

## Der Knoten

`SmokeCloud3D` (Modul `smoke_clouds`): an die Stelle setzen, an der der Rauch austritt, `start()` aufrufen (oder
`auto_start`). Wichtige Eigenschaften: `volume` (m³, 150 ist eine Kugel mit 3,3 m Radius), `emit_time` (bis zur vollen Größe),
`size` (Kasten um den Knoten, den die Wolke nicht verlassen kann), `color`, `density`, `lifetime`/`fade_time`,
`collision_mask` (welche Physikebenen den Rauch stoppen, 0 = keine Wände), Aussehen (`erosion`, `noise_*`, `wind`), Licht
(`ambient`, `sun_glow`, `light_glow`, `max_lamps`, `receive_shadows`, `self_shadow_*`), Qualität (`cell_size`, `steps`).
Methoden: `start()`, `fade_out()`, `clear()`, `add_hole(position, radius)`, `get_density_at(position)` (für Spielregeln wie
Sichtschutz), Signal `finished`.

```gdscript
var smoke := SmokeCloud3D.new()
smoke.color = Color(0.85, 0.2, 0.18)   # roter Rauch
smoke.volume = 200.0
add_child(smoke)
smoke.global_position = grenade.global_position
# Schuss oder Explosion nimmt Rauch weg; er fließt in refill_time zurück:
smoke.add_hole(impact_point, 1.2)
```

## So funktioniert es

- **Gitter.** Beim Start wird ein Gitter um den Knoten aufgebaut (Zellgröße `cell_size`, höchstens etwa 120000 Zellen).
- **Ausbreitung.** Der Rauch füllt die Zellen in der Reihenfolge ihrer Weglänge zur Quelle (Fast Marching, eine euklidische
  Entfernung auf dem Gitter), bis das Volumen verbraucht ist. Der Weg wird um Wände herum gemessen und führt durch Türöffnungen,
  nicht durch die Wand daneben. Die Wolke wächst in `emit_time` (schnell am Anfang, dann langsamer); die vorderste Schicht
  ist weich gefüllt.
- **Wände.** Zellen und Flächen werden bei Bedarf mit der Physik abgefragt (Punkt in einem Körper, Strahl zwischen zwei
  Zellmitten), so zählen auch dünne Wände und geschlossene Türen. Alle 0,5 s wird neu gefragt (Türen, bewegte Dinge) und die
  Reihenfolge neu berechnet (etwa 4 ms für eine Wolke von 5000 Zellen im Cloud-Test, die Abfragen dominieren). Zellen in einer
  Wand zeigen die Dichte ihrer Nachbarn, damit der Rauch bis an die Fläche reicht.
- **Zeichnen.** Rückseiten eines Kastens, Strahlmarsch bis zum Szenen-Tiefenpuffer (Boden, Wände und Gegenstände stehen
  richtig davor oder darin, Kamera im Rauch geht). Gezeichnet und marschiert wird nur der Kasten um den belegten Teil des
  Gitters (bei jedem Hochladen neu berechnet), nicht das ganze Gitter: die Schritte gehen in den Rauch, nicht in leere Luft.
- **Struktur.** Drei Maßstäbe Billows (groß, mittel, fein) rollen langsam gegeneinander (`wind`, `noise_speed`) und werden
  von einem langsamen Warp verbogen. Sie fressen die dünnen Ränder an (`erosion`) und lassen das Innere unregelmäßig dick
  (`billows`). Der Rand der Wolke ist weich gefüllt, dazu kommt das Rauschen: keine glatte Kugel.
- **Rand.** Die Kontur ist keine glatte Kuppel (`edge_roughness`): ein grober Versatz entlang der Richtung von der Mitte nach
  außen gibt Klumpen verschiedener Größe, am äußeren Rand lösen sich dünne, nach oben gezogene Fetzen. Am Boden kriecht eine
  dünne Schicht nach außen (`base_spread`, nur wenn unter der Wolke ein Boden liegt), und der Rauch wird kurz vor Flächen weich
  ausgeblendet, damit keine harte Linie entsteht. Der Rand wird nur dort berechnet, wo er hinkommen kann (eine Probe zuerst).
- **Licht auf Flächen.** `surface_shadow`: für Flächen im Kasten (Boden, Wände) wird der Rauch zwischen Fläche und Sonne
  beziehungsweise Lampen gemessen und die Fläche darunter abgedunkelt (eine schwarze Schicht unter dem Rauch, Gewicht je Licht =
  seine Helligkeit an der Stelle, Umgebungslicht bleibt). Die Wolke wirft so einen Schatten auf den Boden, und eine Lampe hinter
  der Wolke beleuchtet den Boden weniger. Der Schatten endet weich am Rand des gezeichneten Kastens.
- **Abtastung.** Der Startversatz je Pixel kommt aus einer kleinen Blaurausch-Textur (64 x 64, beim Start im Code gerechnet): das
  frühere Schachbrett-/Punktmuster ist weg, übrig ist feines Korn bei wenigen Schritten. Die feinste Rauschstufe und die Fetzen
  werden nur genutzt, wenn der Schritt kurz genug ist (mehr `steps` = mehr Feinheit).
- **Licht.** Lampen (Omni/Spot, die stärksten und nächsten, höchstens 4), die stärkste Sonne, Umgebungslicht aus dem
  Environment (Farbe und Stärke; bei Himmel als Quelle das gemischte Himmelsblau, zur Hälfte entsättigt), Farbe des Rauchs als
  Tönung. Alle Farben werden von sRGB nach linear umgerechnet (das hatte den Blitzfarbton zu Creme gebleicht). Das direkte Licht
  wird weich bei 1 abgeschnitten, ohne den Farbton zu ändern: ein sehr starker oranger Blitz bleibt orange.
- **Streuung.** Vorwärtsstreuung (`anisotropy`, Standard 0,6) mit einem kleinen Rückstreuanteil: ein Licht hinter dem Rauch
  lässt dünne Stellen und Ränder leuchten, die Seiten sind dunkler. Die Seite einer Billow zum Licht ist heller als die
  abgewandte (Verlauf der Billows Richtung Licht), die abgewandten, dichten Teile werden bläulich (`shade_color`) und bekommen
  nur wenig Licht (der Rauch lässt auch dort etwas durch, Mehrfachstreuung). Das Umgebungslicht wird von dem Rauch darüber und
  außen abgeschwächt: die Tiefe der Wolke und die Höhlung eines Lochs sind dunkler. Die Lampenliste kennt auch ausgeschaltete Lichter im Bereich
  und wird bei jedem neuen Licht im Baum sofort neu aufgebaut: ein Mündungsfeuer, das erst ein Bild lang existiert oder
  eingeschaltet wird, beleuchtet den Rauch in diesem Bild (Test `--appear=1`).
- **Schatten.** Der Rauch beschattet sich selbst (`self_shadow_steps` Proben Richtung Licht durch das Gitter, 0 = aus; die
  Proben liegen nahe am Punkt dichter und werden nur leicht versetzt, sonst entsteht ein Schraffurmuster): die Seite weg vom
  Licht ist dunkler. In Forward+ und Mobile schneiden die Schattenkarten der Lichter dazu Schatten in den Rauch
  (`receive_shadows`, Funktionen siehe `SHADOW_LOOKUP.md`).

## Renderer

Forward+ und Mobile gleich. Compatibility: der Shader gleicht die sRGB-Auslegung des Unshaded-Ausgangs aus und sieht dann wie
Forward+ aus (die Szene selbst hat dort einen anderen Tonemapper). Läuft, aber ohne Schattenkarten der Lichter (Wände schatten das Licht im Rauch
nicht ab); Selbstschatten gibt es auch dort. Gebaut auf PR 186 (die Schattenfunktionen); ohne sie fehlt der Engine-Teil.

## Kosten

Auf dem PC zu messen. Gitter: einmal je Wolke bis zu 120000 Bytes als 3D-Textur, neu hochgeladen nur solange die Wolke wächst
oder ein Loch sich füllt. CPU: pro Physikschritt eine Runde über alle Zellen (nur Zahlenvergleich, kein Rechnen), alle 0,5 s
die Reihenfolge. GPU: `steps` Proben je Pixel im Kasten, dazu je Lampe und Sonne `self_shadow_steps` Texturzugriffe. Der Rauch
bricht bei 99 % Deckung ab, deshalb ist eine Kamera mitten im dichten Rauch billiger als am Rand. Mehrere Wolken kosten
mehr: jede zeichnet ihren Kasten. `max_lamps`, `self_shadow_steps`, `steps` und `cell_size` sind die Stellschrauben.
Der Flächenschatten kostet nur Pixel, deren Fläche im Kasten liegt (sechs Proben je Licht). `tests/smoke_clouds/measure_steps.sh`
misst 32, 48 und 64 Schritte, mit und ohne die neuen Randeffekte (`--rough=0 --spread=0 --surf=0` ist der alte Stand).

## Grenzen (Stufe 1)

- Der Flächenschatten gilt nur für Flächen im gezeichneten Kasten um die Wolke und endet dort weich: ein langer Schatten bei tiefer
  Sonne reicht nicht darüber hinaus. Er ist eine Annäherung (sechs Proben je Licht), keine Schattenkarte.
- Die Zellen sind grob (0,4 m): Löcher von Schüssen sind Kugeln dieser Größe; feine Tunnel kommen in Stufe 2.
- Der Kasten der Wolke ist fest (Weltachsen, Drehung und Skalierung des Knotens zählen nicht); die Wolke bewegt sich nicht mit
  dem Knoten.
- Der Rauch steigt und sinkt nicht und windet sich nicht um Hindernisse; er hat die Form „nächste Zellen zuerst“.
- Nur das Licht von bis zu 4 Lampen wirkt gleichzeitig; Lichter außerhalb ihres Bereichs zählen nicht.
- Transparente Gegenstände (Glas, Partikel) stehen nicht im Tiefenpuffer: der Rauch wird über sie gezeichnet.

## Test

`tests/smoke_clouds`: Raum (24 × 6 × 16 m) mit Trennwand und Türöffnung, Tisch und Kiste, Wolke links der Wand. Aufrufe nach
`--`: `--seconds=`, `--volume=`, `--color=gray|red|green`, `--flash=none|in|out|both` (kurzes Mündungsfeuer innerhalb oder
außerhalb des Rauchs), `--appear=1` (das Licht entsteht erst im letzten Bild), `--sun=`, `--lamp=1`, `--camera=front|top|inside|door`,
`--walls=0|1`, `--self=`, `--shadows=0|1`, `--hole`, `--scene=room|day`, `--sun_dir=x,y,z` (Tageslicht, Sonnenrichtung), `--steps=`, `--density=`, `--erosion=`, `--probe`, `--scale=`, `--time=`,
`--out=`. Im Cloud-Test (Software-Vulkan, 960 × 540): Forward+ und Mobile gleich, Compatibility läuft, Vulkan-Validierung
(`--gpu-validation`) ohne Shaderfehler. Bildzeiten gibt es erst vom PC.
