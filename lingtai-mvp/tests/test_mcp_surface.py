from __future__ import annotations

import unittest
from pathlib import Path
from unittest.mock import patch

from lingtai_mvp.bridge import McpBackend
from lingtai_mvp.mcp_client import MCPClient, MCPError


class FakeClient:
    def __init__(self, _python: str, _agent: str | None) -> None:
        self.server_info = {"name": "fake-telegram"}
        self.protocol_version = "2025-11-25"
        self.calls: list[tuple[str, dict]] = []

    def start(self):
        return [{"name": "telegram", "inputSchema": {"required": ["action"]}}]

    def call_tool(self, name, arguments):
        self.calls.append((name, arguments))
        if arguments["action"] == "check":
            return {"status": "ok", "messages": []}
        return {"status": "sent", "message_id": "fake:1:2"}

    def stop(self):
        pass


class LaunchProbeClient(MCPClient):
    def __init__(self) -> None:
        super().__init__("python3")
        self.requests: list[tuple[str, dict]] = []
        self.notifications: list[tuple[str, dict]] = []

    def _read_stdout(self) -> None:
        pass

    def _drain_stderr(self) -> None:
        pass

    def request(self, method, params):
        self.requests.append((method, params))
        if method == "initialize":
            return {
                "protocolVersion": "2025-11-25",
                "serverInfo": {"name": "telegram-test"},
            }
        if method == "tools/list":
            return {"tools": [{"name": "telegram"}]}
        raise AssertionError(method)

    def notify(self, method, params):
        self.notifications.append((method, params))


class ToolResultClient(MCPClient):
    def __init__(self, result: dict) -> None:
        super().__init__("python3")
        self.result = result

    def request(self, method, params):
        self.asserted = (method, params)
        return self.result


class McpSurfaceTests(unittest.TestCase):
    def test_exact_telegram_call_and_honest_task_card_gap(self) -> None:
        with patch("lingtai_mvp.bridge.MCPClient", FakeClient):
            backend = McpBackend("python3", None)
            backend.send(123, "hello", None)
            self.assertIn(("telegram", {"action": "send", "chat_id": 123, "text": "hello"}), backend.client.calls)
            card = backend.task_card()
            self.assertEqual(card["status"], "unavailable")
            self.assertIn("host-agent", card["message"])
            backend.close()

    def test_start_uses_absolute_client_only_launcher_and_current_protocol(self) -> None:
        client = LaunchProbeClient()
        fake_process = object()
        with patch("lingtai_mvp.mcp_client.subprocess.Popen", return_value=fake_process) as popen:
            tools = client.start()
        argv = popen.call_args.args[0]
        self.assertEqual(argv[0], "python3")
        self.assertTrue(Path(argv[1]).is_absolute())
        self.assertEqual(Path(argv[1]).name, "client_only_server.py")
        initialize = client.requests[0]
        self.assertEqual(initialize[0], "initialize")
        self.assertEqual(initialize[1]["protocolVersion"], "2025-11-25")
        self.assertEqual(client.protocol_version, "2025-11-25")
        self.assertEqual(tools, [{"name": "telegram"}])
        self.assertEqual(client.notifications, [("notifications/initialized", {})])
        client.process = None

    def test_tool_is_error_is_redacted_and_raised(self) -> None:
        client = ToolResultClient({
            "isError": True,
            "content": [{"type": "text", "text": "bad token 123456789:abcdefghijklmnop"}],
        })
        with self.assertRaisesRegex(MCPError, r"\[redacted-token\]"):
            client.call_tool("telegram", {"action": "accounts"})

    def test_non_json_tool_text_is_not_fake_success(self) -> None:
        client = ToolResultClient({
            "content": [{"type": "text", "text": "plain diagnostic"}],
        })
        with self.assertRaisesRegex(MCPError, "non-JSON"):
            client.call_tool("telegram", {"action": "accounts"})


if __name__ == "__main__":
    unittest.main()
