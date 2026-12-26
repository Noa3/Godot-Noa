# Soft Body Kit

Weiches Gewebe für Figuren und gummiartige Gegenstände: Bauch, Oberarm, Oberschenkel, Wange, Muskeln oder was immer man auf dem Netz anmalt, dazu Wackelpudding, Kissen, Reifen und Bälle. Optionales Paket für Godot-Noa, nur GDScript und ein kleiner Shader, kein fremder Code, keine fremden Inhalte.

Das Paket hat **drei Stufen**. Man nimmt die billigste, die gut genug aussieht.

| Stufe | Knoten | Kosten | Wofür |
| --- | --- | --- | --- |
| Einfach | `SoftJiggle3D` | sehr gering | Wackelknochen für Ohren, Zöpfe, Bauchfalte, Wangen: ein `SpringBoneSimulator3D` mit sinnvollen Werten aus den Gewebearten |
| Genau | `SoftBodyRig3D` + `SoftRegion3D` | je Region ein Gitter mit höchstens 80 bis 600 Punkten | Weiche Bereiche **auf dem Netz der Figur**: ein kleiner Käfig aus Tetraedern hält das Volumen, gibt Kollisionskörpern nach und folgt dem Skelett |
| Freie Objekte | `SoftObject3D` | ein `SoftBody3D` von Jolt | Gelee, Kissen, Reifen, Ball |

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Soft Body Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/soft_body_kit`.
2. **Projekt > Projekteinstellungen > Plugins > Soft Body Kit** einschalten. Das gibt das **Mal-Werkzeug** im 3D-Editor und die Einstellungen unter *Noa > Soft Body*. Die Knoten laufen auch ohne Plugin, nur das Malen geht dann nicht.
3. Nur für `SoftObject3D`: **Physik-Engine** auf **Jolt Physics** stellen.

Demo: `res://addons/soft_body_kit/demo/soft_demo.tscn` (eine schlichte Schaufensterpuppe mit Hemd und Hose und zwei weichen Regionen (Bauch, Oberarme), eine Hand aus `SoftCollider3D`, die mit **P** zudrückt, vier Gegenstände (Gelee-Kugel, Kissen, fester Würfel, Ball); Tasten 1 bis 4 Qualität, Tab wechselt zwischen Figur und Gegenständen, R lässt die Gegenstände fallen, C schaltet Körperformen, Leertaste lässt die Figur schwanken, Maus dreht und zoomt).

## Weiche Regionen auf einer Figur

1. Einen `SoftBodyRig3D` in die Szene stellen. `mesh_instance` zeigt auf das `MeshInstance3D` der Figur (Haut), `skeleton` auf das `Skeleton3D`. `character_height` ist die Körpergröße in Metern (steuert die Zellgröße).
2. Unter den Rig ein oder mehrere `SoftRegion3D` hängen. Je Region: **`tissue`** (Gewebeart) wählen.
3. Region im Editor wählen, im 3D-Fenster **Paint Soft Region** einschalten und auf dem Netz **in der Ruhepose (T-Pose)** malen: Modus *Add* / *Erase* / *Smooth*, Radius, Stärke, *Fill*, *Clear*. Die Farbe zeigt die Weichheit (Rot = weich). Rückgängig funktioniert. Die Maske liegt als Ressource in der Region (`mask`) und gehört zu genau diesem Netz.
4. Fertig. Im Spiel baut der Rig je Region ein Gitter, ersetzt das Netz der Figur durch eine Kopie mit zwei zusätzlichen Vertex-Daten und verschiebt die Eckpunkte im Vertex-Shader. Beim Beenden bekommt die Figur ihr ursprüngliches Netz und Material zurück.

Stellen mit Weichheit unter 6 % gelten als fest (am Knochen verankert). Weiter weg vom Knochen wird es weicher, wenn man dort stärker malt.

### Gewebearten (`tissue`)

| Art | Gefühl |
| --- | --- |
| `FAT_SOFT` | weich, schwingt langsam (ca. 2,6 Hz), setzt sich in rund einer Sekunde |
| `FAT_FIRM` | fester, ca. 4 Hz |
| `MUSCLE` | straff, schnell, wenig Ausschlag |
| `SKIN_TIGHT` | fast nur Haut: kleiner Ausschlag |
| `JELLY` | wackelt lange (ca. 1,8 Hz) |
| `RUBBER` | federnd, kommt schnell zurück |
| `CUSTOM` | nur die Regler der Region zählen |

Feinabstimmung je Region: `wobble_speed` (Frequenz), `settling` (Dämpfung), `firmness` (Steifigkeit), `reach` (wie weit es ausschlägt), `gravity_effect` (wie stark die Schwerkraft zieht; sie wirkt nur **relativ zur Ruhepose**, der Körper hängt also nicht dauerhaft durch), `strength` (Gesamtstärke), `cell_scale`, `depth_layers` (Gitter auch unter die Haut), `contact_size` (wie dick Kollisionspunkte sind), `priority`.

### Körper und Kollision

`SoftCollider3D` (Kugel, Kapsel oder Ebene, optional an einen Knochen gehängt) drückt das Gewebe ein. `SoftColliders3D` neben das Skelett gestellt baut Kapseln und Kugeln für die üblichen Humanoid-Knochen. Mit `use_scene_colliders` nimmt der Rig alle Formen der Gruppe `noa_soft_colliders` in der Nähe. Normale Physikkörper werden nicht automatisch erfasst: dafür gibt es `SoftRegion3D.add_impulse(weltpunkt, geschwindigkeitsaenderung, radius)` (etwa für Treffer oder Sprünge).

### Material

`material_mode` des Rigs:
- `CONVERT` (Standard): ein `StandardMaterial3D` wird in ein gleich aussehendes Shader-Material umgebaut (Albedo, Metall, Rauheit, Normal-Map, Emission, AO, UV-Skalierung, Cull, Alpha). Andere Einstellungen werden **nicht** übernommen.
- `SOFT_SKIN`: ein einfacher mitgelieferter Shader (Farbe, Textur).
- `KEEP`: das eigene Material bleibt; dann den Shader um `#include "res://addons/soft_body_kit/shaders/soft_displace.gdshaderinc"` erweitern und `soft_displace(VERTEX, NORMAL, CUSTOM0, CUSTOM1)` am Ende der `vertex()`-Funktion aufrufen. Für ein bestehendes `StandardMaterial3D` hilft im Editor „In ShaderMaterial umwandeln“.

## Wackelknochen: SoftJiggle3D

`SoftJiggle3D` neben das `Skeleton3D`, `skeleton` setzen, in `bones` die Knochennamen eintragen (der Knochen schwingt an seinem Ende, deshalb Knochen mit Kind nehmen oder `tail_length` setzen). Es entsteht ein `SpringBoneSimulator3D` unter dem Skelett (Kind „SoftJiggleSimulator“). `tissue`, `wobble_speed`, `settling`, `gravity`, `tail_length`, `radius`. Der Knoten schläft, wenn die Figur weit weg ist (alle 0,25 s geprüft).

Gemessen (Cloud, 60 Bilder/s): Soll 2,6 / 4,2 / 7,5 / 1,8 Hz ergibt 2,65 / 4,09 / 6,0 / 1,72 Hz. Die Steifigkeit des `SpringBoneSimulator3D` ist pro Bild gerechnet; die Umrechnung des Pakets stimmt für **60 Bilder/s**, bei anderen Raten schwingt es schneller oder langsamer.

## Freie Objekte: SoftObject3D

Ein `SoftBody3D` mit eigenem Netz (Kugel, Quader, Torus; **der Torus faltet sich in Jolt zusammen** und taugt kaum als Reifen, Kugel und Quader gehen gut; Netze mit gemeinsamen Eckpunkten, sonst verliert Jolt den Druck). `substance`: `JELLY` (wackelt, hohe Dämpfung), `CUSHION` (nachgiebig, behält die Form), `TYRE` (fest, mit Luft), `BALL` (prall), `CUSTOM`. `size` ist die Form **ohne Luft**, `pressure_scale` bläht auf. `color` oder `surface_material`. Der Knoten wartet, bis das Netz fertig ist, bevor er in die Physik geht. `get_world_center()`, weil sich ein `SoftBody3D` im Spiel selbst auf den Weltursprung setzt (wie beim Cloth Kit).

## Kosten im Griff

- **Qualitätsstufen** (`SoftSettings.set_quality(...)`, im Spiel umschaltbar; Standard *Noa > Soft Body > Quality*): Low / Medium / High / Ultra mit Zellgröße 6 / 4,5 / 3,5 / 2,5 cm, 2 / 3 / 4 / 6 Teilschritten, höchstens 80 / 160 / 300 / 600 Punkten je Region. Wechsel baut Regionen und Objekte mit `quality = INHERIT` neu.
- **Schlafen**: der `SoftBodyManager` (entsteht von selbst) legt Rigs schlafen, die weiter weg sind als *Sleep Distance* (25 m), nicht im Bild oder über dem Budget *Max Active Regions* (8) liegen. Eine Region ohne Bewegung und ohne Kollisionskörper in der Nähe schläft von selbst, bis sie wieder gebraucht wird.
- **Threads**: je Region ein Task im `WorkerThreadPool` (*Use Worker Threads*, Standard an), die Bewegung kommt mit einem Bild Verzögerung. `SoftBodyRig3D.get_simulation_usec()` liefert die Rechenzeit.
- **Weiter weg weniger Arbeit**: der Manager stuft Rigs nach Abstand ab (unter 25 % der Schlaf-Entfernung volle Teilschritte, bis 50 % die Hälfte, darüber ein Viertel und nur jedes zweite Bild). `SoftBodyRig3D.set_detail_level(0..2)` setzt es von Hand.
- **Weniger Rechnung je Schritt**: nur die Gitterkanten entlang der Achsen (keine Diagonalen), und in jedem Teilschritt die Hälfte der Tetraeder (die andere Hälfte im nächsten, mit doppelter Steifigkeit). Das halbiert etwa die Zeit, die Bewegung bleibt gleich (Test). `SoftSolver.use_diagonal_edges` und `alternate_tets` schalten es zurück.
- **Stabil**: bei niedrigen Bildraten und Teleports (Figur springt weit) wird die Simulation auf die neue Pose gesetzt statt zu explodieren; der Ausschlag ist auf einige Zellen begrenzt.

Gemessen in der Cloud, **ohne Optimierung** (Debug-Build, daher pessimistisch), 320 Punkte, 4 Teilschritte: vorher 12,1 ms, jetzt 5,7 ms je Bild; 2 Teilschritte 2,9 ms (`tests/solver_bench.gd`). **Auf dem Zielgerät mit Release-Build nachmessen.**

## Grenzen

- Der Löser läuft in GDScript auf dem CPU, nicht auf der Grafikkarte. Für viele Figuren zählt das Budget.
- Pro Eckpunkt höchstens **zwei Regionen**; sich überlappende Regionen mischen ihre Verschiebung.
- Die Normalen folgen der Verformung als **Näherung für kleine Neigungen** (aus der Steigung der Verschiebung, im Shader). Bei großen Verformungen oder stark gebeugten Knochen stimmt die Beleuchtung nur ungefähr. Abschalten: Shader-Parameter `soft_normal_amount` auf 0.
- Keine Selbstkollision, keine Kollision mit anderen weichen Regionen. Körperteile der eigenen Figur über `SoftColliders3D`.
- Bei `CONVERT` werden nur die oben genannten Einstellungen des `StandardMaterial3D` übernommen.
- **Stoff auf weichem Gewebe** (Kleidung, die dem Bauch nachgibt) ist noch nicht verbunden: Das Cloth Kit sieht nur die Körperformen von `ClothColliders3D`, nicht die verformte Haut.
- Das Gitter wird beim Start gebaut (je Region einige Millisekunden). Die Bewegung wird nicht gespeichert.
- `SoftObject3D` braucht Jolt. Mit Godot Physics geht es nicht oder schlecht.
- Getestet: 86 Prüfungen ohne Fenster, Bilder mit Software-Vulkan (lavapipe) in drei Anordnungen von Skelett und Netz, Demo ohne Fehler. **Nicht gesehen:** das Bild auf einer echten Grafikkarte, andere Renderer (Compatibility/Mobile mit dem 3D-Atlas), Zeiten mit Optimierung.

## Prüfen

```bash
godot --headless --path misc/noa/packages/soft_body_kit --import       # einmal, damit die Klassen bekannt sind
godot --headless --path misc/noa/packages/soft_body_kit --fixed-fps 60 -s tests/run.gd
```

Die Ausgabe endet mit `RESULT: PASS (86 of 86 checks)`. `tests/demo_shot.gd` schreibt Bilder der Demo (braucht einen Renderer, z. B. lavapipe unter Xvfb).
