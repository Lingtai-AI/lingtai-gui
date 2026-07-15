"""Minimal JSON-RPC MCP stdio client for the real-mode bridge.

The client deliberately implements only the MCP calls this MVP needs:
initialize/initialized, tools/list, and tools/call. It never invokes a shell and
never writes credentials to logs. The Telegram MCP remains the authority for
its tool schema and runtime errors.
"""
from __future__ import annotations

import json
import os
import queue
import re
import subprocess
import threading
import time
from pathlib import Path
from typing import Any


_TOKEN_RE = re.compile(r"\b\d{6,}:[A-Za-z0-9_-]{10,}\b")


class MCPError(RuntimeError):
    """An honest, user-facing MCP transport or protocol failure."""


def _redact(text: str) -> str:
    return _TOKEN_RE.sub("[redacted-token]", text)


class MCPClient:
    """Synchronous facade over one line-oriented MCP stdio subprocess."""

    def __init__(self, python_executable: str, agent_dir: str | None = None,
                 *, timeout_s: float = 15.0) -> None:
        if not isinstance(python_executable, str) or not python_executable.strip():
            raise MCPError("real mode requires a Python executable")
        self.python_executable = python_executable
        self.agent_dir = agent_dir
        self.timeout_s = max(1.0, min(float(timeout_s), 60.0))
        self.process: subprocess.Popen[bytes] | None = None
        self._responses: queue.Queue[dict[str, Any]] = queue.Queue()
        self._request_lock = threading.Lock()
        self._reader: threading.Thread | None = None
        self._stderr_reader: threading.Thread | None = None
        self._next_id = 0
        self.server_info: dict[str, Any] = {}
        self.protocol_version: str | None = None
        self.tools: list[dict[str, Any]] = []
        self.last_error: str | None = None

    def start(self) -> list[dict[str, Any]]:
        if self.process is not None:
            return self.tools
        cwd = None
        if self.agent_dir:
            path = Path(self.agent_dir).expanduser()
            if not path.is_dir():
                raise MCPError("configured LINGTAI_AGENT_DIR is not a directory")
            cwd = str(path)
        env = os.environ.copy()
        if self.agent_dir:
            env["LINGTAI_AGENT_DIR"] = str(Path(self.agent_dir).expanduser())
        env.setdefault("LINGTAI_MCP_NAME", "telegram")
        launcher = Path(__file__).with_name("client_only_server.py").resolve()
        if not launcher.is_file():
            raise MCPError("client-only Telegram MCP launcher is missing")
        try:
            self.process = subprocess.Popen(
                [self.python_executable, str(launcher)],
                cwd=cwd,
                env=env,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                shell=False,
                bufsize=0,
            )
        except (OSError, ValueError) as exc:
            raise MCPError(f"could not launch Telegram MCP: {type(exc).__name__}") from exc
        self._reader = threading.Thread(target=self._read_stdout, name="lingtai-mcp-reader", daemon=True)
        self._reader.start()
        # Drain stderr without retaining it. MCP diagnostics can contain paths or
        # configuration details; the browser gets only a bounded, redacted error.
        self._stderr_reader = threading.Thread(target=self._drain_stderr, name="lingtai-mcp-stderr", daemon=True)
        self._stderr_reader.start()
        try:
            initialized = self.request("initialize", {
                "protocolVersion": "2025-11-25",
                "capabilities": {},
                "clientInfo": {"name": "lingtai-workspace-mvp", "version": "0.1.0"},
            })
            protocol_version = initialized.get("protocolVersion")
            if not isinstance(protocol_version, str) or not protocol_version.strip():
                raise MCPError("Telegram MCP returned an invalid protocolVersion")
            self.protocol_version = protocol_version
            self.server_info = initialized.get("serverInfo") or {}
            self.notify("notifications/initialized", {})
            result = self.request("tools/list", {})
            self.tools = list(result.get("tools") or [])
            if not all(isinstance(tool, dict) and isinstance(tool.get("name"), str) for tool in self.tools):
                raise MCPError("Telegram MCP returned an invalid tools/list response")
            return self.tools
        except Exception:
            self.stop()
            raise

    def _read_stdout(self) -> None:
        process = self.process
        if process is None or process.stdout is None:
            return
        try:
            for raw in process.stdout:
                try:
                    item = json.loads(raw.decode("utf-8"))
                except (UnicodeDecodeError, json.JSONDecodeError):
                    continue
                if isinstance(item, dict):
                    self._responses.put(item)
        finally:
            self._responses.put({"_transport_eof": True})

    def _drain_stderr(self) -> None:
        process = self.process
        if process is None or process.stderr is None:
            return
        try:
            for _line in process.stderr:
                pass
        except OSError:
            pass

    def _write(self, payload: dict[str, Any]) -> None:
        process = self.process
        if process is None or process.stdin is None:
            raise MCPError("Telegram MCP is not running")
        try:
            process.stdin.write((json.dumps(payload, ensure_ascii=False) + "\n").encode("utf-8"))
            process.stdin.flush()
        except (BrokenPipeError, OSError) as exc:
            raise MCPError("Telegram MCP stdio pipe closed") from exc

    def notify(self, method: str, params: dict[str, Any]) -> None:
        with self._request_lock:
            self._write({"jsonrpc": "2.0", "method": method, "params": params})

    def request(self, method: str, params: dict[str, Any]) -> dict[str, Any]:
        with self._request_lock:
            self._next_id += 1
            request_id = self._next_id
            self._write({"jsonrpc": "2.0", "id": request_id, "method": method, "params": params})
            deadline = time.monotonic() + self.timeout_s
            while True:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    raise MCPError(f"MCP {method} request timed out")
                try:
                    item = self._responses.get(timeout=remaining)
                except queue.Empty as exc:
                    raise MCPError(f"MCP {method} request timed out") from exc
                if item.get("_transport_eof"):
                    raise MCPError("Telegram MCP exited before replying")
                if item.get("id") != request_id:
                    # Notifications and out-of-order responses are not needed by
                    # this serial client. Keep waiting for our correlated response.
                    continue
                if "error" in item:
                    error = item.get("error")
                    if isinstance(error, dict):
                        message = str(error.get("message") or "unknown MCP error")
                        code = error.get("code")
                    else:
                        message, code = "unknown MCP error", None
                    raise MCPError(_redact(f"MCP {method} failed" + (f" ({code})" if code is not None else "") + f": {message}"))
                result = item.get("result")
                if not isinstance(result, dict):
                    raise MCPError(f"MCP {method} returned an invalid result")
                return result

    def call_tool(self, name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        result = self.request("tools/call", {"name": name, "arguments": arguments})
        # MCP tool failures are returned as normal JSON-RPC results with
        # ``isError``. Never reinterpret those (or non-JSON prose) as success.
        content = result.get("content")
        if result.get("isError") is True:
            detail = "Telegram MCP tool call failed"
            if isinstance(content, list):
                for item in content:
                    if isinstance(item, dict) and item.get("type") == "text" and isinstance(item.get("text"), str):
                        detail = item["text"][:500]
                        break
            raise MCPError(_redact(detail))
        # The Telegram server returns one JSON text content item. Support the
        # structuredContent shape as a forward-compatible convenience too.
        structured = result.get("structuredContent")
        if isinstance(structured, dict):
            return structured
        if not isinstance(content, list):
            raise MCPError("MCP tools/call returned no content")
        for item in content:
            if isinstance(item, dict) and item.get("type") == "text":
                text = item.get("text")
                if isinstance(text, str):
                    try:
                        value = json.loads(text)
                    except json.JSONDecodeError as exc:
                        raise MCPError("MCP tools/call returned non-JSON text content") from exc
                    if isinstance(value, dict):
                        return value
        raise MCPError("MCP tools/call returned no JSON text content")

    def stop(self) -> None:
        process, self.process = self.process, None
        if process is None:
            return
        try:
            if process.stdin is not None:
                process.stdin.close()
        except OSError:
            pass
        try:
            process.terminate()
            process.wait(timeout=1.0)
        except (OSError, subprocess.TimeoutExpired):
            try:
                process.kill()
                process.wait(timeout=1.0)
            except (OSError, subprocess.TimeoutExpired):
                pass
