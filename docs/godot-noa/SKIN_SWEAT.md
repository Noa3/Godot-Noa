# Schweiß auf der Haut (Entwurf und Prototyp)

Noas Wunsch (2026-12-27, "Schweiz" gelesen als Schweiß): Schweiß als **optionale Schicht** im Hautmaterial, aus, solange man sie nicht
einschaltet, ohne Kosten und ohne Spuren im Export, wenn sie nicht benutzt wird. Gewünscht: feine Perlen, größere Tropfen, die wachsen,
sich lösen und nach unten laufen (auch wenn der Kopf sich bewegt oder kippt), eine nasse Spur, die wieder trocknet, Brauen, Falten und
Bart halten Tropfen auf, eine billigere Version für Mobile und Compatibility. Stand: Entwurf plus Prototyp in `tests/skin_sweat`
(GDScript und ein Shader, noch kein Engine-Code).

## Warum eine Karte und eine Simulation

Ein reiner Shader kann Tropfen nur als Funktion von Ort und Zeit zeichnen. Läuft ein Tropfen, kippt der Kopf, bleibt der Tropfen an der
Braue hängen und löst sich später, braucht er einen **Zustand**. Deshalb gibt es zwei Teile:

1. **Simulation** (CPU, wenige hundert Teilchen) im **UV-Raum** der Haut. Der Zustand klebt dadurch an der Oberfläche und folgt dem Kopf.
2. **Schweißkarte**: eine RGBA8-Textur im selben UV, die die Simulation schreibt und die Shader (Raster in allen drei Renderern und
   der Pfadverfolger) mit **einem** Zugriff lesen:

| Kanal | Inhalt |
|---|---|
| R, G | Normale (x, y) der Flüssigkeitsoberfläche; 0,5 = glatt. Perlen und Tropfen sind Kuppeln (Kontaktwinkel etwa 60 Grad). |
| B | Zeitpunkt der letzten Benetzung, in Einheiten von `time_window` Sekunden |
| A | Nässe 0..1 zum Zeitpunkt B |

Der Shader rechnet `nass = A * exp(-(sweat_time - B * time_window) / dry_time)`. Das **Trocknen kostet damit nichts** in der Simulation
(keine Schleife über die Karte), nur eine Exponentialfunktion im Shader. Aus `nass` folgen Rauheit (auf 0,04), Albedo (bis 18 % dunkler,
nasse Haut ist dunkler), ein Clear-Coat-Anteil für den scharfen Glanz und aus R, G die Normale.

## Simulation

- **Schwerkraft** = Welt-"unten", jeden Schritt in den Objektraum gedreht, auf die Tangentialebene des Dreiecks unter dem Tropfen
  projiziert und über die UV-Ableitungen (Tu, Tv je Dreieck) in eine Richtung im UV-Raum umgerechnet. So laufen Tropfen bergab, wenn
  sich der Kopf dreht oder kippt, und stehen auf waagerechter Haut still.
- **Perlen** wachsen mit der Schweißrate (Region-Karte: Stirn, Nase, Oberlippe stark, Wangen mittel) und lösen sich ab einem
  Radius (etwa 1,1 mm, auf Reibungsstellen größer) als **Tropfen** ab.
- **Tropfen** laufen, wenn `Masse * Hangabtrieb` größer ist als die Reibung des Ortes (Grundreibung plus Reibungskarte). Sie schlucken die
  Perlen auf ihrem Weg, verlieren etwas Masse als Spur, schlängeln leicht, verschmelzen bei Berührung und bleiben stehen, wenn sie zu
  klein werden.
- **Reibungskarte** (Brauen, Bart, Falten): ein Tropfen, der darauf trifft, bleibt stehen, sammelt Perlen und andere Tropfen ein und läuft
  erst weiter, wenn sein Gewicht die Reibung schlägt (Haften und Gleiten).
- Zeitschritt fest (1/30 s), Ergebnis deterministisch (Seed).

## Kosten und Schalter

- Aus (Standard): `SkinMaterial` bleibt wie es ist. Vorschlag für den Einbau: `SkinMaterial.sweat_enabled` tauscht den Shader gegen
  eine Variante mit dem Schweißblock (zwei Shader pro Klasse, wie schon bei den Presets), damit ein Material ohne Schweiß keinen Zweig und
  keine Textur im Shader hat. Die Simulation ist ein eigener Knoten (`SkinSweat`), der nur existiert, wenn man ihn anlegt.
- Speicher: eine Karte je Kopf, 2048 x 2048 RGBA8 = 16 MB (4096 x 4096 für Nahaufnahmen = 64 MB). Update je Frame nur dort, wo sich etwas
  bewegt (Perlenwachstum seltener); in der Engine als C++-Schleife über die Teilchen, nicht GDScript.
- **Mobile und Compatibility**: dieselbe Karte, ein Zugriff, keine Ableitungen: das ist schon die billige Fassung. Zusätzlich lassen sich
  Perlen unter einer Größe weglassen und die Karte mit weniger Auflösung (1024) fahren.

### Geschwindigkeit (Cloud, Software-Vulkan, Gesichtsausschnitt, 9 s Simulation)

Die Simulation läuft im physikalischen Prozess (0,4 bis 0,7 ms je Schritt). Das Zeichnen der Wasserkappen läuft auf einem
Arbeits-Thread (WorkerThreadPool) mit einer Kopie von Perlen und Tropfen; der Hauptthread lädt nur noch die fertige Karte hoch.
Perlen werden über ein Zellengitter verschmolzen und von Tropfen eingesammelt (vorher Paare). Die Ausgabekarte bleibt stehen,
nur die zuvor nassen Texel und die neuen Spurtexel werden zurückgesetzt. Nach dem Hochladen gibt das Bild den Puffer wieder frei,
sonst würde der nächste Aufbau 16 bis 64 MB kopieren.

| Karte | Aufbau (Worker) | Upload (Hauptthread) | Simulation je Schritt |
|---|---|---|---|
| 1024 | 12 ms | 1,2 ms | 0,4 ms |
| 2048 | 27 ms | 6 ms | 0,7 ms |
| 4096 | 57 ms | 29 ms | 0,7 ms |

Vorher (alles auf dem Hauptthread): 1024: 34 ms, 2048: 65 + 6 ms, 4096: 139 + 30 ms. Ganzer Kopf, 4096, 10 s im Voraus berechnet:
34 s, jetzt 7,5 s. Hauptthread-Kosten im laufenden Betrieb: 2048 etwa 7 ms je Aktualisierung (20 Hz), 4096 etwa 30 ms
(dort lohnt eine geringere Aktualisierungsrate).
`get_statistics()` liefert zusätzlich `avg_step_ms`, `avg_compose_ms`, `avg_upload_ms`.

Streifen: Perlen und Drüsen werden nicht mehr dort gesetzt, wo das UV2-Layout gestreckt ist (Verhältnis der Texelachsen über 2,6; bei 1,8 blieb die Stirn mit ihren Falten fast leer),
weil sie dort als kurze Striche erscheinen.

### Nähte zwischen UV2-Inseln

Das UV2-Layout des Kopfes besteht aus mehreren Inseln (Zylinder, Nase, Scheitel, Ohren). Wo ein Tropfen den Rand einer Insel erreicht,
sucht die Simulation die Kante auf der anderen Seite (gleiche Position im 3D, andere im UV; beim Aufbau über zusammengeschweißte
Eckpunkte gefunden), setzt den Tropfen an dieselbe Stelle der Kante, übernimmt die 3D-Richtung und die restliche Strecke, und er läuft
weiter. Masse und Größe bleiben gleich (Größe in mm, die Karte rechnet pro Texel um). Gibt es keine Fortsetzung (Rand der Haut oder
ein übersprungenes Dreieck), verschwindet der Tropfen wie vorher. `get_statistics()["seam_crossings"]` zählt die Übergänge.
Grenze: ein großer Tropfen auf der Naht wird dort an der Inselkante abgeschnitten (die Kappe wird nur auf einer Seite gezeichnet).
Test: `tests/skin_sweat_seam` (Wand mit und ohne Schnitt, gleich viel Nässe unterhalb des Schnitts).

## Pfadverfolgung

Der Trefferschatten liest dieselbe Karte: Rauheit = mix(Rauheit, 0,04, nass), Albedo * (1 - 0,18 * nass), Normale aus R, G, dazu den
Wert `sweat_time`. Mehr braucht er nicht, deshalb wird die Karte vom Simulator fertig geschrieben und nicht im Shader aus Hilfsfunktionen
berechnet.

## UV-Anforderung an den Inhalt (Kopf)

Die Simulation braucht auf dem Kopf ein **eindeutiges UV**: jeder Hautpunkt hat genau eine Stelle in der Karte. Das Albedo-UV des alten
Mannes faltet die gespiegelten Kopfhälften in einen Atlas (links und rechts liegen übereinander): dort hätten beide Gesichtshälften
dieselben Tropfen, und die Schwerkraft wäre auf einer Seite gespiegelt falsch. Gebraucht wird ein zweites UV-Set (`UV2` in der glb)
ohne Überlappung für Kopf und Hals, mit etwa gleicher Texeldichte überall im Gesicht (0,1 mm je Texel bei 2048² wäre für die Stirn
reichlich) und möglichst wenigen Nähten (Tropfen, die über eine Naht laufen, bleiben an ihr hängen). Außerdem hilfreich: eine
Reibungskarte aus Brauen, Bart und Haaransatz (aus der Strähnendichte, die das Inhaltsskript schon kennt) und Falten aus der Normalenkarte.

## Prototyp (`tests/skin_sweat`)

Ein 80-mm-Ausschnitt einer Kugel (Radius 100 mm, isotropes UV) mit Hautshader, Brauenband (hohe Reibung, behaarte Albedo) und drei
Falten. Bei 5 s kippt der Ausschnitt um 70 Grad, die Tropfen laufen danach in die neue Richtung. Aufruf:
`godot --path tests/skin_sweat -- --seconds=14 --fps=20 --size=1024 --amount=0.6 --out=/tmp/sweat/a --stills=3,4.9,9,13.5`
(schreibt Einzelbilder und Standbilder, der Clip entsteht mit ffmpeg). `--amount` ist die Schweißmenge 0..1.

## Einbau in die Engine (Modul `material_types`)

- `SkinSweat` (Node, C++, `skin_sweat.cpp`): dieselbe Simulation wie der Prototyp. Ziel `target` (MeshInstance3D, Fläche `surface`), Layout
  = UV2 (ohne Überlappung), optionale Karten `rate_texture` (wie viel Schweiß) und `friction_texture` (wo Tropfen haften), `amount`,
  `density`, `drop_radius_mm`, `dry_time`, `random_seed`, `map_size` (1024/2048/4096). Läuft im Physik-Prozess, lädt die Karte
  ca. 20-mal je Sekunde hoch. Die Schwerkraft ist die Welt-Abwärtsrichtung, in den Objektraum gedreht: Kippen des Kopfes ändert den Weg.
  `simulate(s)` rechnet sofort, `reset()` beginnt trocken mit demselben Seed (Läufe wiederholen sich exakt).
- `SkinMaterial.sweat_enabled`: zweiter Shader derselbe Klasse (`#define SKIN_SWEAT`), also kein Aufpreis ohne Schweiß. Liest die Karte
  in UV2, baut den Tangentenrahmen aus den UV2-Ableitungen, setzt Normale (60 % der Wasserkuppe), Rauheit, Clearcoat; die Dunkelung am
  Rand ist klein und verschwindet, wenn eine Perle kleiner als ein Pixel wird. Highlights kommen von den echten Lichtern und der
  Umgebung (kein eigener Schein mehr wie im Prototyp).
- Verhalten, das der Koordinator verlangt hat: wenige Tropfen gleichzeitig (Obergrenze nach Fläche und `amount`), Freigabe der Perle nur
  mit Wahrscheinlichkeit, Haft-Gleit-Wechsel durch Rauschen auf der Reibung, unregelmäßiger Weg, weiche breite Spuren (nur im Glanz).
- Test: `tests/skin_sweat_node` (Kugelausschnitt mit UV2 = UV, fester Seed). Zeilen `SWEATNODE`: Perlen/Tropfen nach 4 und 10 s,
  Nassanteil, `shader_variant=true picture_changed=true`, `repeat ... same=true` (dieselbe Zahl nach `reset()`).
- Kopf-Test (nicht im Repo, Bilder in `/mnt/project-files/old-man/engine_sweat/v2/`): Stirn/Nase des alten Manns, 4096-Karte
  (0,08 x 0,11 mm je Texel im Gesicht), Himmel als Umgebung. Zwei Bänder des UV2 sind unbrauchbar (Brauen/Augenhöhlen, Nasenunterseite,
  Dehnung bis 500-fach); gestreckte Dreiecke zählen als keine Haut.

## Offen

- Wunsch "dünner Film zwischen den Tropfen": die Spur ist schon ein Film; ob eine Grundnässe im Gesicht dazukommt, entscheidet das Bild.
- Brechung in den Tropfen (Haut leicht vergrößert darunter) und Licht, das durch große Tropfen fällt: später, braucht Tiefenzugriff.
- Fremdkörper wie Haare, die Tropfen führen (Bart): Reibungskarte genügt für den ersten Schritt.
- Mobile/Compatibility: der Shader nutzt nur Textur, Ableitungen und Standardausgaben; auf dem PC noch ungeprüft.
- Pfadverfolgung: Karte in einer Trefferschattierung lesen (der RT-Thread kennt das Format: RG Normale, B Zeit, A Nässe).
