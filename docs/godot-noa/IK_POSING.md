# Figuren im Editor mit IK posen (Modul `ik_posing`)

Ziel: Eine Figur im 3D-Editor wie in Unitys Animation Rigging bedienen. Man zieht Hand oder Fuß an einem Griff, die Knochen folgen, und aus dieser Pose werden Keyframes.

Das Modul baut auf den vorhandenen Dingen auf (`Skeleton3D`, `TwoBoneIK3D`, `FABRIK3D`, `CCDIK3D`, `JacobianIK3D`, `AnimationPlayer`). Es bringt kein zweites IK-System mit und ist nur im Editor vorhanden: Exportierte Spiele enthalten nichts davon (`config.py` baut es nur für den Editor).

## Benutzen

1. Das `Skeleton3D` der Figur im Hierarchy-Dock wählen, Rechtsklick, **Add IK Handle...**.
2. Den Knochen anklicken, der das Ziel erreichen soll (Hand, Fuß), den Löser wählen und **Create**.
   - *Two Bone* (Standard, für Arme und Beine): Kette aus dem gewählten Knochen, seinem Elternknochen und dem Großelternknochen (Hand, Unterarm, Oberarm). Dazu ein Pol-Ziel, das zeigt, wohin Ellbogen oder Knie zeigen.
   - *FABRIK*, *CCD*, *Jacobian*: lange Ketten (Schwanz, Tentakel, Wirbelsäule). „Bones in chain“ legt die Länge fest.
3. Es entstehen ein IK-Knoten unter dem Skeleton und ein `Marker3D` als Ziel (bei Two Bone ein zweiter als Pol) direkt unter der Szenenwurzel. Der neue IK-Knoten ist danach gewählt.
4. Im 3D-Fenster erscheinen am gewählten IK-Knoten Griffe für Ziel und Pol, verbunden mit dem Knochen. Den Griff ziehen: Er bewegt sich auf der Ebene, die zur Kamera zeigt. Rückgängig ist ein Schritt pro Zug. Die Marker lassen sich auch mit den normalen Werkzeugen verschieben, die Griffe folgen.
5. Keyframes: einen `AnimationPlayer` mit Animation öffnen, den IK-Knoten wählen, Rechtsklick:
   - **Key IK Handles** schreibt die Position von Ziel und Pol als Keys. Das ist der übliche Weg: Der IK-Knoten bleibt aktiv und rechnet die Knochen zur Laufzeit.
   - **Bake IK Pose to Bone Keys** schreibt stattdessen die Drehung aller Knochen der Kette als Keys. Danach den IK-Knoten auf *Active = aus* stellen, sonst zieht er die Knochen weiter zum Ziel.

## Grenzen

- Nur 3D. Humanoid-Einrichtung (Folge 2) und 2D (Folge 3) sind noch nicht gebaut.
- Griffe erscheinen am gewählten IK-Knoten, nicht schon, wenn nur das Skeleton gewählt ist.
- Die Hand-Drehung bestimmt der IK-Löser nicht, nur die Position.
- Skeletons in importierten Szenen brauchen „Editable Children“, damit die neuen Knoten gespeichert werden können. Der Dialog weist darauf hin.

## Dateien

`modules/ik_posing/editor/ik_posing_editor.{h,cpp}`: Griffe (`IKHandleGizmoPlugin`), Hierarchy-Menü (`IKPosingContextMenu`) und Dialog samt Keys (`IKPosingEditorPlugin`).
