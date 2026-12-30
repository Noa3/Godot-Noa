# MCP server and remote control: access rules

Applies to the editor (`module justamcp`, `module remote_control`). Exported games are not affected unless noted.

## remote_control listener address

- In the editor the remote_control HTTP listener always binds to loopback (`127.0.0.1`). A `blazium/remote_control/bind_address` in `project.godot` that is not a loopback address is ignored and a warning is printed, so a cloned project cannot open a network listener by itself.
- To listen on another address start the editor with `--remote-control-bind=<address>` (for example `--remote-control-bind=0.0.0.0`). The token is then the only protection (Host and Origin checks only run on loopback), so use a long random one (`--remote-control-token=...` or `BLAZIUM_REMOTE_CONTROL_TOKEN` together with `--enable-remote-control`).
- Related flags: `--enable-remote-control`, `--remote-control-port=<port>`, `--remote-control-token=<token>`.
- If the MCP server (justamcp) opened the shared HTTP listener first, remote_control reuses that socket. `get_status()` reports the address the socket is really bound to, and a warning names the difference when the configured address was another one.
- Exported games keep reading the address from the project settings (they also need `blazium/remote_control/allow_runtime`).

## Settings an MCP client cannot change

`set_project_setting` and `editor_set_settings` answer `denied:` for these keys, so an agent cannot widen its own rights. Set them yourself in `project.godot`, the Project Settings / Editor Settings window, or on the command line before the editor starts:

- `blazium/justamcp/allow_*` (`allow_eval`, `allow_quit`, `allow_run_project_script`, `allow_execute_tool_bypass`), `bridge_url_allow_hosts`
- `blazium/justamcp/bind_*`, `oauth_*`, `client_id`, `client_secret`, `*local_bearer*`, `streamable_http_*` (origin checks), `runtime_token`, `override_editor_settings`, `mcp_clients`, `session_starts_read_only`
- `blazium/justamcp/tools/remote_control_tools` and everything below it (enable flags of `remote_control_exec`, `remote_control_eval`, `remote_control_run_headless_script`)
- everything under `blazium/remote_control/`

All other settings stay writable through MCP. Other ways to edit settings (scripts the agent writes and runs, `run_project_script`, `remote_control_exec`) are separate, privileged paths with their own switches.

## remote_control_run_headless_script

Runs a script in a separate full engine process with the rights of the editor. It is code execution, not a sandbox (the source filter only catches mistakes). It is therefore treated like the eval tools: it needs `blazium/justamcp/allow_eval=true` and is switched off by default (`blazium/justamcp/tools/remote_control_tools/blazium_remote_control_run_headless_script`).

## Test setups

An MCP-driven test session that uses `remote_control_run_headless_script` must have, before the editor starts:

1. `blazium/justamcp/allow_eval=true` in `project.godot` (project setting; it is not an editor setting).
2. `blazium/justamcp/tools/remote_control_tools/blazium_remote_control_run_headless_script=true` in the editor settings (or in `project.godot` when the editor runs `--headless` or with `blazium/justamcp/override_editor_settings=true`).

A test that wrote security keys through MCP (`set_project_setting` / `editor_set_settings`) must write them to `project.godot` or the editor settings file before launching instead. A test that needs remote_control on a non-loopback address passes `--remote-control-bind=<address>`.
