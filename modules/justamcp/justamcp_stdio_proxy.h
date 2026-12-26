/**************************************************************************/
/*  justamcp_stdio_proxy.h                                                   */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             BLAZIUM ENGINE                             */
/*                          https://blazium.app                           */
/**************************************************************************/

#pragma once

// `godot --headless --quiet --mcp-stdio-proxy [--mcp-port N]`: relays JSON-RPC lines between stdin/stdout
// and the MCP server of an editor that is already running (127.0.0.1 only, token in BLAZIUM_MCP_TOKEN).
class JustAMCPStdioProxy {
public:
	static bool is_requested();
	// Runs until stdin closes and returns the exit code.
	static int run();
};
