"""Current-version Telegram MCP stdio entry point without inbound polling.

The normal ``python -m lingtai.mcp_servers.telegram`` entry point calls
``TelegramManager.start()`` and therefore starts a Bot API ``getUpdates``
poller. A local GUI must not create a second poller for the resident bot token.
This MVP-only launcher reuses the installed kernel's manager, tool schema and
MCP stdio server, but deliberately does not start the manager lifecycle.
"""
from __future__ import annotations

import asyncio

from lingtai.mcp_servers.telegram.server import build_manager, build_server, stdio_server


async def serve_client_only() -> None:
    """Serve local Telegram tool calls while leaving inbound polling resident-owned."""
    manager, _working_dir = build_manager()
    server = build_server(manager)
    async with stdio_server() as (read_stream, write_stream):
        await server.run(
            read_stream,
            write_stream,
            server.create_initialization_options(),
        )


if __name__ == "__main__":
    asyncio.run(serve_client_only())
