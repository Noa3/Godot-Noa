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
| Area Mask und Area-Kosten | Navigation-Layer an Region und Agent, `enter_cost`/`travel_cost` je Region | 🟡 Kosten je Region statt je Area-Typ, keine Namen im Editor |
| NavMesh Obstacle mit Carving | `NavigationObstacle3D` (Ausweichen zur Laufzeit; Ausschneiden nur beim Backen) | 🟡 Carving zur Laufzeit fehlt |
| NavMesh Link / Off-Mesh Link | `NavigationLink3D` | ✅ vorhanden |
| NavMesh Modifier (Area überschreiben, Kinder) | keine Entsprechung je Objekt | ❌ |
| Agent Types (mehrere Größen, eigene Meshes) | je Größe eine eigene Map und Region per Skript; keine Editor-Verwaltung | 🟡 Lücke zwei |
| Navigation-Fenster mit Visualisierung | Debug-Menü „Navigation sichtbar“ | ✅ |

Reihenfolge der Arbeit: 1. `NavigationMover3D` (dieser PR), 2. 2D-Gegenstück, 3. Agent-Typen im Editor und Area-Namen mit
Kosten, 4. Carving zur Laufzeit.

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

Die Klasse gehört zum Modul `navigation_mover` und fliegt aus Spielen, die sie nicht benutzen (`can_disable_if_unused`).
Abschalten beim Bauen: `module_navigation_mover_enabled=no`.

## Abbildung Unity-Komponente → Godot-Node (für den Projekt-Import)

Unity-Klassen-IDs: NavMeshAgent 195, NavMeshObstacle 208, OffMeshLink 191. Die Feldnamen stammen aus der
Erinnerung an die serialisierten Felder (`m_…`) und sind **nicht an einem echten Projekt geprüft**.

| Unity | Godot-Noa | Hinweis |
|---|---|---|
| NavMeshAgent (195) | `NavigationMover3D` unter dem Objekt | |
| `m_Speed` | `speed` | |
| `m_AngularSpeed` | `angular_speed` | beide in Grad pro Sekunde |
| `m_Acceleration` | `acceleration` | |
| `m_StoppingDistance` | `stopping_distance` | |
| `m_AutoBraking` | `auto_braking` | |
| `m_Radius`, `m_Height` | `radius`, `height` | |
| `m_AvoidancePriority` (0 = wichtigste, 50 Standard) | `avoidance_priority` (höher = wichtiger) | `1 - Wert / 99` |
| `m_ObstacleAvoidanceType` 0 | `avoidance_enabled = false` | sonst `true` |
| `m_WalkableMask` | `navigation_layers` | Area-Index → Layer-Bit |
| `m_BaseOffset` | `path_height_offset` | Vorzeichen prüfen |
| NavMeshObstacle (208) | `NavigationObstacle3D` | Radius bzw. Größe; „Carve“ → `affect_navigation_mesh` |
| OffMeshLink (191) | `NavigationLink3D` | Start/Ende, `bidirectional` |
| NavMeshSurface (Skript des Pakets) | `NavigationRegion3D` | **gebackene Daten werden nicht übernommen**, im Editor neu backen |
| NavMeshLink, NavMeshModifier (Skripte) | `NavigationLink3D` / keine Entsprechung | |

## Was das für bestehende Unity-Projekte heißt

- Die **Komponenten** (Agent, Obstacle, Link) und ihre Einstellungen kommen mit; die Figuren laufen nach dem Import
  also wieder, sobald ein Ziel gesetzt wird.
- **C#-Skripte werden nicht übersetzt.** Ein Skript, das `agent.SetDestination(...)` aufruft, läuft nach dem Import
  nicht; der Aufruf muss in GDScript neu geschrieben werden. Er ist dort eine Zeile: `$NavigationMover3D.set_destination(ziel)`.
- Das **gebackene NavMesh** (NavMeshData) wird nicht gelesen. Die Region wird aus der importierten Geometrie neu gebacken.
- Pakete-Komponenten (Surface, Modifier, Link) sind Skripte des AI-Navigation-Pakets. Der Import erkennt sie nur am
  Skriptnamen, solange die Skript-GUIDs des Pakets nicht aus einem echten Projekt belegt sind.
