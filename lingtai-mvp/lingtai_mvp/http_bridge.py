"""Loopback-only HTTP bridge and static asset server."""
from __future__ import annotations

import json
import mimetypes
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import parse_qs, urlsplit

from .bridge import BridgeError, WorkspaceBridge

MAX_BODY = 64 * 1024
_STATIC_DIR = Path(__file__).with_name("static").resolve()


class BridgeHTTPServer(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, server_address: tuple[str, int], bridge: WorkspaceBridge) -> None:
        self.bridge = bridge
        super().__init__(server_address, BridgeRequestHandler)


class BridgeRequestHandler(BaseHTTPRequestHandler):
    server: BridgeHTTPServer
    protocol_version = "HTTP/1.1"

    def log_message(self, _format: str, *_args: Any) -> None:
        # Do not log request paths: local file paths can be present in POST data
        # and diagnostics should never become a credential/path log.
        return None

    def _send_json(self, status: int, payload: dict[str, Any]) -> None:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def _read_json(self) -> Any:
        raw_length = self.headers.get("Content-Length")
        if raw_length is None:
            raise BridgeError("Content-Length is required")
        try:
            length = int(raw_length)
        except ValueError as exc:
            raise BridgeError("Content-Length must be an integer") from exc
        if length < 0:
            raise BridgeError("Content-Length must not be negative")
        if length > MAX_BODY:
            raise _PayloadTooLarge
        try:
            body = self.rfile.read(length)
            value = json.loads(body.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            raise BridgeError("request body must be valid UTF-8 JSON") from exc
        if not isinstance(value, dict):
            raise BridgeError("request JSON must be an object")
        return value

    def do_GET(self) -> None:  # noqa: N802 - stdlib handler API
        route = urlsplit(self.path)
        try:
            if route.path == "/api/status":
                self._send_json(HTTPStatus.OK, self.server.bridge.status())
                return
            if route.path == "/api/workspace":
                self._send_json(HTTPStatus.OK, self.server.bridge.workspace())
                return
            if route.path == "/api/conversations":
                self._send_json(HTTPStatus.OK, {"conversations": self.server.bridge.conversations()})
                return
            if route.path == "/api/messages":
                query = parse_qs(route.query, keep_blank_values=False)
                values = query.get("chat_id", [])
                if len(values) != 1:
                    raise BridgeError("chat_id query parameter is required")
                self._send_json(HTTPStatus.OK, {"messages": self.server.bridge.messages(values[0])})
                return
            if route.path == "/":
                self._serve_static("index.html")
                return
            if route.path.startswith("/static/"):
                self._serve_static(route.path.removeprefix("/static/"))
                return
            self._send_json(HTTPStatus.NOT_FOUND, {"error": "not found"})
        except _PayloadTooLarge:
            self._send_json(HTTPStatus.REQUEST_ENTITY_TOO_LARGE, {"error": "request body exceeds 65536 bytes"})
        except BridgeError as exc:
            self._send_json(HTTPStatus.BAD_REQUEST, {"error": str(exc)})
        except Exception:
            self._send_json(HTTPStatus.BAD_GATEWAY, {"error": "bridge operation failed"})

    def do_POST(self) -> None:  # noqa: N802 - stdlib handler API
        route = urlsplit(self.path)
        try:
            payload = self._read_json()
            if route.path == "/api/send":
                self._send_json(HTTPStatus.OK, self.server.bridge.send(payload))
                return
            if route.path == "/api/task-card":
                self._send_json(HTTPStatus.OK, self.server.bridge.task_card(payload))
                return
            self._send_json(HTTPStatus.NOT_FOUND, {"error": "not found"})
        except _PayloadTooLarge:
            self._send_json(HTTPStatus.REQUEST_ENTITY_TOO_LARGE, {"error": "request body exceeds 65536 bytes"})
        except BridgeError as exc:
            self._send_json(HTTPStatus.BAD_REQUEST, {"error": str(exc)})
        except MCPResponseError as exc:
            self._send_json(HTTPStatus.BAD_GATEWAY, {"error": str(exc)})
        except Exception:
            self._send_json(HTTPStatus.BAD_GATEWAY, {"error": "bridge operation failed"})

    def _serve_static(self, relative: str) -> None:
        # Resolve then enforce containment; no path is ever written/deleted.
        candidate = (_STATIC_DIR / relative).resolve()
        if _STATIC_DIR not in candidate.parents or not candidate.is_file():
            self._send_json(HTTPStatus.NOT_FOUND, {"error": "asset not found"})
            return
        content = candidate.read_bytes()
        mime = mimetypes.guess_type(candidate.name)[0] or "application/octet-stream"
        self.send_response(HTTPStatus.OK)
        self.send_header("Content-Type", mime + ("; charset=utf-8" if mime.startswith(("text/", "application/javascript")) else ""))
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(content)


class _PayloadTooLarge(Exception):
    pass


# Kept as a named compatibility hook for callers that want to distinguish a
# future MCP-specific HTTP mapping; bridge errors are currently already safe.
MCPResponseError = BridgeError


def make_server(bridge: WorkspaceBridge, host: str = "127.0.0.1", port: int = 8765) -> BridgeHTTPServer:
    if host not in {"127.0.0.1", "localhost", "::1"}:
        raise ValueError("LingTai MVP only binds loopback hosts")
    if type(port) is not int or not 0 <= port <= 65535:
        raise ValueError("port must be between 0 and 65535")
    # Keep the default IPv4 loopback behavior predictable. localhost is resolved
    # by the OS and ::1 requires an IPv6 server class, so bind 127.0.0.1 here.
    return BridgeHTTPServer(("127.0.0.1", port), bridge)
