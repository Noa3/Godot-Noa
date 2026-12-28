# Physics Kit

2D-Effektoren und -Gelenke wie in Unity, gebaut auf der 2D-Physik von Godot. Optionales Paket für Godot-Noa, nur GDScript, läuft in jedem Build des Forks.

Godot hat in 2D nur Pin-, Groove- und Federgelenke und keine Effektoren. Dieses Paket füllt die Lücke mit denselben Namen und Einstellungen wie Unity, damit importierte Unity-Projekte und Unity-Gewohnheiten passen.

## Installieren

1. Paketmanager (Projekt > Werkzeuge > Paketmanager) > **Extensions...** > **Physics Kit** wählen und der Lizenz zustimmen. Das Paket landet in `res://addons/physics_kit`.
2. Die Knoten sind globale Klassen und funktionieren sofort. Wer das Plugin einschaltet (Projekt > Projekteinstellungen > Plugins), bekommt zusätzlich die Einstellung `physics_kit/pixels_per_meter` sichtbar eingetragen.

## Einheiten

Godot 2D rechnet in Pixeln, Unity in Metern. Kräfte, Geschwindigkeiten und Dichten werden in Unity-Einheiten angegeben und mit `physics_kit/pixels_per_meter` (Standard 100) umgerechnet. Rechnet das Spiel schon in Metern, den Wert auf 1 setzen. Winkel folgen Godots 2D-Richtung: 0 = nach rechts (+x), 90 = nach unten (+y) auf dem Bildschirm; ein Unity-Winkel `a` wird hier zu `-a`.

## Effektoren (Area2D)

Alle haben die Einstellungen `enabled` und `affected_layers` (0 = kein Filter) und wirken auf jeden `RigidBody2D`, der sich in ihrem `CollisionShape2D` befindet.

| Knoten | Wirkung |
| --- | --- |
| `AreaEffector2D` | Kraft in eine Richtung (`force_angle`, `force_magnitude`, `force_variation`), dazu `drag` und `angular_drag` |
| `PointEffector2D` | Stößt vom Mittelpunkt ab (positiv) oder zieht an (negativ), wie in Unity nach unserem Kenntnisstand (Unitys öffentliche Beschreibung nennt das Vorzeichen nicht, bei Bedarf in einer Unity-Testszene prüfen); `force_mode` konstant, 1/d oder 1/d², `distance_scale`, `drag` |
| `BuoyancyEffector2D` | Wasser: Auftrieb aus der eingetauchten Fläche der Körperformen (Rechteck, Kreis, Kapsel, konvexes Polygon) mal `density` und Schwerkraft, am Schwerpunkt der eingetauchten Fläche, damit sich Bretter aufrichten; `linear_drag`, `angular_drag`, Strömung (`flow_angle`, `flow_magnitude`, `flow_variation`), `surface_offset` unter der Oberkante |
| `SurfaceEffector2D` | Förderband (StaticBody2D): `speed` in m/s entlang der lokalen x-Achse, dreht mit dem Knoten |
| `PlatformEffector2D` | Einseitige Plattform (StaticBody2D): Körper kommen von unten durch und landen oben; `margin`, `one_way`. Der Oberflächenwinkel von Unity fehlt (Godot kennt nur eine Halbebene) |

## Gelenke

Godots eigene Gelenke bleiben, wie sie sind (Pin entspricht Unitys HingeJoint2D, Feder dem SpringJoint2D). Neu:

| Knoten | Wirkung |
| --- | --- |
| `DistanceJoint2D` | Fester Abstand zwischen zwei Körpern (starrer Stab): ein sehr leichter Stab, an beide Körper gepinnt. `distance` 0 = der Abstand beim Start |
| `FixedJoint2D` | Verschweißt zwei Körper (auch Drehung): zwei Pins mit Abstand `span` |
| `TargetJoint2D` | Zieht einen Punkt des Körpers per Feder zu `target` (Maus ziehen, Verfolger); `frequency`, `damping_ratio`, `max_force` |
| `FrictionJoint2D` | Trockene Reibung zwischen zwei Körpern oder gegen die Welt (`max_force`, `max_torque`) |

`DistanceJoint2D` und `FixedJoint2D` arbeiten mit leichten Hilfskörpern und sind deshalb auf einen guten Gelenklöser angewiesen: **Projekteinstellung `physics/2d/solver/stable_joints` einschalten** (siehe `docs/godot-noa/PHYSICS.md`). Nicht enthalten: Slider-, Wheel- und Relative-Gelenk.

Die Gelenke bauen ihre Teile beim Start auf; Körper und Pfade müssen dann schon stehen. Eigenschaften nach dem Start zu ändern baut nichts neu.

## Prüfen

```
godot --headless --fixed-fps 60 --path misc/noa/packages/physics_kit -s tests/run.gd
```

Das gibt `RESULT: PASS` aus. Die Prüfung stellt jeden Knoten in eine kleine Szene und misst das Ergebnis (zum Beispiel: 10 N auf 1 kg ergeben nach einer Sekunde 1000 px/s, ein leichter Körper schwimmt an der Oberfläche und ein schwerer sinkt, der Stab hält seine Länge auf 4 px).

## Herkunft

Eigene Arbeit, nach der veröffentlichten Beschreibung des Verhaltens in Unitys Handbuch. Kein Code und keine Dateien von Dritten.
