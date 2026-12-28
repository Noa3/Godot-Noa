# Humanoid-Figur mit einem Klick einrichten (Modul `humanoid_setup`)

Ziel: Eine Menschenfigur so einrichten wie bei Unitys *Rig → Animation Type: Humanoid*. Danach lassen sich Animationen anderer Menschenfiguren auf sie übertragen.

Godot kann das schon (`BoneMap` mit `SkeletonProfileHumanoid`, Umbenennen und Rest-Pose-Korrektur beim Import). Der Weg dorthin war aber lang: BoneMap anlegen, Profil wählen, Auto-Mapping starten. Das Modul verkürzt ihn auf einen Knopf. Es ist nur im Editor vorhanden (Exporte enthalten nichts davon).

## Benutzen

1. Das 3D-Modell (glTF, FBX) doppelklicken, **Advanced Import Settings** öffnet sich.
2. Im Baum links das `Skeleton3D` wählen.
3. Oben im Inspector steht **Set Up Humanoid**. Ein Klick legt die BoneMap mit dem Humanoid-Profil an und rät die Knochen anhand ihrer Namen.
4. Darunter steht, wie viele der Profil-Knochen gefunden wurden und welche fehlen. Fehlende Knochen im Bone Map darunter von Hand zuordnen.
5. **Reimport**. Die Knochen heißen danach wie im Profil (`Hips`, `LeftUpperArm`, ...), Animationen anderer Humanoid-Modelle passen darauf.

Der Knopf erscheint nur auf der Skeleton-Seite der Import-Einstellungen. Eine bereits angelegte Bone Map wird durch eine neue ersetzt, der Revert-Pfeil am Property bringt den alten Stand zurück.

## Grenzen

- Das Raten benutzt die Namensliste des vorhandenen Auto-Mappings (`hip`, `pelvis`, `spine`, `upperarm` ...). Ungewöhnliche Namen müssen von Hand zugeordnet werden.
- Nur der Import-Dialog. Ein schon importiertes Modell richtet man dort neu ein.
- Weitere Schritte wie Unitys Avatar-Maske sind nicht gebaut.

## Dateien

`modules/humanoid_setup/editor/humanoid_setup_editor.{h,cpp}`. Dazu in `editor/scene/3d/bone_map_editor_plugin.{h,cpp}` eine kleine Funktion `BoneMapper::run_auto_mapping`, die das vorhandene Auto-Mapping ohne den Mapper-Dialog startet.
