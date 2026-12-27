# StrandHairMaterial: Haare als dünne Bänder mit Strähnen-Beleuchtung

Neue Klasse im Modul `material_types` (`StrandHairMaterial`, ein `ShaderPresetMaterial`). `HairMaterial` (Karten mit Strähnentextur) bleibt unverändert, bestehende Projekte sehen gleich aus. Für Haare, die Geometrie sind: ein dünnes Band je Strähne.

## Was sie löst

1. **Beleuchtung je Strähne (Marschner-artig).** Hauptglanz (leicht neben der Spiegelrichtung), Licht durch die Strähne (macht Haar im Gegenlicht leuchtend), zweiter, getönter Glanz; dazu ein weicher Körper (Kajiya-Kay, mit `scatter` aufgehellt, steht für das Streuen zwischen den Strähnen). Die Strähnenrichtung kommt aus dem Band selbst (Richtung, in der V wächst), das Mesh braucht dafür keine Tangenten.
2. **Mindestbreite mit Abdeckung.** Strähnen sind oft dünner als ein Pixel und zerfallen dann zu einzelnen Punkten (der alte Mann: 0,28 mm = 0,17 Pixel). Mit `min_width_pixels` > 0 wird das Band im Vertex-Shader auf mindestens diese Pixelbreite verbreitert und um das gleiche Verhältnis durchsichtig gemacht. Gemischt wird normal (Transparenz-Durchgang, kein Tiefenschreiben). Compatibility mischt in sRGB (seine Ausgabe ist sRGB): eine Abdeckung von 0,2 ergäbe dort nur etwa 0,03 in linearem Licht, dünnes Haar wurde halb so hell (PC-Messung `thin`: 0,2456 gegen 0,5099). Dort wird die Abdeckung mit `pow(coverage, 1/1,6)` angehoben; 1/2,2 wäre für eine Lage exakt, aber Strähnen überlappen. Messwert `thin` (Cloud = PC): 600 Strähnen 0,585 (vorher 0,245, Soll 0,510), 200 Strähnen 0,188 (Soll 0,224); Forward+ und Mobile unverändert.
3. **Wurzel-Abdunklung und Schattenleck.** Nahe der Kopfhaut liegen die Strähnen unter den anderen (`root_darkening`). `shadow_leak` lässt einen Teil des Lichts durch Schatten, weil Strähnen in der Schattenkarte einander viel stärker abschatten als echtes Haar.

## Was das Mesh braucht

- V wächst von der Wurzel zur Spitze (`tip_at_v_one`).
- Nur für `min_width_pixels` > 0: `ARRAY_TANGENT` mit der Strähnenrichtung in xyz (Modellraum, Wurzel zur Spitze) und `ARRAY_TEX_UV2` mit x = +1 an der Bandseite, die in Richtung `cross(Tangente, Normale)` liegt, -1 an der anderen. `strand_width` und `tip_width_scale` müssen die Breite im Mesh angeben (0,28 mm, Spitze 0,07).

## Kontrast: Variation je Strähne und gebackene Verdeckung

Nur mit Mittelwert-Helligkeit abgestimmt wirkt Haar wie ein gleichmäßiger Schleier (Bart im Cloud-Test: Hochpass-Streuung 0,045 gegen 0,101 bei Cycles, 99-Prozent-Wert 0,65 gegen 0,91, keine dunklen Lücken). Zwei Schalter, beide aus (0), bestehende Materialien bleiben gleich:

- `strand_variation`: jede Strähne bekommt eigene Helligkeit (Faktor 0,35 bis 1,65, Mittel 1) und leicht andere Kutikula-Neigung, aus `UV.x` (im Mesh je Strähne konstant, zufällig).
- `occlusion_strength` / `occlusion_power`: Verdeckung aus `COLOR.a` (1 = offen, 0 = tief im Haar). Sie dunkelt alle Strähnenlichter und das Umgebungslicht ab. Strähnen von 0,3 mm sind in einer Schattenkarte kleiner als ein Texel, deshalb wird die Verdeckung ins Mesh gebacken statt per Schattenkarte berechnet.

Was das Inhaltsskript schreiben muss: `COLOR.a = exp(-tau)` mit `tau = k * Summe der Strähnensegmente in den Zellen entlang eines Strahls`. Der Strahl startet am Vertex und läuft von der Haut weg (Hautnormale an der Wurzel, ersatzweise vom Kopfmittelpunkt weg), 8 Schritte von 3 mm; gezählt wird in einem Gitter mit 3 mm Zellen die Zahl der Segmente je Zelle; k so wählen, dass die äußersten Strähnen etwa 1 und die tiefsten etwa 0,1 bekommen (alter Mann: k = 0,03). `COLOR.rgb` bleibt die Strähnenfarbe (Ton). Mit `occlusion_strength` 0 wird `COLOR.a` ignoriert.

Test `--scene=volume` (4000 Strähnen in einem Block, Vorderseite offen, Rückseite verdeckt), Forward+:

| variation | occlusion | Mittel | Hochpass-Streuung | 99-Prozent |
|---|---|---|---|---|
| 0 | 0 | 0,556 | 0,078 | 0,687 |
| 0,8 | 0 | 0,565 | 0,158 | 0,956 |
| 0 | 1 | 0,258 | 0,190 | 0,651 |
| 0,8 | 1 | 0,262 | 0,210 | 0,831 |

Alter Mann (Cloud, Bartmaske unten, Cycles in Klammern), Verdeckung per Skript gebacken (Rezept oben), `strand_variation` 0,6, `occlusion_strength` 1, `occlusion_power` 1,5, `min_width_pixels` 0,7: Hochpass-Streuung 0,045 auf 0,059 (0,101), 99-Prozent-Wert 0,65 auf 0,71 (0,91), Mittelwert bei `hair_color` 0,75 zu hoch (0,40 gegen 0,33), also etwa 0,62 nehmen. Aus dem Schleier werden einzelne silberne Strähnen mit Tiefe. Ein Lauf mit noch mehr Glanz (`primary_strength` 2,5, `occlusion_power` 2) wurde nur dunkler (Mittel 0,23) und nicht kontrastreicher. Die verbleibende Lücke zu Cycles liegt am Mesh: bei einer Probe je Pixel mitteln sich viele verbreiterte, teiltransparente Bänder, und an Wange und Kiefer scheint Haut durch; dichtere oder breitere Strähnen dort helfen mehr als weitere Shaderwerte.

## Mehrfachstreuung im Haar: `multiple_scattering`

Helles Haar ist ein durchscheinendes Medium: was die Strähnen davor dem Licht wegnehmen, streuen sie auf die dahinter (Vorwärtsstreuung und Abpraller zwischen Nachbarn, das "multiple scattering" der Dual-Scattering-Haarmodelle). Die gebackene Verdeckung (`occlusion_*`) dunkelt dagegen jede Haarfarbe gleich ab, deshalb wirkte ein helles Haar innen wie dunkler, durchsichtiger Rauch. `multiple_scattering` (0 bis 1, Standard 0 = altes Bild) hebt die Verdeckung mit der Streu-Albedo des Haars an:

`Licht = Verdeckung ^ (1 - multiple_scattering * smoothstep(0,05; 0,6; Albedo))`, je Farbkanal, mit der Albedo nach Haarfarbe, Vertexfarbe, Wurzel und Variation.

- Dunkles Haar (Albedo unter 0,05, linear) bleibt unverändert, mittleres wird teilweise, helles (ab 0,6) bei 1 ganz auf das unverdeckte Licht angehoben. Der Faktor ist nie größer als 1: keine Strähne bekommt mehr Licht als eine unverdeckte, es kommt keine Energie hinzu (weißer Ofen: weißes Haar behält bei 1 genau 100 % des unverdeckten Wertes).
- Der Faktor gilt für alle Lappen und den weichen Körper, nicht nur für das Diffuse. Compat rechnet ihn aus der Leuchtdichte der Albedo (ein Exponent statt drei).
- Kosten: eine Verzweigung auf einem Uniform und im Fragment-Shader drei `pow` und drei `smoothstep` (rund 40 ALU-Befehle, einmal je Fragment, nicht je Licht); je Licht eine Multiplikation mehr. Aus (0) kostet es nichts. GPU-Zeit ist in der Cloud nicht messbar.

Test `tests/hair_strands --scene=scatter` (Block der Volume-Szene, Verdeckung an, Anteil des unverdeckten Lichts, der erhalten bleibt; hair_color als sRGB-Grau):

| Haarfarbe | `multiple_scattering` 0 | 0,5 | 1 |
|---|---|---|---|
| 0,05 (fast schwarz) | 0,480 | 0,480 | 0,480 |
| 0,20 | 0,467 | 0,467 | 0,467 |
| 0,40 | 0,463 | 0,469 | 0,475 |
| 0,62 | 0,466 | 0,526 | 0,618 |
| 0,85 | 0,583 | 0,734 | 1,000 |
| 1,00 (weiß) | 0,678 | 0,824 | 1,000 |

Forward+, Mobile und Compat stimmen auf wenige Prozent überein (Compat 0,45 statt 0,47 bei Wert 0 ist die bekannte Mischung in sRGB).

Alter Mann (Projektkopf b51a879a0a, Forward+, 700x880, Flächenlichter, linear; Kästen Bart x 267-467, y 640-733 und Haaransatz x 253-453, y 213-267; Cycles im selben Kasten Bart 0,329 mit Streuung 0,194, Haaransatz 0,528). Cycles nimmt die Vertexfarbe direkt als Haarfarbe (Mittel 0,565 linear), in der Engine entspricht das `hair_color` 1,0:

| `hair_color` | `multiple_scattering` | Bart (Mittel, Streuung) | Haaransatz |
|---|---|---|---|
| 1,0 | 0 | 0,146 / 0,142 | 0,302 |
| 1,0 | 0,5 | 0,197 / 0,161 | 0,302 |
| 1,0 | 0,8 | 0,292 / 0,189 | 0,302 |
| 1,0 | 1,0 | 0,473 / 0,303 | 0,302 |
| 0,8 | 0 | 0,117 / 0,106 | 0,299 |
| 0,8 | Verdeckung aus | 0,401 / 0,249 | 0,300 |

Mit 0,8 bei `hair_color` 1,0 trifft der Bart Mittel und Kontrast von Cycles (0,292 gegen 0,329, Streuung 0,189 gegen 0,194), ohne dass `hair_color` gehoben wird. Der Haaransatz (0,30 gegen 0,53) hängt nicht an der Verdeckung und bleibt: dort fehlen Strähnen (Mesh), nicht Streuung.

## Licht von der Rückseite: `diffuse_facing`

Der weiche Körper des Haars (`diffuse_strength`, `scatter`) kennt wie ein freier Zylinder keine Seite: jede Strähne bekommt von jeder Richtung etwa gleich viel Diffuslicht (Faktor 0,5 bis 1). In einer Haarmasse stimmt das nicht: Strähnen auf der dem Licht abgewandten Seite liegen hinter dem Haar und dem Kopf, und die richtungsfreie gebackene Verdeckung kann das nicht wissen. Folge im Test mit dem alten Mann (Dreiviertelansicht, Rücklicht und Schlüssellicht): Haar auf der Schattenseite 0,31 und 0,56 (Cycles 0,01), mit Diffusterm 0 nur 0,03 und 0,12; die Glanzlappen (auch TT) waren nicht schuld.

`diffuse_facing` (0 bis 1, Standard 0 = altes Aussehen) schneidet das Diffuslicht mit der Bandnormalen ab, wie bei einer Fläche: Faktor `clamp((dot(N, L) + 0,25) / 1,25, 0, 1)`, gemischt mit 1 nach dem Regler. N ist die Normale, die zum Betrachter zeigt (ein Band hat zwei Seiten, die Wicklung des Meshes ist egal). Die Normale muss ungefähr nach außen aus der Haarmasse zeigen; bei Haarkarten ist das die Kartennormale, bei freien Strähnen taugt der Regler nicht (dort 0 lassen).

`tests/hair_strands --scene=facing` (Block aus Bändern, grau 0,62, nur Diffuslicht, Licht von vorn, von der Seite und von hinten), Anteil an der Helligkeit bei Licht von vorn:

| `diffuse_facing` | von vorn | Seite (streifend) | von hinten |
|---|---|---|---|
| 0 | 0,520 | 1,00 | 1,00 |
| 0,5 | 0,465 | 0,67 | 0,55 |
| 1 | 0,414 | 0,25 | 0,00 |

Forward+, Mobile und Compatibility geben dieselben Werte (±0,5 %). Mit 1 sinkt das Licht von vorn um 20 % (die Normale steht selten genau zum Licht); wer die Helligkeit der Lichtseite halten will, hebt `diffuse_strength` entsprechend.

## Flächenlichter

Unter `AreaLight3D` läuft `light()` nur mit den `LIGHT_AREA_*`-Built-ins; das Haar nutzt sie (Lappen zum Lichtmittelpunkt, Intensität Strahldichte mal Raumwinkel, Längsbreite nach Lichtgröße verbreitert). Siehe `AREA_LIGHTS_CUSTOM_SHADERS.md`.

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
