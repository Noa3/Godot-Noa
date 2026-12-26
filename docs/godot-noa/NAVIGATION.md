# Navigation und Pathfinding: Godot gegen Unity

Ziel: Wer von Unity kommt, soll Figuren ohne Skript-Gerüst zu einem Ziel laufen lassen können. Grundlage ist das
öffentliche Unity-Handbuch zu *AI Navigation* (Konzepte und Verhalten, kein Unity-Code, keine Assets). Die Tabellen
beruhen auf der Kenntnis des Handbuchs, nicht auf einem Abgleich mit einem laufenden Unity; bitte bei Zweifeln
nachprüfen.

## Vergleich

| Unity | Godot / Godot-Noa | Status |
|---|---|---|
| NavMesh Surface (Bake-Knopf, Geometrie sammeln, Agent-Typ) | `NavigationRegion3D` + `NavigationMesh`, Bake-Knopf in der Editor-Leiste, Quellgeometrie aus Kindern/Gruppe/Wurzel, Mesh oder Collider | ✅ vorhanden |
| NavMesh Agent (Ziel setzen, läuft los) | `NavigationAgent3D` liefert nur Pfad und Ausweichen, **bewegt nichts**; jedes Spiel braucht ein Skript | ❌ Hauptlücke, **jetzt `NavigationMover3D`** |
| Speed, Angular Speed, Acceleration, Stopping Distance, Auto Braking | im Skript selbst zu schreiben | ✅ mit `NavigationMover3D` |
| Remaining Distance, Is Stopped, ResetPath, Warp | im Skript selbst | ✅ mit `NavigationMover3D` |
| Obstacle Avoidance (Radius, Höhe, Priorität) | `NavigationAgent3D` (RVO, Layer/Mask, Priorität) | ✅ vorhanden |
| Area Mask und Area-Kosten | Navigation-Layer an Region und Agent, `enter_cost`/`travel_cost` je Region | ✅ jetzt Areas mit Kosten (`NavigationAreas`, `NavigationSurface3D.area`) und Kosten je Agent |
| NavMesh Obstacle mit Carving | `NavigationObstacle3D` (Ausweichen zur Laufzeit; Ausschneiden nur beim Backen) | ✅ jetzt `NavigationSurface3D.rebake_on_obstacle_change` (ganzes Mesh neu backen, im Thread) |
| NavMesh Link / Off-Mesh Link | `NavigationLink3D` | ✅ vorhanden |
| NavMesh Modifier (Area überschreiben, Kinder) | keine Entsprechung je Objekt | ❌ |
| Agent Types (mehrere Größen, eigene Meshes) | je Größe eine eigene Map und Region per Skript | ✅ jetzt `NavigationAgentTypes` + `NavigationSurface3D` |
| Navigation-Fenster mit Visualisierung | Debug-Menü „Navigation sichtbar“ | ✅ |

Reihenfolge der Arbeit: 1. `NavigationMover3D`, 2. `NavigationMover2D`, 3. Agent-Typen (3D), 4. Area-Namen mit
Kosten, 5. Carving zur Laufzeit (3, 4 und 5 sind umgesetzt).

## NavigationMover3D

Ein `NavigationAgent3D`, der seinen Eltern-Node selbst bewegt. Als Kind unter einen `CharacterBody3D` (oder
irgendeinen `Node3D`) hängen, `set_destination(position)` aufrufen, fertig. Der Name ist bewusst ein eigener; in der
Hilfe und in der Suche findet man ihn auch unter „NavMesh Agent“.

- `CharacterBody3D`: Bewegung mit `move_and_slide()`, Schwerkraft aus den Projekteinstellungen, bleibt am Boden.
- anderer `Node3D`: wird direkt entlang des Pfads bewegt, die Höhe des Pfads inklusive (wie ein Unity-Agent).
- `RigidBody3D`: wird nicht bewegt (Warnung); `get_current_velocity()` lesen und selbst anwenden.
- Ist kein Ziel aktiv, fasst die Node den Eltern-Node nicht an. Eigener Bewegungscode kann also weiter laufen.
- Alles von `NavigationAgent3D` bleibt: Ausweichen, Layer, Signale (`navigation_finished`, `target_reached`).
  `target_desired_distance` wird durch `stopping_distance` ersetzt (Mindestwert 0,05 m, damit das Ankommen sicher klappt).

`NavigationMover2D` ist das 2D-Gegenstück (`NavigationAgent2D`, Eltern: `CharacterBody2D` oder beliebiger `Node2D`, Einheiten
in Pixeln). Das Drehen ist dort standardmäßig aus; ist es an, schaut die +X-Achse in Laufrichtung (Sprite blickt nach rechts).
`speed` setzt zugleich das Limit des Ausweichens (`max_speed`), das deshalb im Inspector fehlt.

Beide Klassen gehören zum Modul `navigation_mover` und fliegt aus Spielen, die sie nicht benutzen (`can_disable_if_unused`).
Abschalten beim Bauen: `module_navigation_mover_enabled=no`.

## Agent-Typen (3D)

Unity kennt benannte Agent-Typen (Radius, Höhe, Stufenhöhe, Neigung), je Typ ein eigenes NavMesh. Godot-Noa:

- Projekteinstellungen `navigation/agent_types/type_1` bis `type_8` (`name`, `radius`, `height`, `max_climb`, `max_slope`).
  Der erste Platz bringt „Humanoid“ (0,5 m, 2 m, 0,75 m, 45°) mit; Plätze ohne Namen zählen nicht.
- `NavigationSurface3D` (erbt `NavigationRegion3D`, Bake-Knopf wie gewohnt) hat `agent_type`. Das Setzen schreibt die Größe in sein
  `NavigationMesh` (je Typ ein eigenes Mesh-Resource!) und legt die Region auf die Navigationskarte dieses Typs.
- `NavigationMover3D` hat ebenfalls `agent_type` und sucht seinen Pfad auf der Karte seines Typs.
- Ohne Typ ändert sich nichts: Region und Agent bleiben auf der Standardkarte. Bestehende Projekte laufen wie bisher.
- Die Karten je Typ und Welt entstehen beim ersten Gebrauch und werden beim Beenden freigegeben.
- Nicht dabei: ein eigenes Navigations-Fenster im Editor (die Typen stehen in den Projekteinstellungen), und 2D.

## Areas mit Kosten (3D)

- Eine Area ist eine Navigation-Layer-Nummer 1 bis 32. Der Name ist der Layer-Name aus den Projekteinstellungen
  (`layer_names/3d_navigation/layer_N`), die Kosten stehen in `navigation/areas/layer_N/cost` (Standard 1,0).
- `NavigationSurface3D.area` legt die Region auf genau diese Layer und gibt ihr diese Kosten (Unity: ein Polygon hat eine Area).
  `0` lässt Layer und Kosten der Region unverändert.
- `NavigationMover3D.set_area_cost(area, kosten)` überschreibt die Kosten nur für diesen Agenten (Unity: `SetAreaCost`),
  `reset_area_cost` nimmt es zurück. Dafür gibt es eine kleine Engine-Änderung: `NavigationPathQueryParameters3D` und
  `NavigationAgent3D` haben `set_layer_travel_cost(layer, kosten)`; die Suche nimmt für Regionen auf dieser Layer die Kosten
  des Agenten statt der Regionskosten (die niedrigste passende Layer gewinnt, nur die Reise-, nicht die Eintrittskosten).
  Die Änderung berührt vier Upstream-Dateien (Pfadsuche, Query-Parameter, Agent, Doku) und kann bei Godot-Updates Merge-Arbeit machen.
- Eine Area gilt für einen Agenten nur, wenn sie in seinen `navigation_layers` ist. Der `NavigationMover3D` läuft standardmäßig auf
  allen Layern (wie Unitys „Everything“-Maske); normale `NavigationAgent3D` behalten Layer 1.
- Sperren geht wie bisher über die Maske: Area aus den `navigation_layers` nehmen (Unity: Not Walkable).

## Carving zur Laufzeit (3D)

`NavigationSurface3D.rebake_on_obstacle_change`: backt das Mesh neu (im Thread, höchstens alle `rebake_delay` Sekunden), sobald sich ein
`NavigationObstacle3D` mit `affect_navigation_mesh` bewegt, seine Form ändert oder in die Szene kommt oder sie verlässt. Das ist ehrlich
eine Neuberechnung des **ganzen** Meshes, kein kachelweises Update wie bei Unity: gut für kleine und mittlere Level und Hindernisse,
die sich selten ändern (Türen, Kisten), schlecht für viele ständig bewegte. Die Hindernisse müssen im Parse-Bereich der Region liegen
(Standard: Kinder der Surface), und das Mesh sollte aus Kollisionsformen oder Skript-Geometrie gebacken werden, weil das Parsen sichtbarer
Meshes zur Laufzeit langsam ist. `request_rebake()` stößt ein Backen von Hand an.

## Abbildung Unity-Komponente → Godot-Node (für den Projekt-Import)

Unity-Klassen-IDs: NavMeshAgent 195, NavMeshObstacle 208, OffMeshLink 191. Die Feldnamen stammen aus der
Erinnerung an die serialisierten Felder (`m_…`) und sind **nicht an einem echten Projekt geprüft**.

| Unity | Godot-Noa | Hinweis |
|---|---|---|
| NavMeshAgent (195) | `NavigationMover3D` unter dem Objekt, in 2D-Szenen `NavigationMover2D` | Einheiten: Unity-Meter, 2D in Pixeln, Umrechnung nach der Pixel-pro-Einheit des Spiels |
| `m_Speed` | `speed` | |
| `m_AngularSpeed` | `angular_speed` | beide in Grad pro Sekunde |
| `m_Acceleration` | `acceleration` | |
| `m_StoppingDistance` | `stopping_distance` | |
| `m_AutoBraking` | `auto_braking` | |
| `m_Radius`, `m_Height` | `radius`, `height` | |
| `m_AvoidancePriority` (0 = wichtigste, 50 Standard) | `avoidance_priority` (höher = wichtiger) | `1 - Wert / 99` |
| `m_ObstacleAvoidanceType` 0 | `avoidance_enabled = false` | sonst `true` |
| `m_WalkableMask` | `navigation_layers` | Area-Index → Layer-Bit; Kosten je Area in `navigation/areas/layer_N/cost` |
| `m_AgentTypeID` | `agent_type` (Name aus den Projekteinstellungen) | Unity-Typen als Einträge in `navigation/agent_types` anlegen |
| `m_BaseOffset` | `path_height_offset` | Vorzeichen prüfen |
| NavMeshObstacle (208) | `NavigationObstacle3D` | Radius bzw. Größe; „Carve“ → `affect_navigation_mesh` und `carve_navigation_mesh`, dazu `rebake_on_obstacle_change` an der Surface |
| OffMeshLink (191) | `NavigationLink3D` | Start/Ende, `bidirectional` |
| NavMeshSurface (Skript des Pakets) | `NavigationSurface3D` | **gebackene Daten werden nicht übernommen**, im Editor neu backen |
| NavMeshLink, NavMeshModifier (Skripte) | `NavigationLink3D` / keine Entsprechung | |

## Was das für bestehende Unity-Projekte heißt

- Die **Komponenten** (Agent, Obstacle, Link) und ihre Einstellungen kommen mit; die Figuren laufen nach dem Import
  also wieder, sobald ein Ziel gesetzt wird.
- **C#-Skripte werden vom Import nicht übersetzt**, aber sie müssen auch nicht in GDScript umgeschrieben werden: der
  .NET-Build des Forks führt C# aus, und die Klassen dieses Moduls stehen dort wie alle Engine-Klassen zur Verfügung
  (Godots C#-API nennt Methoden in PascalCase, also `SetDestination(ziel)` auf einem `NavigationMover3D`).
  Ein Unity-Skript bleibt damit in C#, nur seine Engine-Aufrufe (`agent.SetDestination(...)`, `transform`,
  `Input`, ...) müssen auf Godot-Typen angepasst werden. In GDScript ist es eine Zeile:
  `$NavigationMover3D.set_destination(ziel)`. Ungeprüft: ob die Bindings für Klassen aus Modulen im Fork-Build bereits
  erzeugt werden (Godots Glue-Generator macht das normalerweise selbst); das bitte beim ersten C#-Test am PC ansehen.
- Das **gebackene NavMesh** (NavMeshData) wird nicht gelesen. Die Region wird aus der importierten Geometrie neu gebacken.
- Pakete-Komponenten (Surface, Modifier, Link) sind Skripte des AI-Navigation-Pakets. Der Import erkennt sie nur am
  Skriptnamen, solange die Skript-GUIDs des Pakets nicht aus einem echten Projekt belegt sind.
