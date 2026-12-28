# SDF-Proxies: bewegte Objekte im Fernschatten

Die Fernschatten (siehe `BILDQUALITAET.md`, Baustein 1) lesen das statische SDFGI-Distanzfeld.
Bewegte Objekte (Figuren, Fahrzeuge) sind darin nicht enthalten, werfen also in der Ferne
keinen Schatten. Der Knoten **`SDFShadowProxy3D`** schließt diese Lücke: Er beschreibt das
Objekt durch eine einfache Form (Box, Kugel oder Kapsel), die der Shader zusammen mit dem
Feld auswertet.

Das ist Stufe 3a der Brücke zu BBLight. Stufe 3b (Mesh-Distanzfelder) ist ein eigener,
späterer Schritt.

## Benutzung

1. Einen `SDFShadowProxy3D` als Kind des bewegten Knotens anlegen.
2. `shape` wählen (Kapsel ist der Standard), `radius`/`height` oder `box_size` setzen.
3. Fertig. Der Knoten folgt seinem Elternknoten; Skalierung wird berücksichtigt (Rundformen
   nehmen den Mittelwert).

Ausschalten:

- pro Knoten: `enabled = false` oder Knoten unsichtbar machen,
- für das ganze Projekt: `rendering/lights_and_shadows/sdf_far_shadows/use_proxies = false`,
- im Build: ohne das Modul (`module_sdf_proxies_enabled=no`) gibt es weder Knoten noch Kosten.

Ohne Proxies ändert sich nichts gegenüber dem bisherigen Verhalten (der Puffer enthält dann
null Einträge, der Shader überspringt die Schleife).

## Technik

- `servers/rendering/sdf_proxy_registry.{h,cpp}`: Server-Singleton, bis zu 32 Proxies
  (`MAX_PROXIES`), Handle-API `create/update/free`. Das Modul schreibt hinein, der Renderer liest.
- `RenderForwardClustered::_update_sdf_proxy_buffer`: pro Bild, nur wenn Fernschatten aktiv sind.
  Bei mehr als 32 Proxies zählen die nächsten zur Kamera. Jede Form wird als inverse Affin-Matrix
  relativ zur Kamera hochgeladen (SSBO `set 1, binding 40`).
- `scene_forward_clustered_inc.glsl`: `sdf_proxy_distance()` liefert die **vorzeichenbehaftete
  Distanz in Metern** (negativ innen). `sdfgi_far_shadow()` nimmt pro Schritt das Minimum aus
  Feld und Proxies. Die Proxy-Distanz ist exakt, deshalb gibt es dafür keine Zwei-Proben-Regel.
- Selbstschatten: Proxies, denen der schattierte Punkt näher als 0,5 m + Pixelzelle ist, werden
  für diesen Pixel ausgeschlossen (Maske pro Pixel), sonst würde jedes Objekt auf sich selbst
  und den Boden unter sich Schatten werfen.

## Schnittstelle für BBLight (`scene_sdf`)

Wert in Metern im y_mult-skalierten Raum, bei Proxies vorzeichenbehaftet. Die Funktion
`sdf_proxy_distance(i, p)` ist die Grundlage; ein gemeinsames `scene_sdf(p)` kommt, sobald
BBLight es braucht (eigene Bindung im GI-Compute-Pass).

## Test

`tests/sdf_proxies` (Argumente `--proxy=on|off`, `--far=on|off`, `--shape=capsule|box|sphere`,
`--shadowmax`, `--cam=high`, `--move`, `--proxies=off`). Messung unter lavapipe (Kamera von oben,
Schattenpixel gegen Boden):

| Lauf | Schattenpixel an der Kapsel |
|---|---|
| ohne Proxy | 0 |
| mit Proxy | 1220 |
| Referenz (echte Schattenmap, 900 m) | 594 |
| mit Proxy, Einstellung `use_proxies` aus | gleiches Bild wie ohne Proxy |

Box und Kugel verhalten sich gleich (1515/926 bzw. 1194/684 gegen die Referenz). Bei `--move`
wandert der Schatten mit (30 Pixel bei 30 m Weg).

Der Proxy-Schatten ist ungefähr doppelt so breit wie die Referenz, weil die Weichheit der
Fernschatten (Standard 2°) und die einfache Form zusammenkommen; die Lage stimmt.

Nicht geprüft (nur am PC): echte GPU, Bildzeit, Mobile/Compatibility (nicht betroffen, nur
Forward+), VR.
