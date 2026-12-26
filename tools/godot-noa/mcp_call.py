#!/usr/bin/env python3
"""Small command line client for the editor's MCP server (module justamcp).

Examples (the editor was started with --enable-mcp, see misc/noa/MCP_TESTING.md):

    export BLAZIUM_MCP_TOKEN=...                      # or --token-file /path/to/token
    mcp_call.py tools                                 # the six meta tools
    mcp_call.py search screenshot                     # find tools by word
    mcp_call.py call editor_state                     # run one tool
    mcp_call.py call node_add '{"parent_path": ".", "type": "Button", "node_name": "B"}' --write

--write lets the session change things (it starts read-only) and reads the editor state first,
because the server rejects a write before a read. Only talks to 127.0.0.1.
"""

import argparse
import base64
import shutil
import json
import os
import sys
import urllib.request


class Client:
    def __init__(self, port, token):
        self.url = "http://127.0.0.1:%d/mcp" % port
        self.token = token
        self.session = None
        self.counter = 0

    def rpc(self, method, params=None):
        self.counter += 1
        headers = {
            "Content-Type": "application/json",
            "Accept": "application/json, text/event-stream",
            "Authorization": "Bearer " + self.token,
        }
        if self.session:
            headers["MCP-Session-Id"] = self.session
        body = json.dumps({"jsonrpc": "2.0", "id": self.counter, "method": method, "params": params or {}}).encode()
        with urllib.request.urlopen(urllib.request.Request(self.url, body, headers), timeout=120) as r:
            self.session = r.headers.get("MCP-Session-Id") or self.session
            text = r.read().decode()
        if text.startswith("id:") or text.startswith("event:") or text.startswith("data:"):
            data = [line[5:].strip() for line in text.splitlines() if line.startswith("data:") and line[5:].strip()]
            text = data[-1] if data else ""
        return json.loads(text) if text.strip() else {}

    def start(self):
        self.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "mcp_call", "version": "1"}})
        try:
            self.rpc("notifications/initialized")
        except Exception:
            pass

    def tool(self, name, arguments=None):
        reply = self.rpc("tools/call", {"name": name, "arguments": arguments or {}})
        if "error" in reply:
            err = reply["error"]
            text = err.get("message", str(err))
            if err.get("data"):
                text += "\n" + json.dumps(err["data"])[:2000]
            return text
        content = reply.get("result", {}).get("content", [])
        return content[0].get("text", "") if content else json.dumps(reply.get("result", {}))

    def execute(self, tool_name, arguments=None):
        return self.tool("blazium_execute_tool", {"tool_name": tool_name, "arguments": arguments or {}})


def find_key(node, key):
    """Returns (container, key) of the first dictionary that holds `key`, searching nested data."""
    if isinstance(node, dict):
        if key in node:
            return node
        for v in node.values():
            r = find_key(v, key)
            if r is not None:
                return r
    elif isinstance(node, list):
        for v in node:
            r = find_key(v, key)
            if r is not None:
                return r
    return None


def save_image(text, out):
    """Writes the PNG of a screenshot answer (png_base64, or a temp file path) to `out` and returns the answer without the data."""
    try:
        data = json.loads(text)
    except ValueError:
        return text
    for key in ("png_base64", "base64", "image_base64"):
        holder = find_key(data, key)
        if holder is not None and isinstance(holder[key], str) and len(holder[key]) > 100:
            with open(out, "wb") as f:
                f.write(base64.b64decode(holder[key]))
            del holder[key]
            holder["saved_to"] = out
            return json.dumps(data)
    holder = find_key(data, "path")
    if holder is not None and str(holder["path"]).endswith(".png") and os.path.exists(holder["path"]):
        shutil.copyfile(holder["path"], out)
        holder["saved_to"] = out
        return json.dumps(data)
    return text


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--port", type=int, default=6506)
    p.add_argument("--token-file")
    p.add_argument("--write", action="store_true", help="allow changes (the session starts read-only)")
    p.add_argument("--out", metavar="FILE", help="save a screenshot in the answer to FILE (PNG) instead of printing its base64 data")
    p.add_argument("command", choices=["tools", "search", "call"])
    p.add_argument("name", nargs="?")
    p.add_argument("arguments", nargs="?", default="{}")
    a = p.parse_args()

    token = os.environ.get("BLAZIUM_MCP_TOKEN", "")
    if a.token_file:
        token = open(a.token_file).read().strip()
    if not token:
        sys.exit("No token: set BLAZIUM_MCP_TOKEN or pass --token-file.")

    c = Client(a.port, token)
    c.start()
    if a.command == "tools":
        print(json.dumps([t["name"] for t in c.rpc("tools/list")["result"]["tools"]]))
    elif a.command == "search":
        found = json.loads(c.tool("blazium_search_tools", {"query": a.name or ""}))
        print(json.dumps([t["name"] for t in found.get("result", [])]))
    else:
        if not a.name:
            sys.exit("call needs a tool name")
        if a.write:
            c.execute("session_set_access", {"mode": "write"})
            c.execute("editor_state")  # a read, required before the first write
        text = c.execute(a.name, json.loads(a.arguments))
        if a.out:
            text = save_image(text, a.out)
        print(text)


if __name__ == "__main__":
    main()
