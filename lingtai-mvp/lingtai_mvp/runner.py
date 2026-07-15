"""CLI runner for the safe loopback-only LingTaiWorkspace bridge."""
from __future__ import annotations

import argparse
import os
from typing import Sequence

from .bridge import BridgeError, WorkspaceBridge
from .http_bridge import make_server


def parser() -> argparse.ArgumentParser:
    result = argparse.ArgumentParser(description="Run the isolated LingTaiWorkspace GUI MVP")
    group = result.add_mutually_exclusive_group()
    group.add_argument("--demo", action="store_true", help="use the deterministic local fixture")
    group.add_argument("--real", action="store_true", help="launch the configured Telegram MCP over stdio")
    result.add_argument("--host", default="127.0.0.1", help="loopback host only (default: 127.0.0.1)")
    result.add_argument("--port", type=int, default=8765, help="HTTP port (default: 8765; 0 chooses an ephemeral port)")
    result.add_argument("--python", dest="python_executable", default=os.environ.get("LINGTAI_MVP_PYTHON", "python3"), help="real-mode Python executable")
    result.add_argument("--agent-dir", default=os.environ.get("LINGTAI_AGENT_DIR"), help="real-mode LINGTAI_AGENT_DIR")
    return result


def main(argv: Sequence[str] | None = None) -> int:
    args = parser().parse_args(argv)
    mode = "real" if args.real else "demo"
    if not args.demo and not args.real:
        mode = "demo"
    try:
        bridge = WorkspaceBridge(mode, python_executable=args.python_executable, agent_dir=args.agent_dir)
        server = make_server(bridge, args.host, args.port)
    except (BridgeError, ValueError) as exc:
        print(f"LingTai MVP could not start: {exc}")
        return 2
    address = server.server_address
    print(f"LingTaiWorkspace {mode} mode listening on http://127.0.0.1:{address[1]}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
        bridge.close()
    return 0
