# Git Support

Versionsverwaltung im Editor. Optionales Paket für Godot-Noa, nur GDScript. Es ruft das **installierte `git`** auf (nicht libgit2 wie das offizielle godot-git-plugin). Dadurch funktionieren Anmeldung, SSH-Schlüssel, Commit-Signierung, Hooks und Git LFS genau so, wie du sie für git eingerichtet hast, und jeder Anbieter geht: GitHub, GitLab, **GitGud**, Codeberg, Gitea/Forgejo, Bitbucket, SourceHut, Azure DevOps oder ein eigener Server. Das Paket sieht und speichert nie ein Passwort.

## Installieren

1. Paketmanager > **Extensions...** > **Git Support** wählen. Das Paket landet in `res://addons/git_support`.
2. Einmal **Projekt > Projekteinstellungen > Plugins > Git Support** einschalten.
3. Git muss auf dem Rechner sein ([git-scm.com](https://git-scm.com)). Für große Dateien zusätzlich `git-lfs`.

Ist das Projekt noch kein Repository, bietet das Git-Dock **Git für dieses Projekt starten...** an: `git init`, eine `.gitignore` für Godot (der Ordner `.godot` bleibt draußen), eine `.gitattributes` (einheitliche Zeilenenden, `.scn`/`.res` als binär) und auf Wunsch Git LFS für Bilder, Audio und Modelle. Bestehende Dateien werden nie überschrieben.

## Im Projektfenster

Dateien und Ordner tragen Marken (Farbe des Namens, Punkt mit Buchstaben auf dem Symbol, Zeile im Tooltip):

| Marke | Bedeutung |
| --- | --- |
| **M** gold | geändert |
| **+** grün | neu |
| **R** blau | umbenannt |
| **!** rot | Konflikt |
| **↓** hellblau | auf dem Server geändert (Pull holt es) |
| **↕** orange | hier **und** auf dem Server geändert: erst Pull, sonst müssen die Stände zusammengeführt werden |
| **L** lila | mit Git LFS gesperrt (Tooltip nennt, von wem) |
| grau | von git ignoriert |

Ordner übernehmen die stärkste Marke ihrer Dateien und zählen sie im Tooltip. Eine Szene und ihre `.uid`, eine Textur und ihre `.import` gehören zusammen: sie erscheinen als eine Datei und werden zusammen committet. Der Status wird im Hintergrund gelesen (Arbeiter-Thread) und blockiert den Editor nie; er aktualisiert sich nach Speichern, beim Zurückkehren in den Editor und alle 30 Sekunden.

Rechtsklick auf Dateien oder Ordner: **Git: Commit...**, **Änderungen anzeigen**, **Änderungen zurücksetzen...**, **Verlauf**, **Datei sperren / entsperren (LFS)**, **Zu .gitignore hinzufügen**.

## Das Git-Dock

- Kopfzeile: Branch, Stand gegenüber dem Server (↑ eigene, ↓ neue Commits), Menü für den Anbieter (Repository, Branch, neuer Pull Request / Merge Request im Browser) und weitere Aktionen.
- **Änderungen:** Liste mit Häkchen (alles ist vorgewählt), Filter, Doppelklick zeigt die Unterschiede (Text farbig, Bilder Vorher/Nachher). Darunter Commit-Nachricht, **Commit**, **Commit und Push**, **Fetch**, **Pull**, **Push**. Ungewählte Dateien bleiben aus dem Commit.
- **Verlauf:** Commits mit Dateien und Unterschieden, Rechtsklick kopiert die ID oder öffnet den Commit beim Anbieter.
- **Branches...:** wechseln, neu, in den aktuellen mergen, löschen.
- **Mit einem Git-Anbieter verbinden...:** Knöpfe öffnen die Seite "neues Repository" von GitHub, GitLab, GitGud, Codeberg, Bitbucket, SourceHut; die Adresse fügst du ein.

## Sicherheit

- Vor jedem Commit werden die gewählten Dateien auf Schlüssel, Tokens und Passwörter geprüft (private Schlüssel, `.env`, `.pem`, Keystores, AWS-/GitHub-/GitLab-/Slack-/Google-/Anthropic-Schlüssel, `export_credentials.cfg` u. a.). Bei einem Fund fragt das Dock: **Trotzdem committen**, **Diese Dateien weglassen** oder abbrechen.
- Nachfragen vor allem, was Arbeit kostet: Änderungen zurücksetzen (neue Dateien kommen in den Papierkorb), Force-Push (nur `--force-with-lease`), Branch löschen (erst ohne Zwang, bei ungemergten Commits noch einmal), letzten gepushten Commit ändern, Merge/Rebase abbrechen.
- Pull holt standardmäßig nur "fast-forward". Haben beide Seiten Commits, fragt das Dock: Merge oder Rebase.
- Git darf nie auf eine Tastatureingabe warten: das Plugin setzt `GIT_TERMINAL_PROMPT=0` und lässt SSH ohne Rückfrage laufen (`BatchMode`). Meldet sich ein Anbieter nicht an, steht die Anleitung in der Statuszeile (Credential Helper, GitHub CLI, SSH-Agent). **Abbrechen** stoppt jeden laufenden git-Aufruf.

## Teams

Alle arbeiten auf demselben Repository beim gleichen Anbieter. Die Marken **↓** und **↕** zeigen nach einem Fetch, welche Dateien andere geändert haben, auch Szenen, bevor du sie anfasst. Szenen (`.tscn`) sind Text und lassen sich meist von git zusammenführen; bei Konflikten bietet das Dock "meine Version", "die andere Version" oder "als gelöst markieren". Wer Bilder, Modelle oder Szenen nicht gleichzeitig bearbeiten soll, sperrt sie mit **Datei sperren (LFS)**, wenn der Server das kann (GitHub, GitLab, GitGud, Gitea/Forgejo, Bitbucket). Zip oder Git-Klon: wer ein Projekt bekommt, öffnet es und alles Nötige steht in den committeten Dateien; der Ordner `.godot` wird beim ersten Öffnen neu erzeugt.

## Einstellungen (Editor-Einstellungen, Abschnitt `git_support`)

| Einstellung | Bedeutung |
| --- | --- |
| `executable` | Pfad zu git, wenn es nicht im PATH liegt |
| `show_ignored_files` | ignorierte Dateien grau markieren (Standard an) |
| `self_hosted_hosts` | eigene Server: Host-Name -> `github`, `gitlab`, `gitea`, `bitbucket`, damit Links stimmen |
| `refresh_seconds` | Abstand der automatischen Statusabfrage (Standard 30) |

## Grenzen (Stand 1.0)

- Szenen werden von git zeilenweise zusammengeführt; ein Szenen-Merge im Editor kommt später.
- Kein Klonen aus dem Editor (ein Projekt klonst du vorher mit `git clone` und öffnest es), kein Stash, kein Cherry-Pick.
- Datei-Sperren brauchen `git-lfs` und einen Server mit Sperr-Unterstützung.
- Der Status von Untermodulen (Submodule) wird als Ordner gezeigt, nicht im Detail.

## Prüfen

```bash
godot --headless --path misc/noa/packages/git_support -s tests/run.gd
```

Die Prüfungen laufen gegen das installierte git: Status-Lesen, Gruppen, Marken, Commit mit Auswahl, Branches, Merge, Push/Pull gegen ein lokales Server-Repository, Konflikt, Hinweis auf Änderungen anderer, Sperren-Auswertung, Anbieter-Adressen und Schlüsselsuche.
