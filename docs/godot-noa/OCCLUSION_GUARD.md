# Occlusion Culling: Lastwächter

Occlusion Culling (Verdeckungs-Culling) kommt von Godot. `OccluderInstance3D`-Knoten liefern Verdecker. Pro Bild werden damit Strahlen durch eine Tiefenkarte in niedriger Auflösung geschossen (Embree, Modul `raycast`), und jedes Objekt, das komplett hinter der Karte liegt, wird nicht gezeichnet.

Das kostet CPU, auch wenn nichts verdeckt wird. Wer die Einstellung ohne Nachdenken einschaltet (oder wer sie als Spieler in den Grafikoptionen einschaltet), bezahlt in offenen Szenen Zeit für nichts. Der Lastwächter misst das und schaltet Occlusion Culling selbst ab, solange es sich nicht lohnt.

## Wie der Lastwächter arbeitet

Pro Viewport mit Occlusion Culling, über Fenster von 30 Bildern:

1. **Kosten**: Zeit für Szene aktualisieren, Strahlen schießen und Mips bauen (gemessen pro Bild), plus 0,5 µs für jeden Test eines Objekts.
2. **Nutzen**: Anzahl der verdeckten Objekte mal 8 µs (`saved_cost_per_object_us`, grob die Kosten eines Draw Calls samt GPU-Arbeit).
3. **Pause**, wenn der Nutzen kleiner ist als die Kosten, oder wenn die Kosten über `max_cost_ms` liegen. Während der Pause kostet Occlusion Culling nichts, es wird nur mehr gezeichnet.
4. **Neuer Versuch** nach `retry_seconds` (5 s). Zeigt das Probefenster wieder keinen Nutzen, verdoppelt sich die Wartezeit (5, 10, 20, 40, 60 s als Obergrenze). Betritt der Spieler eine Gegend, in der viel verdeckt wird, schaltet sich Occlusion Culling beim nächsten Versuch wieder ein.

Die Pause kann nie ein sichtbares Objekt verschwinden lassen. Sie macht nur weniger Objekte unsichtbar.

Ohne Verdecker in der Szene (kein `OccluderInstance3D`, oder keiner mit Dreiecken) wird gar nichts gerechnet: keine Kamerastrahlen, kein Raycast, keine Mip-Kette. Vorher lief das alles jedes Bild weiter, auch mit leerer Szene.

## Einstellungen (Projekteinstellungen, Gruppe `rendering/occlusion_culling/guard/`)

| Einstellung | Standard | Bedeutung |
| --- | --- | --- |
| `enabled` | an | Lastwächter ein/aus. Aus = Verhalten wie in Godot. |
| `max_cost_ms` | 3,0 | Harte Obergrenze für die Kosten pro Bild. |
| `saved_cost_per_object_us` | 8,0 | Was ein verdecktes Objekt wert ist. Bei schweren Objekten (teure Shader, viele Dreiecke) höher setzen. |
| `retry_seconds` | 5,0 | Wartezeit nach einer Pause. |

Abfragen im Spiel: `RenderingServer.viewport_get_occlusion_culling_info(get_viewport().get_viewport_rid())` gibt `state` (`disabled`, `off`, `active`, `paused`, `no_occluders`), `pause_reason`, `pause_count`, `update_cost_us`, `estimated_saving_us`, `tested_objects` und `occluded_objects` zurück. Mit `--verbose` schreibt die Engine jede Pause in die Konsole.

## Messung (Cloud, 4 Kerne, lavapipe, 320x200, 2840 bis 3588 Würfel im Bild)

Testprojekt: `tests/occlusion_guard` (`--scenario=dense|partial|open|none`, `--guard=on|off`, siehe `main.gd`).

| Szene | Zustand | Kosten/Bild | Geschätzter Nutzen | Gezeichnet |
| --- | --- | --- | --- | --- |
| dicht (Wand verdeckt alles) | active | 1,16 ms | 22,7 ms | 0 von 2840 |
| teilweise (kleine Wand) | active | 1,16 ms | 2,9 ms | 2475, genauso viele wie mit Wächter aus |
| offen (Verdecker verdeckt nichts) | paused (`not_worth`) | 1,16 ms | 0 ms | 2840 |
| kein Verdecker | no_occluders | 0 | 0 | 2840 |

Bei der offenen Szene sank die Bildzeit von etwa 21,9 auf 18,9 ms (Software-Rendering, Zeiten nur grob). Im Test mit `retry_seconds=1` pausierte der Wächter viermal hintereinander mit 1, 2, 4 und 8 s Wartezeit.

## Durchsicht des vorhandenen Codes (`modules/raycast`, `servers/rendering/renderer_scene_occlusion_cull.*`)

- Die Tiefenkarte hat `occlusion_rays_per_thread` (512) mal Anzahl der Threads Pixel. Auf einem Rechner mit 32 Threads sind das 16384 Strahlen pro Bild, auf 4 Threads nur 2048. Wer viele Kerne hat, zahlt also mehr, und die Kosten pro Bild stiegen schon vorher mit der Kernzahl.
- Ohne Verdecker liefen Kamerastrahlen, Raycast, Sortierung und Mips trotzdem jedes Bild. Das ist jetzt übersprungen.
- Jede Änderung an einem Verdecker baut die ganze Embree-Szene neu (alle Geometrien werden neu angelegt). Viele bewegte Verdecker (Türen, Fahrzeuge) sind deshalb teuer. Das ist hier nicht geändert, der Wächter fängt es nur ab (Kosten pro Bild).
- Mit `jitter_projection` (Standard an) wiederholt sich das Bild alle 9 Frames, deshalb lässt sich bei stehender Kamera nichts überspringen, ohne 9 Karten zu speichern. Nicht gebaut, weil es nur für stehende Kameras hilft.
- Nur die erste Kamera zählt (steht auch so im Code, "For now just cull on the first camera").
- Der Wächter ist nur für die CPU-Kosten blind für GPU-Zeit: Ist das Spiel stark GPU-gebunden, sollte `saved_cost_per_object_us` höher stehen.

## Dateien

- `servers/rendering/renderer_scene_occlusion_cull.{h,cpp}`: `OcclusionCullGuard`
- `servers/rendering/renderer_scene_cull.cpp`: Zählung in `_scene_cull`, Aufruf in `render_camera`
- `modules/raycast/raycast_occlusion_cull.{h,cpp}`: Überspringen ohne Verdecker
- `tests/occlusion_guard`: Testprojekt
