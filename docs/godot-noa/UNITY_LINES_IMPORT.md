# Unity-Import: Splines, Trail Renderer, Line Renderer

Der Unity-Import (`modules/unity_import`) wandelt jetzt auch diese Komponenten um. Alles ist eigener Code nach den
öffentlich dokumentierten Einstellungen, kein Unity-Code.

| Unity | Godot-Noa | Hinweis |
| --- | --- | --- |
| `SplineContainer` (Paket Splines) | `Path3D` mit `Curve3D`, mit installiertem Spline Kit `SplinePath3D` | mehrere Splines im Container: ein Knoten „Spline n“ je Kurve |
| Knoten: Position, TangentIn/Out, Rotation | Punkt mit Ein-/Ausgangsgriff (Tangenten in Knotenraum, mit der Knotendrehung gedreht, Z gespiegelt) | die Verdrehung der Knoten (Twist) wird nicht übernommen |
| Tangentenmodus (AutoSmooth, Linear, Mirrored, Continuous, Broken) | `SplinePath3D.point_modes`: Smooth, Linear, Mirrored, Aligned, Free | ohne Spline Kit nur die Griffe; fehlt der Modus in der Datei, wird er aus den Griffen erschlossen |
| `m_Closed` | `Curve3D.closed` | |
| `TrailRenderer` | `Trail3D` (Engine) | Time = `lifetime`, Min Vertex Distance = `min_section_length`, Breite, Breitenkurve, Farbverlauf, Ausrichtung (View = Billboard, Transform Z = lokal), Textur-Modus Stretch/Tile, Emitting |
| `LineRenderer` | `RibbonLine3D` des Spline Kits (falls installiert), sonst ein einfaches Mesh | Positionen, Loop, Use World Space, Breite, Breitenkurve, Farbverlauf, Ecken- und Kappen-Eckpunkte, Ausrichtung, Textur-Modus |
| Material von Trail/Line | Textur und Farbe aus dem umgewandelten Material, additive Mischung wird erkannt | |

Mit dem Spline Kit berechnet der Modus „Smooth“ (AutoSmooth) die Griffe selbst neu, die von Unity gespeicherten Griffe dieser Knoten gelten also nur ohne das Kit genau. Die Kurve bleibt beim Bearbeiten glatt.

Nicht umgewandelt (steht im Importbericht): Knoten-Verdrehung, Autodestruct, Ecken/Kappen beim Trail, die Textur-Modi
Distribute/Repeat/Static beim Trail, Gradient im Farbraum Linear. `SplineExtrude`, `SplineAnimate` und andere Skripte
des Splines-Pakets bleiben wie jedes C#-Skript in den Metadaten `unity_components` (Felder) erhalten.

Das Spline Kit ist ein optionales Paket. Ohne es entsteht aus dem Line Renderer ein Mesh, das immer zur Kamera zeigt
(Ausrichtung „View“) oder flach in der Z-Ebene liegt (Ausrichtung „Transform Z“), ohne Ecken- und Kappen-Rundung.

**Nicht an einer echten Unity-Datei geprüft.** Die Feldnamen stammen aus der Dokumentation und dem bekannten Layout der
Textserialisierung; die Beispielszene in `tests/unity_lines_import` ist nach diesem Layout geschrieben. Bei einer
echten Szene mit Splines bitte Bericht und Ergebnis ansehen.

Test: `tests/unity_lines_import` (`make_sample.py`, `test.gd`, Anleitung im Kopf von `test.gd`).
