"""Small deterministic fixture used by demo mode and browser screenshots."""
from __future__ import annotations

from copy import deepcopy


_FIXTURE = {
    "conversations": [
        {
            "chat_id": 1001,
            "title": "Mira Chen",
            "handle": "@mira",
            "avatar": "MC",
            "accent": "#5b8def",
            "online": True,
            "unread": 2,
            "preview": "The handoff looks good — can you check the card?",
            "time": "09:42",
            "task": {"state": "running", "label": "Reviewing handoff", "progress": 68},
        },
        {
            "chat_id": 1002,
            "title": "Design crew",
            "handle": "4 members",
            "avatar": "DC",
            "accent": "#c56cf0",
            "online": False,
            "unread": 0,
            "preview": "Lena: v3 is ready for a quick look",
            "time": "Yesterday",
            "task": {"state": "ready", "label": "No active task", "progress": 0},
        },
        {
            "chat_id": 1003,
            "title": "LingTai Ops",
            "handle": "workspace",
            "avatar": "LO",
            "accent": "#23b26d",
            "online": True,
            "unread": 0,
            "preview": "Task Card renderer connected",
            "time": "Mon",
            "task": {"state": "done", "label": "Bridge health check", "progress": 100},
        },
    ],
    "messages": {
        "1001": [
            {"id": "demo-1001-1", "sender": "Mira Chen", "initials": "MC", "text": "Morning! I left the latest handoff notes here.", "time": "09:36", "direction": "incoming"},
            {"id": "demo-1001-2", "sender": "You", "initials": "LY", "text": "I’ll review the Task Card and reply with a clean summary.", "time": "09:38", "direction": "outgoing"},
            {"id": "demo-1001-3", "sender": "Mira Chen", "initials": "MC", "text": "The handoff looks good — can you check the card?", "time": "09:42", "direction": "incoming"},
        ],
        "1002": [
            {"id": "demo-1002-1", "sender": "Lena", "initials": "LE", "text": "v3 is ready for a quick look.", "time": "Yesterday", "direction": "incoming"},
            {"id": "demo-1002-2", "sender": "You", "initials": "LY", "text": "On it — I’ll leave comments in the thread.", "time": "Yesterday", "direction": "outgoing"},
        ],
        "1003": [
            {"id": "demo-1003-1", "sender": "LingTai Ops", "initials": "LO", "text": "Task Card renderer connected. Demo mode is ready.", "time": "Mon", "direction": "incoming"},
        ],
    },
    "task_card": {
        "title": "Reviewing handoff",
        "lines": ["Reading Telegram context", "Checking renderer output", "Preparing a concise reply"],
        "footer": "demo fixture • 68%",
        "progress": 68,
        "updated": "09:42",
    },
}


def fixture() -> dict:
    """Return a fresh copy so a test or browser session cannot mutate the fixture."""
    return deepcopy(_FIXTURE)
