# LingTaiWorkspace GUI MVP

An isolated, fork-contained Telegram-style workspace slice for this
`telegramdesktop/tdesktop` fork. It is a **local web UI plus a Python 3.11+
standard-library bridge**; it is not native tdesktop integration.

## Run immediately (demo mode)

From the repository root:

```sh
cd lingtai-mvp
python3 run.py --demo
# open http://127.0.0.1:8765
```

Or, from the `lingtai-mvp/` directory:

```sh
python3 -m lingtai_mvp --demo --port 8765
```

Demo mode uses `demo_fixture.py`, does not start an external process, and keeps
all state in memory. The fixture is deterministic so it is safe for a screenshot
or a first walkthrough. The server binds to loopback only. Press `Ctrl-C` to
stop it.

## Real MCP mode

Real mode launches the included `client_only_server.py` by absolute path and
without a shell. That launcher reuses the **installed current-version**
`lingtai.mcp_servers.telegram` manager, schema and stdio server, but deliberately
does **not** call `manager.start()`. The resident agent therefore remains the
sole Bot API `getUpdates` poller. The GUI negotiates MCP protocol `2025-11-25`,
validates the returned version, calls `tools/list`, probes the local
`telegram(action="accounts")` action, and uses the discovered `telegram` tool
for `check`, `read`, and `send`.

```sh
cd lingtai-mvp
LINGTAI_MVP_PYTHON=/absolute/path/to/python \
LINGTAI_AGENT_DIR=/absolute/path/to/agent \
LINGTAI_TELEGRAM_CONFIG=/absolute/path/to/telegram.json \
python3 run.py --real
```

Equivalent flags are available:

```sh
python3 run.py --real \
  --python /absolute/path/to/python \
  --agent-dir /absolute/path/to/agent
```

### Exact prerequisites

1. Python 3.11 or newer for the bridge.
2. A Python executable that can import the **installed or editable LingTai
   kernel** containing `lingtai.mcp_servers.telegram` and its MCP SDK
   dependencies. The bridge does not install packages or alter `PYTHONPATH`.
3. A real agent directory. The bridge passes it as `LINGTAI_AGENT_DIR` and uses
   it as the subprocess working directory.
4. `LINGTAI_TELEGRAM_CONFIG` must point to the Telegram MCP JSON configuration.
   Relative config paths are resolved by the MCP against `LINGTAI_AGENT_DIR`.
   The config must contain a non-empty `accounts` list with bot configuration,
   for example:

   ```json
   {"accounts": [{"alias": "workspace", "bot_token": "<keep secret>", "allowed_users": [12345678]}]}
   ```

5. The installed LingTai Telegram source must remain compatible with the
   current internal `build_manager()` / `build_server()` API used by the
   client-only launcher. This is an explicit MVP/current-version dependency.
6. Telegram Bot API access and a bot that has been started by the intended
   user are required by the upstream MCP. `accounts` and `check` use local
   manager state, `read` marks local inbox rows read, and `send` contacts the
   Bot API. This MVP never contacts Telegram in demo mode.

The upstream server currently advertises the omnibus `telegram` MCP tool. Its
public actions include `send`, `check`, `read`, `reply`, `search`, `delete`,
`edit`, `contacts`, `add_contact`, `remove_contact`, `accounts`, and `manual`.
The source also contains a `task_card` controller surface, but that controller
is registered by the host agent (`telegram/task_card/controller.py`), while the
standalone stdio server advertises only `telegram`. The UI therefore labels
Task Card availability honestly: demo mode has a fixture, a host that exposes
`task_card` can be called, and standalone real mode reports the host-agent gap
rather than pretending the tool exists.

### File/document entry

The current source send handler accepts an already-local `document` or `photo`
media object such as:

```json
{"type": "document", "path": "/absolute/path/to/report.pdf"}
```

The composer accepts an absolute local path and sends it as `media.type=document`.
It does not upload browser bytes, create a temporary file, or delete/clean up a
path. The browser file picker is only a convenience for seeing a filename;
modern browsers intentionally hide the absolute path, so real mode may require
pasting it into the path field. The upstream MCP validates readability and
performs the actual Bot API upload.

## HTTP/API surface

The bridge serves the static UI and these local endpoints:

- `GET /api/status` — demo/connected/offline state, discovered tool names, and
  safe MCP diagnostics.
- `GET /api/workspace` — initial conversation list, selected history, and Task
  Card state.
- `GET /api/conversations` and `GET /api/messages?chat_id=<integer>` (including Telegram group IDs).
- `POST /api/send` — bounded JSON `{chat_id, text?, media?}`. Text is capped at
  4,096 characters, request bodies at 64 KiB, and media paths at 4,096
  characters.
- `POST /api/task-card` — exposes the discovered/host-agent Task Card result.

Only loopback hosts are accepted (`127.0.0.1`, `localhost`, or `::1`, with the
server intentionally binding IPv4 `127.0.0.1`). No CORS or remote access mode
is provided. MCP stderr is drained and not logged; errors are returned in a
bounded, token-redacted form when possible.

## Checks

```sh
cd lingtai-mvp
python3 -m compileall -q lingtai_mvp tests run.py
PYTHONPATH=. python3 -m unittest discover -s tests -v
```

The tests use only in-memory fixtures/fakes. Static JavaScript can be checked
with `node --check lingtai_mvp/static/app.js` when Node.js is available. See
[`VALIDATION.md`](VALIDATION.md) for the exact run performed for this fork.

## Scope and provenance

This is a vertical slice named `LingTaiWorkspace`, isolated under
`lingtai-mvp/`. It does not modify Telegram's C++ source or claim that native
Telegram Desktop routing is integrated. The Telegram MCP schema and runtime
behavior remain owned by the upstream local source; this bridge only speaks its
MCP stdio protocol and surfaces failures honestly.
