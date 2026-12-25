# BBMesh (Budget Based Mesh) – Prototyp

Cluster-LOD in `modules/bb_mesh`. **Standardmaessig aus und nicht kompiliert.**
Aktivieren: `scons module_bb_mesh_enabled=yes`.

- `BBMeshData.build_from_mesh(mesh, surface)`: baut eine Cluster-Hierarchie (meshoptimizer: Meshlets, Gruppierung, Vereinfachung mit gesperrtem Rand). Speicherbar also Resource.
- `BBMeshInstance` (Node, erbt MeshInstance3D): waehlt zur Laufzeit je Kamera die Cluster. Entweder per Pixelschwelle (`error_threshold_px`) oder per Dreiecksbudget (`triangle_budget` > 0; Binaersuche ueber die Schwelle).
- Quelle der Technique: oeffentliche Papers/Talks und meshoptimizer (MIT). Kein Unreal-Code, kein Code aus Godotite uebernommen.

Bekannte Grenzen: Auswahl auf der CPU, Indexpuffer wird bei geaenderter Auswahl neu gebaut (kein GPU-driven Rendering); nur statische Dreiecks-Meshes; Vertices an UV-/Normalnaehten bleiben also Rand gesperrt; Skalierung der Node wird nicht beachtet (Fehler/Distanz kuerzen sich bei uniformer Skalierung heraus). Raytracing: nutzt nicht die Cluster, sondern soll eine vereinfachte Mesh-Version je Mesh bekommen (Absprache mit Thread NVIDIA-Raytracing, Ansatzpunkt mesh_storage).
