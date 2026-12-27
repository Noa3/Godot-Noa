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

## Offen

- Wunsch "dünner Film zwischen den Tropfen": die Spur ist schon ein Film; ob eine Grundnässe im Gesicht dazukommt, entscheidet das Bild.
- Brechung in den Tropfen (Haut leicht vergrößert darunter) und Licht, das durch große Tropfen fällt: später, braucht Tiefenzugriff.
- Fremdkörper wie Haare, die Tropfen führen (Bart): Reibungskarte genügt für den ersten Schritt.
- Einbau: C++-Knoten `SkinSweat` im Modul `material_types`, Shader-Variante des SkinMaterial, Test mit festem Seed (Zahl der Tropfen,
  Strecke, Richtung nach dem Kippen) in `tests/skin_sweat`.
