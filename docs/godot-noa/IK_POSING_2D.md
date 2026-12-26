# 2D-Figuren mit IK posen (Modul `ik_posing_2d`)

Ziel: Eine 2D-Figur mit `Skeleton2D` und `Bone2D` bequem einrichten: Ziel setzen, ziehen, Keyframes machen. Das Gegenstück zu `IK_POSING.md` (3D).

Das Modul benutzt den vorhandenen IK-Stapel (`SkeletonModificationStack2D` mit `SkeletonModification2DTwoBoneIK` und `SkeletonModification2DFABRIK`), kein zweites System. Es ist nur im Editor vorhanden.

## Benutzen

1. Im Hierarchy-Dock den **Bone2D** wählen, der das Ziel erreichen soll (Spitze des Arms oder Beins), Rechtsklick, **Add IK Handle...**.
2. Löser wählen: *Two Bone* (Arm, Bein: der gewählte Knochen und sein Elternknochen) oder *FABRIK* (lange Kette, „Bones in chain“ legt die Länge fest). Bei Two Bone lässt sich die Knickrichtung umdrehen.
3. Es entsteht ein `Marker2D` als Ziel direkt unter der Szenenwurzel, an der Spitze des gewählten Knochens, und der IK-Stapel am `Skeleton2D` (ein vorhandener Stapel bekommt nur den neuen Eintrag und wird eingeschaltet). Das Ziel ist danach gewählt.
4. Das Ziel mit dem normalen Verschieben-Werkzeug im 2D-Fenster ziehen: Die Knochen folgen.
5. Keyframes: einen `AnimationPlayer` mit Animation öffnen, das `Skeleton2D` wählen, Rechtsklick:
   - **Key IK Targets** schreibt die Position aller Ziele als Keys. Der IK-Stapel bleibt aktiv und rechnet die Knochen zur Laufzeit.
   - **Bake IK Pose to Bone Keys** schreibt stattdessen die Drehung aller Knochen der IK-Ketten. Danach den Stapel ausschalten (*Enabled* aus), sonst zieht er die Knochen weiter zum Ziel.

## Grenzen

- Nur Two Bone und FABRIK. CCDIK, Look At und Jiggle gibt es weiter über den Inspector des IK-Stapels.
- Es gibt keine eigenen Griffe: Das Ziel ist ein normaler Knoten und wird mit den normalen Werkzeugen bewegt.
- Skeletons aus instanzierten Szenen brauchen „Editable Children“. Der Dialog weist darauf hin.
- Sprite-Editor und Polygon-Gewichte gehören zum Thread „2D auf Unity-Niveau bringen“.

## Dateien

`modules/ik_posing_2d/editor/ik_posing_2d_editor.{h,cpp}`.
