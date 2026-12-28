# Unity → Godot-Noa: Lückenanalyse

Ziel: Wer von Unity kommt, soll sich in Godot-Noa zurechtfinden. Grundlage ist
die Gliederung des öffentlichen Unity-Handbuchs (Konzepte und Verhalten, kein
Unity-Code, keine Unity-Assets, kein kopierter Doku-Text). Alles Neue wird als
eigenes, abschaltbares Modul gebaut (`module_<name>_enabled=no`), damit es aus
Exporten und Builds herausfallen kann und Upstream-Merges einfach bleiben.

Layout, Toolbar, Scene/Game-Tabs und Inspector gehören zum Thread
„Editor wie Unity aufbauen“, der Projekt-Import zu „Unity-Projekte im Fork
öffnen“. Hier geht es um **Features und APIs**.

Legende: ✅ vorhanden (anderer Name), 🟡 teilweise, ❌ fehlt.
Priorität: A = blockiert den Umstieg, B = spürbar, C = nice to have.

| Unity-Konzept | Godot heute | Status | Prio | Plan |
|---|---|---|---|---|
| GameObject + Components | Node + Skripte, Szenen | 🟡 Denkmodell anders | A | Doku-Mapping (siehe unten); `GetComponent`-artiger Helfer als Modul `unity_api` |
| Prefabs (Overrides, Variants, nested) | Vererbte/instanzierte Szenen | 🟡 Overrides ja, Variants über „Neue geerbte Szene“, UI anders | A | Prefab-Workflow im Editor (Thread Editor) + Doku |
| ScriptableObject | Resource | ✅ | – | Doku-Mapping |
| MonoBehaviour-Lifecycle (Awake/Start/Update/FixedUpdate/LateUpdate/OnEnable) | `_init/_ready/_process/_physics_process/_enter_tree`, kein LateUpdate | 🟡 | A | `process_priority`-Doku; LateUpdate-Äquivalent prüfen |
| Coroutines (`yield return`) | `await` | ✅ | – | Doku-Mapping |
| `Mathf` (SmoothDamp, Repeat, DeltaAngle, MoveTowardsAngle …) | `@GlobalScope`-Mathe, kein SmoothDamp | 🟡 | B | **erledigt**: Modul `unity_api`, Klasse `Mathf` |
| Tags & Layers (Tag-Liste, Layer-Manager) | Gruppen, Layer-Namen je Typ | 🟡 | B | Einheitlicher Tag/Layer-Editor in Project Settings |
| Animator (State Machine, Parameter, Transitions) | AnimationTree + StateMachine | 🟡 vorhanden, Bedienung anders | B | Editor-Ansicht angleichen |
| 2D-Rigging und IK (Bones, IK-Ziele ziehen) | `Skeleton2D`/`Bone2D` + IK-Stapel, nur per Inspector einzurichten | 🟡 | B | **Stufe 1 erledigt**: Modul `ik_posing_2d` (Add IK Handle, Key IK Targets), siehe `IK_POSING_2D.md`. Offen: Sprite-Editor und Gewichte (Thread 2D) |
| Animation Rigging (IK-Ziele ziehen, Constraints, Rig Builder) | `Skeleton3D` + IK-Modifier (4.6), Ziele per Hand als Nodes anlegen | 🟡 | B | **Stufe 1 erledigt**: Modul `ik_posing` (Add IK Handle, ziehbare Griffe, Key IK Handles), siehe `IK_POSING.md`. Offen: Humanoid-Einrichtung, 2D-Rigging/IK |
| Humanoid-Rig (Avatar, Auto-Konfiguration) | `BoneMap` + `SkeletonProfileHumanoid`, Auto-Mapping per Hand im Import | 🟡 | B | **Stufe 1 erledigt**: Modul `humanoid_setup` (Knopf „Set Up Humanoid“ im Import-Dialog), siehe `HUMANOID_SETUP.md` |
| Timeline | AnimationPlayer (keine Multi-Track-Timeline über Objekte) | ❌ | B | eigenes Modul `timeline` |
| Cinemachine | Camera2D/3D, keine Virtual Cameras | ✅ 3D | B | Modul `virtual_camera` (Priorität, Blends, Follow/LookAt, Shake); 2D folgt |
| UI Toolkit / uGUI (Canvas, RectTransform, Anchors) | Control-Nodes | ✅ | – | Doku-Mapping |
| Input System (Actions, Maps, Rebinding) | InputMap (Aktionen, aber keine Maps, Composites, Interaktionen, Control Schemes) | 🟡 | A | Modul `input_system`, siehe `INPUT.md`. **Altes System (`InputManager`) erledigt**; neues System in Stufen B bis E |
| Physics (Rigidbody, Collider, Layer-Matrix) | CharacterBody/RigidBody/Area, Layer-Bitmasken | 🟡 | B | Layer-Collision-Matrix im Editor |
| Particle System (Module-Inspector) | GPUParticles/CPUParticles | ✅ | – | |
| Post-Processing (Volume, Profile, Overrides) | `Environment` + `CompositorEffect` per Skript, kein Volume-System | ❌ | B | **Stufe 1 erledigt**: Modul `post_process` (Volume, Profile, Vignette, Farbsaum, Filmkorn), siehe `POSTPROCESSING.md`. Offen: eigene Effekte im visuellen Editor (Stufe 2), Partikel-Graph (Stufe 3) |
| Terrain | nur Community | ❌ | B | später |
| ProBuilder / Grayboxing | CSG-Nodes | 🟡 | C | |
| Package Manager | Asset Library, keine Versionsabhängigkeiten | ❌ | B | Manifest-Format + Fenster |
| Asset Store | Asset Library | 🟡 | C | |
| Addressables / AssetBundles | PCK/DLC-Pakete | 🟡 | C | |
| Console (Collapse, Clear on Play, Error Pause, Filter) | Output-Dock hat Collapse (aufeinanderfolgende), Typfilter, Clear-on-Play; fehlt: Error Pause | 🟡 | B | **Error Pause erledigt** (Projekt → Werkzeuge → Console: Toggle Error Pause); Ort/Aussehen gehört dem Editor-Thread |
| Profiler / Frame Debugger | Debugger-Profiler, kein Frame Debugger | 🟡 | C | |
| Project Auditor (findet Probleme vor dem Build) | nichts Vergleichbares | ❌ | B | **Stufe 1 erledigt**: Modul `project_checker` (Projekt → Tools → Project Checker, auch per Kommandozeile), siehe `PROJECT_CHECKER.md` |
| Build Profiles (Szenenliste, Plattform, Overrides) | Export-Presets | 🟡 | A | **Stufe 1 erledigt**: Dialog Projekt → Tools → Build Profiles (Szenenliste, Export-Presets), Export nimmt nur Szenen der Liste plus Abhängigkeiten und Hauptszene. Offen: Unity-Overrides je Profil, Abschnitt „ungenutzten Code weglassen“ (Export-Thread) |
| Editor-Skripting (`[MenuItem]`, CustomEditor, Gizmos, `[ExecuteInEditMode]`) | EditorPlugin, `@tool` | ✅ | – | Doku-Mapping |

## Prüfstatus gegen die Unity-Doku

Per Websuche bestätigt, dass die Seiten existieren (nur Titel, Inhalt aus der
Cloud nicht abrufbar, docs.unity3d.com ist dort nicht freigegeben):

- Build Profiles (Unity 6): „Manage scenes in a build“, „Build Profiles window reference“. In Unity 6 ersetzen Build Profiles das alte Build-Settings-Fenster, daher Name und Aufbau danach ausrichten.
- Prefabs: „Create variations of prefabs“, „Nest prefab instances in other prefabs“, „Overrides at multiple levels“ bestätigen Variants, Nesting und mehrstufige Overrides (Zeilen A/Prefab).

**Noch ungeprüft** (aus Kenntnis des Handbuchs): alle übrigen Zeilen, besonders Timeline, Cinemachine (ist ein Paket, nicht Kern), Package Manager, Tags & Layers.

## Reihenfolge

1. **Mathf-Helfer** (`unity_api`, erledigt in diesem PR): kleiner, sicherer Einstieg, zeigt das Modulmuster.
2. Doku-Mapping „Unity → Godot-Noa“ (Begriffe, Lifecycle-Tabelle, Code-Beispiele).
3. Build-Settings-Dialog (A), danach Prefab-Workflow (A).
4. Tags & Layers, Layer-Matrix, Console-Verbesserungen (B).
5. Timeline, Virtual Cameras, Package Manager (B, größere Module).

Prefab-Workflow Stufe 1 (Branch claude/unity-prefab-workflow): Tools-Menü „Prefab: Create Variant…“ (geerbte Szene), „Revert Instance Overrides“ und „Apply Instance Overrides…“ (Eigenschaften des Instanz-Roots und der Prefab-Kinder; hinzugefügte/gelöschte Nodes folgen).

Jede dieser Stufen wird ein eigener PR auf einem eigenen Branch.
