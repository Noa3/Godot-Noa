# Git im Editor (Paket Git Support)

Version control is an optional package, `misc/noa/packages/git_support` (see `misc/noa/packages/README.md`). The package's own README (`addons/git_support/README.md`) is the user documentation. This page records the decisions.

## Decisions

- **The installed git, not libgit2.** The official godot-git-plugin (MIT, libgit2) ships platform binaries, has no Git LFS and no sign-in through the user's credential helper or SSH agent. Calling `git` gives every host (GitHub, GitLab, GitGud, Codeberg, Gitea, Bitbucket, own servers), signing, hooks and LFS exactly as configured. The price: git must be installed.
- **Nothing blocks the editor.** `git status` and every operation run on a worker thread (`WorkerThreadPool`); one job at a time, results come back as signals. The pipes of `OS.execute_with_pipe` never block, they are polled (this also allows Cancel and a time limit).
- **Marks in the project window** use the engine hook `FileSystemDock.set_path_marks(source, marks)`. Without the hook the Git dock still works.
- **A resource and its `.import` / `.uid` file are one entry**: shown once, committed, reverted and ignored together. A change only in the companion of an already known file counts as a change, not as a new file.
- **Secrets**: before each commit the chosen files are scanned (file names and the first 256 KB of text files); the developer decides.
- **Passwords**: never stored or asked for. `GIT_TERMINAL_PROMPT=0` while the plugin is on, SSH with `BatchMode` unless the user set an SSH command.
- **Providers** differ only in web addresses (repository, commit, branch, new pull request, "new repository" page): `git_providers.gd`; own hosts via the editor setting `git_support/self_hosted_hosts`.
- **Teams**: after a fetch, files changed on the server are marked (↓), files changed on both sides are flagged (↕) with a warning line; Git LFS locks can be set and are shown (L).
- **Package list and lock file** of the package manager are normal project files (`res://packages.json`), committed; the template does not touch the `# godot-noa packages begin/end` block that the package manager writes into `.gitignore`.

## Checks

```bash
godot --headless --path misc/noa/packages/git_support -s tests/run.gd
```

Runs against the installed git (temporary repositories, a local bare repository as "server").

## Not done yet

Scene merge in the editor, clone from the editor, stash, cherry-pick, submodule details, provider APIs (creating a repository from the editor, listing pull requests).
