from __future__ import annotations

import json
import threading
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from lingtai_mvp.bridge import BridgeError, WorkspaceBridge
from lingtai_mvp.http_bridge import make_server


class DemoBridgeTests(unittest.TestCase):
    def setUp(self) -> None:
        self.bridge = WorkspaceBridge("demo")

    def tearDown(self) -> None:
        self.bridge.close()

    def test_fixture_is_deterministic_and_send_updates_history(self) -> None:
        workspace = self.bridge.workspace()
        self.assertEqual(workspace["selected_chat_id"], 1001)
        self.assertEqual(len(workspace["messages"]), 3)
        result = self.bridge.send({"chat_id": 1001, "text": "A local reply"})
        self.assertEqual(result["status"], "sent")
        self.assertEqual(self.bridge.messages(1001)[-1]["text"], "A local reply")

    def test_document_entry_requires_absolute_path_but_does_not_read_or_delete(self) -> None:
        result = self.bridge.send({
            "chat_id": 1001,
            "text": "Report attached",
            "media": {"type": "document", "path": "/already/local/report.pdf"},
        })
        self.assertEqual(result["message"]["media"]["filename"], "report.pdf")
        with self.assertRaises(BridgeError):
            self.bridge.send({"chat_id": 1001, "media": {"type": "document", "path": "report.pdf"}})
        with self.assertRaisesRegex(BridgeError, "document or photo"):
            self.bridge.send({"chat_id": 1001, "media": {"type": "voice", "path": "/already/local/note.ogg"}})

    def test_input_bounds(self) -> None:
        with self.assertRaises(BridgeError):
            self.bridge.send({"chat_id": 1001, "text": "x" * 4097})
        self.assertEqual(self.bridge._chat_id("-100123"), -100123)
        with self.assertRaises(BridgeError):
            self.bridge.messages("not-a-chat")
        with self.assertRaises(BridgeError):
            self.bridge.send({"chat_id": 1001, "text": "x", "media": {"type": "document", "path": "/x\x00y"}})

    def test_loopback_guard(self) -> None:
        with self.assertRaises(ValueError):
            make_server(self.bridge, "0.0.0.0", 0)


class HTTPBridgeTests(unittest.TestCase):
    def setUp(self) -> None:
        self.bridge = WorkspaceBridge("demo")
        self.server = make_server(self.bridge, port=0)
        self.thread = threading.Thread(target=self.server.serve_forever)
        self.thread.start()
        self.base = f"http://127.0.0.1:{self.server.server_address[1]}"

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()
        self.thread.join(timeout=2)
        self.bridge.close()

    def get(self, path: str) -> dict:
        with urlopen(self.base + path, timeout=2) as response:
            return json.loads(response.read().decode("utf-8"))

    def test_status_workspace_and_send_routes(self) -> None:
        self.assertEqual(self.get("/api/status")["connection"], "demo")
        workspace = self.get("/api/workspace")
        self.assertEqual(workspace["selected_chat_id"], 1001)
        request = Request(
            self.base + "/api/send",
            data=json.dumps({"chat_id": 1001, "text": "HTTP hello"}).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urlopen(request, timeout=2) as response:
            self.assertEqual(json.loads(response.read())["status"], "sent")

    def test_bounded_request_body(self) -> None:
        request = Request(
            self.base + "/api/send",
            data=b"{}",
            headers={"Content-Type": "application/json", "Content-Length": str(64 * 1024 + 1)},
            method="POST",
        )
        with self.assertRaises(HTTPError) as caught:
            urlopen(request, timeout=2)
        self.assertEqual(caught.exception.code, 413)
        caught.exception.close()


if __name__ == "__main__":
    unittest.main()
