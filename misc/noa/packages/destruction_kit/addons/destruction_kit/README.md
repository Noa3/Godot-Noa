# Destruction Kit

Dinge, die kaputtgehen: Mauern, Säulen, Kisten, Fensterscheiben, Vasen. Optionales Paket für Godot-Noa, nur GDScript, kein fremder Code.

Der Weg: Du schneidest ein Modell **einmal im Editor** in Stücke. Im Spiel wird nichts geschnitten. Ein unbeschädigtes Ding ist ein Mesh mit einer Kollisionsform, kostet also nicht mehr als eine normale Wand. Erst beim ersten Treffer wird es durch seine Stücke ersetzt. Ein Treffer schwächt die **Bindungen** zwischen den Stücken in der Nähe. Eine Bindung reißt, wenn der Stoß größer ist als ihre Festigkeit mal ihre Fläche (die Schnittfläche, die zwei Stücke teilen). Stücke, die dann nicht mehr an dem festgehaltenen Teil hängen, fallen als lose Körper ab. Der Rest bleibt stehen.

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Destruction Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/destruction_kit`.
2. **Projekt > Projekteinstellungen > Plugins > Destruction Kit** einschalten. Das macht nur die Einstellungen unter *Noa > Destruction* sichtbar. Die Knoten laufen auch ohne.
3. Einen Knoten **Destructible3D** in die Szene stellen, **Source Mesh** setzen, **Fracture** drücken (Schalter im Inspektor). Mit **Preview Spread** siehst du die Stücke auseinandergezogen.

Das Ergebnis liegt in `fracture_data`. Als `.res` speichern (Rechtsklick auf die Ressource > Speichern), wenn mehrere Kopien dieselben Stücke teilen sollen.

Demo: `res://addons/destruction_kit/demo/destruction_demo.tscn` (Mauer, Säule, Glasscheibe, Kiste; Leertaste oder Mausklick schießt, E sprengt den Fuß der Mauer, Tasten 1 bis 4 Qualität).

## Destructible3D

Er ist ein `RigidBody3D`. Ohne Anker (`anchor = NONE`) ist er ein normaler Körper (eine Vase, eine Kiste), mit Anker steht er fest, bis er getroffen wird.

| Einstellung | Bedeutung |
| --- | --- |
| `source_mesh`, `intact_shape` | Das heile Modell (muss geschlossen sein) und seine Kollisionsform. Leer = die konvexe Hülle des Modells. Für einen Bogen: eigene Form |
| `piece_count`, `fracture_seed`, `pattern`, `focus` | Wie viele Stücke, welcher Zufall, `EVEN` (überall gleich große Stücke) oder `CLUSTERED` (kleine Stücke nahe `focus`, große weit weg) |
| `strength` | `GLASS`, `WOOD`, `BRICK`, `CONCRETE`, `STONE` setzen `bond_strength` (40, 200, 450, 900, 1600); `CUSTOM` lässt deinen Wert |
| `bond_strength` | Impuls (kg m/s) je Quadratmeter Bindung, den sie hält |
| `impact_threshold` | Treffer mit weniger Impuls tun nichts. Ein geworfener Ball sind einige, ein Auto hunderte |
| `anchor`, `anchor_depth` | Welche Stücke die Welt festhält: unten (Wand), oben (Schild), keine. Tiefe in Metern |
| `break_on_contact` | Bricht selbst, wenn etwas hart genug dagegen stößt (liest den Stoß aus den Kontakten) |
| `debris_lifetime`, `small_fraction` | Sekunden bis lose Stücke verschwinden (0 = aus der Qualitätsstufe); wie klein ein "kleines" Stück ist (Bruchteil des Durchschnitts) |

Aus dem Code: `damage(world_point, impulse, radius = 0)` (ein Treffer, gibt die Zahl der losen Stücke zurück), `explode(origin, impulse, radius)`, `shatter_at(point, radius)`, `get_standing_piece_count()`, `is_broken()`. Signale: `damaged`, `broke(loose)`, `piece_dust(point, size)` (hier ein Staubwölkchen spawnen), `collapsed`.

**Schießen und Explosionen:** Der Impuls ist Masse mal Geschwindigkeit des Treffers. Eine Kugel von 25 kg mit 28 m/s sind 700. Eine Sprengung ruft `explode` mit Stärke und Radius auf; die Stärke fällt zum Rand hin auf null.

## Wie Stücke entstehen (FractureTool)

`FractureTool.fracture(mesh, count, seed, pattern, focus)` streut Punkte in das Modell (Dart-Throwing mit Mindestabstand) und schneidet das Modell an den Mittelebenen zwischen je zwei Punkten (3D-Voronoi). Die Schnittflächen werden zugemacht, jedes Stück bekommt Netz (außen mit dem Material des Modells, innen mit `inner_material`), eine konvexe Kollisionsform und seine Bindungen. Mehrere Oberflächen und Materialien bleiben erhalten.

Gemessen: Wand (Quader) mit 24 / 60 / 120 Stücken 20 / 124 / 366 ms; eine Kugel mit 4000 Dreiecken und 60 Stücken gut 2 s. Das passiert im Editor, nie im Spiel. Die Stücke sind geschlossen (kein Loch in der Oberfläche) und ihre Volumen ergeben das Volumen des Modells, bei Quader, Kugel und Zylinder geprüft.

## Kosten im Griff

- **Intakt kostet fast nichts:** 100 unbeschädigte Wände mit je 60 Stücken kosten die Physik zusammen etwa 1 ms je Bild (Headless-Build, 4 Kerne der Cloud).
- **Der Bruch selbst:** 60 Stücke bauen (Knoten, Formen) in etwa 3 ms. Die losen Körper entstehen auf mehrere Bilder verteilt (Qualitätsstufe: 6 / 10 / 16 / 24 je Bild); je Bild kostet das 0,4 bis 0,6 ms.
- **Qualitätsstufen** (`DestructionSettings.set_quality(...)`, im Spiel umschaltbar, Standard in *Noa > Destruction > Quality*): lose Stücke gleichzeitig 60 / 160 / 400 / 1000, Lebensdauer 4 / 8 / 15 / 30 s, Anteil der kleinen Stücke, die echte Stücke bleiben (0 / 30 / 70 / 100 %; der Rest wird zu Staub, `piece_dust`). Das Limit und die Lebensdauer lassen sich in den Projekteinstellungen überschreiben.
- **Über dem Limit** verschwinden zuerst die kleinen, dann die ältesten Stücke (schrumpfen in 0,6 s, ohne Kollision). Stücke, die 1,5 s schlafen, werden eingefroren und kosten nichts mehr, bis sie verschwinden.
- Kleine Stücke stoßen mit der Welt und mit großen Stücken, nicht mit anderen kleinen. Das spart die meiste Kollisionsarbeit.

## Grenzen

- Das Modell muss **geschlossen** sein, ohne Tunnel (kein Henkel, kein Loch durch das Modell). Offene Modelle melden eine Warnung, Tunnel werden gefüllt.
- Die Stücke eines nicht-konvexen Modells können selbst nicht-konvex sein; ihre Kollisionsform ist die konvexe Hülle.
- Die Zerlegung ist fest: Ein Treffer löst vorbereitete Stücke, er schneidet keine neuen. Ein loses Stück zerbricht nicht noch einmal.
- Qualitätswechsel gilt für alles, was ab dann bricht; schon gebrochene Dinge bleiben, wie sie sind.
- Gebrochene Dinge werden nicht gespeichert. Nach dem Laden eines Spiels sind sie wieder heil, oder du speicherst, welche Dinge kaputt waren, und rufst `shatter_at` beim Laden auf.
- Raytracing und Pfadverfolgung sehen die Stücke wie jedes andere Netz.
- Getestet: Tests ohne Fenster (siehe unten) und ein Demo-Lauf ohne Fehler. **Nicht gesehen:** das Bild auf einer Grafikkarte (Innenseiten, Material, Schatten) und das Spielgefühl (Gewichte, Festigkeiten sind Schätzwerte zum Nachstellen).

## Prüfen

```bash
godot --headless --path misc/noa/packages/destruction_kit -s tests/run.gd
```

gibt `RESULT: PASS` aus. Geprüft werden das Schneiden (Anzahl, geschlossene Stücke, Volumen, Bindungen, gleicher Seed gleiches Ergebnis, Cluster), eine Mauer (heil kostet ein Netz und eine Form, Schwelle, harter Treffer, nichts hängt in der Luft, Signale, Debris-Körper), das Limit, die Lebensdauer, Staub je Qualitätsstufe und ein Ball, der die Mauer über die Kontakte trifft.

## Herkunft und Lizenz

Eigene Arbeit von Noa und den Mitwirkenden von Godot-Noa. Kein fremder Code, keine fremden Bilder, Modelle oder Töne. Es gelten die Bedingungen der Noa-Ergänzungen, siehe `LICENSE-NOA.md` (liegt im Paket); das schließt unter anderem das Training von KI-Modellen mit diesem Material aus.
