# blazium-cli commands and what covers them in GodotN

The Go program `blazium-cli` is not used. What was useful is done in C++ inside the editor or with the small scripts in `tools/godot-noa/`.

| blazium-cli | In GodotN |
|---|---|
| `mcp`, `proxy`, `acp` (stdio to HTTP bridge for agent clients) | `godot --headless --quiet --mcp-stdio-proxy [--mcp-port N]` with `BLAZIUM_MCP_TOKEN` set. Reads JSON-RPC lines on stdin, writes answers on stdout. Only talks to 127.0.0.1. |
| `remote status/list/exec/eval/config/logs/errors/debugger/snapshot` | MCP tools of the running editor (`editor_state`, `editor_get_output_log`, `editor_get_errors`, `debug_*`, ...). From a shell: `tools/godot-noa/mcp_call.py call <tool> [json]`. `eval` stays off (`allow_eval`). |
| `remote autowork` (run tests) | The editor's own `--aw-*` options (module autowork). |
| `skill install`, `skill mcp-setup` (writes config for ~20 agent clients) | Not built. The setup is one entry: command `godot`, args `--headless --quiet --mcp-stdio-proxy`, env `BLAZIUM_MCP_TOKEN`. |
| `doctor` | `mcp_effect_test.sh` checks that the MCP server works. A project check is `godotn --path <project> --check-project [--check-json]` (docs/godot-noa/AGENTS.md). |
| `install`, `editors`, `update`, `upgrade`, `starters`, `projects`, `open`, `run` (Hub) | Not needed: GodotN has its own project manager and the package manager. |
| `deploy` (Steam, itch) | Steam: build scripts after export (`docs/godot-noa/STEAM_EXPORT.md`). itch.io: Build Profiles > itch.io runs butler after a confirmation (`docs/godot-noa/ITCH_EXPORT.md`); butler is an extension catalog tool entry. |

## Using the stdio bridge

```sh
export BLAZIUM_MCP_TOKEN=<token of the running editor>   # or start the editor with --mcp-token-file
godot --headless --quiet --mcp-stdio-proxy --mcp-port 6506
```

The editor must run with `--enable-mcp`. A wrong token gives `unauthorized` as a JSON-RPC error. The bridge exits when stdin closes.
