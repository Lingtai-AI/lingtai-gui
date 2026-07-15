"""Application bridge: bounded, validated workspace operations."""
from __future__ import annotations

import re
from pathlib import Path
from typing import Any

from .demo_fixture import fixture
from .mcp_client import MCPClient, MCPError


MAX_TEXT = 4096
MAX_FILE_PATH = 4096
_ALLOWED_MEDIA = {"document", "photo"}
_CHAT_ID_RE = re.compile(r"^-?[0-9]{1,20}$")


class BridgeError(ValueError):
    """Safe error suitable for an HTTP response."""


class DemoBackend:
    mode = "demo"

    def __init__(self) -> None:
        self.data = fixture()
        self.tools = ["telegram", "task_card"]

    def status(self) -> dict[str, Any]:
        return {
            "mode": "demo",
            "connection": "demo",
            "label": "Demo fixture",
            "tools": self.tools,
            "mcp": {"available": False, "note": "No external process is used in demo mode."},
        }

    def conversations(self) -> list[dict[str, Any]]:
        return self.data["conversations"]

    def messages(self, chat_id: int) -> list[dict[str, Any]]:
        return self.data["messages"].get(str(chat_id), [])

    def send(self, chat_id: int, text: str, media: dict[str, str] | None) -> dict[str, Any]:
        conversation = next((item for item in self.conversations() if item["chat_id"] == chat_id), None)
        if conversation is None:
            raise BridgeError("demo conversation not found")
        item = {
            "id": f"demo-{chat_id}-{len(self.messages(chat_id)) + 1}",
            "sender": "You",
            "initials": "LY",
            "text": text,
            "time": "now",
            "direction": "outgoing",
        }
        if media:
            item["media"] = {"type": media["type"], "filename": Path(media["path"]).name}
            item["text"] = text or f"Attached {item['media']['filename']}"
        self.data["messages"].setdefault(str(chat_id), []).append(item)
        conversation["preview"] = item["text"]
        conversation["time"] = "now"
        conversation["unread"] = 0
        return {"status": "sent", "message_id": item["id"], "message": item}

    def task_card(self, _args: dict[str, Any] | None = None) -> dict[str, Any]:
        return {"status": "ok", "available": True, "card": self.data["task_card"], "source": "deterministic demo fixture"}

    def close(self) -> None:
        return None


class McpBackend:
    mode = "real"

    def __init__(self, python_executable: str, agent_dir: str | None) -> None:
        self.client = MCPClient(python_executable, agent_dir)
        self.tools: list[dict[str, Any]] = []
        self.start_error: str | None = None
        try:
            self.tools = self.client.start()
            # ``serve()`` can keep a stdio endpoint alive after eager manager
            # startup failed. Probe the local, non-network accounts action so
            # the UI distinguishes a healthy Telegram manager from a handshake
            # that merely reached a degraded server.
            if "telegram" not in self.tool_names:
                raise MCPError("Telegram MCP did not advertise the required telegram tool")
            probe = self.client.call_tool("telegram", {"action": "accounts"})
            if probe.get("error") or probe.get("status") == "error":
                raise MCPError(str(probe.get("error") or "Telegram MCP manager is unavailable"))
        except MCPError as exc:
            self.start_error = str(exc)
            self.client.stop()

    @property
    def tool_names(self) -> list[str]:
        return [str(tool.get("name")) for tool in self.tools if isinstance(tool, dict) and tool.get("name")]

    def status(self) -> dict[str, Any]:
        if self.start_error:
            return {
                "mode": "real",
                "connection": "offline",
                "label": "Telegram MCP unavailable",
                "tools": self.tool_names,
                "mcp": {"available": False, "error": self.start_error},
            }
        return {
            "mode": "real",
            "connection": "connected",
            "label": "Telegram MCP",
            "tools": self.tool_names,
            "mcp": {
                "available": True,
                "server": self.client.server_info,
                "protocol_version": self.client.protocol_version,
                "inbound_poller": "resident agent only; GUI launcher does not call manager.start()",
                "telegram_surface": "telegram",
                "task_card_surface": "task_card" if "task_card" in self.tool_names else "host-agent only (not advertised by standalone server)",
            },
        }

    def _ready(self) -> MCPClient:
        if self.start_error:
            raise BridgeError(self.start_error)
        if "telegram" not in self.tool_names:
            raise BridgeError("Telegram MCP did not advertise the required telegram tool")
        return self.client

    @staticmethod
    def _name_from_account(item: dict[str, Any]) -> str:
        sender = item.get("last_from") or {}
        if isinstance(sender, dict):
            return str(sender.get("first_name") or sender.get("username") or "Telegram chat")
        return "Telegram chat"

    def conversations(self) -> list[dict[str, Any]]:
        result = self._ready().call_tool("telegram", {"action": "check"})
        if result.get("error"):
            raise BridgeError(str(result["error"]))
        conversations = []
        for item in result.get("messages") or []:
            if not isinstance(item, dict):
                continue
            chat_id = item.get("chat_id")
            if type(chat_id) is not int:
                continue
            conversations.append({
                "chat_id": chat_id,
                "title": self._name_from_account(item),
                "handle": str(item.get("chat_type") or "private"),
                "avatar": "TG",
                "accent": "#2aabee",
                "online": True,
                "unread": int(item.get("unread") or 0),
                "preview": str(item.get("last_text") or "No recent message"),
                "time": str(item.get("last_date") or ""),
                "task": {"state": "running" if item.get("taskcard") else "ready", "label": "Task Card enabled" if item.get("taskcard") else "No active task", "progress": 0},
            })
        return conversations

    def messages(self, chat_id: int) -> list[dict[str, Any]]:
        result = self._ready().call_tool("telegram", {"action": "read", "chat_id": chat_id, "limit": 50})
        if result.get("error"):
            raise BridgeError(str(result["error"]))
        messages = []
        for item in reversed(result.get("messages") or []):
            if not isinstance(item, dict):
                continue
            sender = item.get("from") or {}
            outgoing = item.get("_direction") == "outgoing" or bool(item.get("to"))
            text = str(item.get("text") or "")
            media = item.get("media")
            if media and not text:
                text = f"[{media.get('type', 'media')}]"
            messages.append({
                "id": str(item.get("id") or ""),
                "sender": "You" if outgoing else str(sender.get("first_name") or sender.get("username") or "Telegram"),
                "initials": "LY" if outgoing else "TG",
                "text": text,
                "time": str(item.get("date") or item.get("relative_time") or ""),
                "direction": "outgoing" if outgoing else "incoming",
                "media": media,
            })
        return messages

    def send(self, chat_id: int, text: str, media: dict[str, str] | None) -> dict[str, Any]:
        args: dict[str, Any] = {"action": "send", "chat_id": chat_id}
        if text:
            args["text"] = text
        if media:
            args["media"] = media
        result = self._ready().call_tool("telegram", args)
        if result.get("error") or result.get("status") in {"error", "blocked"}:
            raise BridgeError(str(result.get("error") or result.get("warning") or "Telegram MCP rejected the send"))
        return result

    def task_card(self, args: dict[str, Any] | None = None) -> dict[str, Any]:
        # task_card is registered by the host agent's Telegram addon controller,
        # while the standalone Telegram stdio server advertises only telegram.
        if "task_card" not in self.tool_names:
            return {
                "status": "unavailable",
                "available": False,
                "message": "task_card is a host-agent surface; the standalone Telegram MCP advertises only telegram.",
                "source": "telegram/task_card/controller.py",
            }
        result = self._ready().call_tool("task_card", args or {"action": "inspect"})
        return result

    def close(self) -> None:
        self.client.stop()


class WorkspaceBridge:
    """Validated operations shared by HTTP handlers and in-memory tests."""

    def __init__(self, mode: str = "demo", *, python_executable: str = "python3", agent_dir: str | None = None) -> None:
        normalized = mode.strip().lower()
        if normalized not in {"demo", "real"}:
            raise BridgeError("mode must be demo or real")
        self.backend = DemoBackend() if normalized == "demo" else McpBackend(python_executable, agent_dir)

    def status(self) -> dict[str, Any]:
        return self.backend.status()

    def workspace(self) -> dict[str, Any]:
        conversations = self.backend.conversations()
        selected = conversations[0]["chat_id"] if conversations else None
        return {"conversations": conversations, "selected_chat_id": selected, "messages": self.backend.messages(selected) if selected is not None else [], "task_card": self.backend.task_card()}

    def conversations(self) -> list[dict[str, Any]]:
        return self.backend.conversations()

    def messages(self, chat_id: Any) -> list[dict[str, Any]]:
        return self.backend.messages(self._chat_id(chat_id))

    def send(self, payload: Any) -> dict[str, Any]:
        if not isinstance(payload, dict):
            raise BridgeError("request JSON must be an object")
        chat_id = self._chat_id(payload.get("chat_id"))
        text = payload.get("text", "")
        if not isinstance(text, str) or len(text) > MAX_TEXT:
            raise BridgeError(f"text must be a string no longer than {MAX_TEXT} characters")
        media = self._media(payload.get("media"))
        text = text.strip()
        if not text and media is None:
            raise BridgeError("text or media is required")
        return self.backend.send(chat_id, text, media)

    def task_card(self, payload: Any = None) -> dict[str, Any]:
        if payload is not None and not isinstance(payload, dict):
            raise BridgeError("task card request must be an object")
        return self.backend.task_card(payload)

    @staticmethod
    def _chat_id(value: Any) -> int:
        if type(value) is int:
            result = value
        elif isinstance(value, str) and _CHAT_ID_RE.fullmatch(value):
            result = int(value)
        else:
            raise BridgeError("chat_id must be an integer")
        if result == 0:
            raise BridgeError("chat_id must not be zero")
        return result

    @staticmethod
    def _media(value: Any) -> dict[str, str] | None:
        if value is None:
            return None
        if not isinstance(value, dict):
            raise BridgeError("media must be an object")
        media_type, path = value.get("type"), value.get("path")
        if media_type not in _ALLOWED_MEDIA:
            raise BridgeError("media.type must be document or photo")
        if not isinstance(path, str) or not path or len(path) > MAX_FILE_PATH:
            raise BridgeError(f"media.path must be a non-empty string no longer than {MAX_FILE_PATH} characters")
        if "\x00" in path or any(ord(char) < 32 for char in path):
            raise BridgeError("media.path contains a control character")
        if not Path(path).is_absolute():
            raise BridgeError("media.path must be an absolute path to an already-local file")
        return {"type": media_type, "path": path}

    def close(self) -> None:
        self.backend.close()
