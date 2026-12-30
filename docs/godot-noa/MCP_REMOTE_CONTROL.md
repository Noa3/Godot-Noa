# MCP server and remote control: access rules

Applies to the editor (`module justamcp`, `module remote_control`). Exported games are not affected unless noted.

## remote_control listener address

- In the editor the remote_control HTTP listener always binds to loopback (`127.0.0.1`). A `blazium/remote_control/bind_address` in `project.godot` that is not a loopback address is ignored and a warning is printed, so a cloned project cannot open a network listener by itself.
- To listen on another address start the editor with `--remote-control-bind=<address>` (for example `--remote-control-bind=0.0.0.0`). The token is then the only protection (Host and Origin checks only run on loopback), so use a long random one (`--remote-control-token=...` or `BLAZIUM_REMOTE_CONTROL_TOKEN` together with `--enable-remote-control`).
- Related flags: `--enable-remote-control`, `--remote-control-port=<port>`, `--remote-control-token=<token>`.
- If the MCP server (justamcp) opened the shared HTTP listener first, remote_control reuses that socket. `get_status()` reports the address the socket is really bound to, and a warning names the difference when the configured address was another one.
- Exported games keep reading the address from the project settings (they also need `blazium/remote_control/allow_runtime`).

## remote_control_run_headless_script

Runs a script in a separate full engine process with the rights of the editor. It is code execution, not a sandbox (the source filter only catches mistakes). It is therefore treated like the eval tools: it needs `blazium/justamcp/allow_eval=true` and is switched off by default (`blazium/justamcp/tools/remote_control_tools/blazium_remote_control_run_headless_script`).
