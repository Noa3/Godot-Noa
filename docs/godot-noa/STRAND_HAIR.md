# StrandHairMaterial: Haare als dünne Bänder mit Strähnen-Beleuchtung

Neue Klasse im Modul `material_types` (`StrandHairMaterial`, ein `ShaderPresetMaterial`). `HairMaterial` (Karten mit Strähnentextur) bleibt unverändert, bestehende Projekte sehen gleich aus. Für Haare, die Geometrie sind: ein dünnes Band je Strähne.

## Was sie löst

1. **Beleuchtung je Strähne (Marschner-artig).** Hauptglanz (leicht neben der Spiegelrichtung), Licht durch die Strähne (macht Haar im Gegenlicht leuchtend), zweiter, getönter Glanz; dazu ein weicher Körper (Kajiya-Kay, mit `scatter` aufgehellt, steht für das Streuen zwischen den Strähnen). Die Strähnenrichtung kommt aus dem Band selbst (Richtung, in der V wächst), das Mesh braucht dafür keine Tangenten.
2. **Mindestbreite mit Abdeckung.** Strähnen sind oft dünner als ein Pixel und zerfallen dann zu einzelnen Punkten (der alte Mann: 0,28 mm = 0,17 Pixel). Mit `min_width_pixels` > 0 wird das Band im Vertex-Shader auf mindestens diese Pixelbreite verbreitert und um das gleiche Verhältnis durchsichtig gemacht. Gemischt wird normal (Transparenz-Durchgang, kein Tiefenschreiben). Compatibility mischt in sRGB (seine Ausgabe ist sRGB): eine Abdeckung von 0,2 ergäbe dort nur etwa 0,03 in linearem Licht, dünnes Haar wurde halb so hell (PC-Messung `thin`: 0,2456 gegen 0,5099). Dort wird die Abdeckung mit `pow(coverage, 1/1,6)` angehoben; 1/2,2 wäre für eine Lage exakt, aber Strähnen überlappen. Messwert `thin` (Cloud = PC): 600 Strähnen 0,585 (vorher 0,245, Soll 0,510), 200 Strähnen 0,188 (Soll 0,224); Forward+ und Mobile unverändert.
3. **Wurzel-Abdunklung und Schattenleck.** Nahe der Kopfhaut liegen die Strähnen unter den anderen (`root_darkening`). `shadow_leak` lässt einen Teil des Lichts durch Schatten, weil Strähnen in der Schattenkarte einander viel stärker abschatten als echtes Haar.

## Was das Mesh braucht

- V wächst von der Wurzel zur Spitze (`tip_at_v_one`).
- Nur für `min_width_pixels` > 0: `ARRAY_TANGENT` mit der Strähnenrichtung in xyz (Modellraum, Wurzel zur Spitze) und `ARRAY_TEX_UV2` mit x = +1 an der Bandseite, die in Richtung `cross(Tangente, Normale)` liegt, -1 an der anderen. `strand_width` und `tip_width_scale` müssen die Breite im Mesh angeben (0,28 mm, Spitze 0,07).

## Messungen (Cloud, Software-Vulkan, `tests/hair_strands`)

`godot --path tests/hair_strands --rendering-method forward_plus -- --scene=lobes|rotate|thin [--frames=3] [--strands=N] [--widths=0,1.2]`

| Messung | Ergebnis |
|---|---|
| `lobes`: Helligkeit eines breiten Bandes, Licht über die Neigung gefahren, gegen unabhängige Auswertung desselben Modells in GDScript | Verhältnis 1,00 über den ganzen Verlauf (Spitze bei Neigung 8 bis 15 Grad) |
| `rotate`: Band und Licht um 40 Grad zusammen gedreht | gleiche Werte (Strähnenrichtung aus Ableitungen stimmt) |
| `thin`, 20 einzelne Strähnen (0,17 Pixel breit): Summe der Helligkeit, ohne und mit 1,2 Pixel | 488 gegen 483 (99 %), Rauschen zwischen Nachbarpixeln 0,21 gegen 0,07 |
| `thin`, 600 Strähnen (dicht, Überlappung) | Mittel 0,510 gegen 0,502 (98 %), Rauschen 0,70 gegen 0,21 |

Mischart: normales Alpha-Blending. Alpha-Hash verlor 30 % Helligkeit (die Hashwerte überlappender Strähnen sind verwandt), Alpha-to-Coverage fast alles (alle Fragmente gleicher Alpha-Stufe belegen dieselben Samples). MSAA oder TAA senken das Rauschen noch einmal.

## Alter Mann (Cloud, 1050x1320, Vorderansicht)

Bei `hair_color` 0,64 trifft die mittlere Helligkeit der Bartfläche die Cycles-Referenz (0,33 gegen 0,30, Haar links 0,49 gegen 0,44); mit 1,0 war sie 2,2-fach zu hell. Die Haare sind geschlossene Strähnen statt grauer Punkte. Was gegenüber Cycles bleibt: weniger Kontrast zwischen einzelnen Strähnen (Mindestbreite 1 Pixel mittelt die Feinheit weg) und eine dünnere Behaarung oben auf dem Kopf (Inhalt).

## Grenzen

- Kosten auf der GPU sind in der Cloud nicht messbar (Software-Rendering). Die Bänder sind Dreiecke, ein Kopf hat etwa 1,6 Mio Scheitelpunkte Haar; mit Mindestbreite wächst die Zahl der Fragmente (Überzeichnung), bei Alpha-Blending ohne Tiefenschreiben.
- Eigene Schatten der Strähnen (Deep Opacity) sind nicht gebaut: nur `shadow_leak` und `root_darkening` als Näherung.
- Der Pfadverfolger sieht nur die Albedo, nicht das Strähnenmodell.
- Forward+, Mobile und Compatibility geben bei `lobes` dieselben Werte (Verhältnis 0,98 bis 1,00 zum Modell).
