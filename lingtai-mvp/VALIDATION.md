# Validation record

Validation was run from `work/lingtai-gui-mvp-20260715/repo/lingtai-mvp` on
2026-07-15. The machine reports Python 3.14.5, which is newer than the
supported Python 3.11+ floor.

## Compile/import/unit/static checks

Command:

```sh
python3 -m compileall -q lingtai_mvp tests run.py
PYTHONPATH=. python3 -m unittest discover -s tests -v
node --check lingtai_mvp/static/app.js
```

Result after the parent single-poller/error/media repair: **PASS**. `unittest`
ran 10 tests and reported `OK`; Node syntax check completed with exit code 0
and no output. A separate AST pass parsed 12 Python files.

Import smoke command:

```sh
PYTHONPATH=. python3 -c "import lingtai_mvp; from lingtai_mvp.bridge import WorkspaceBridge; print(lingtai_mvp.__version__, WorkspaceBridge('demo').status()['connection'])"
```

Result:

```text
0.1.0 demo
```

## Demo API smoke

A synchronous in-process smoke started `make_server(WorkspaceBridge('demo'),
port=0)` on loopback, queried status and workspace, POSTed one JSON send, then
shut down that in-memory test server. No external Telegram process or network
was contacted.

Command:

```sh
PYTHONPATH=. python3 - <<'PY'
import json
import threading
from urllib.request import Request, urlopen
from lingtai_mvp.bridge import WorkspaceBridge
from lingtai_mvp.http_bridge import make_server
bridge = WorkspaceBridge('demo')
server = make_server(bridge, port=0)
thread = threading.Thread(target=server.serve_forever); thread.start()
base = f'http://127.0.0.1:{server.server_address[1]}'
def get(path):
    with urlopen(base + path, timeout=2) as response:
        return json.loads(response.read())
status = get('/api/status')
workspace = get('/api/workspace')
request = Request(base + '/api/send', data=json.dumps({'chat_id': 1001, 'text': 'smoke'}).encode(), headers={'Content-Type': 'application/json'}, method='POST')
with urlopen(request, timeout=2) as response:
    sent = json.loads(response.read())
print(json.dumps({'status': status['connection'], 'selected': workspace['selected_chat_id'], 'sent': sent['status']}))
server.shutdown(); server.server_close(); thread.join(timeout=2); bridge.close()
PY
```

Result:

```text
{"status": "demo", "selected": 1001, "sent": "sent"}
```

## Current-version client-only MCP smoke

The parent ran real MCP `initialize`, `notifications/initialized`, `tools/list`
and `telegram(action="accounts")` through the included client-only launcher
using the live runtime and agent config. It did not call `manager.start()`,
`check`, `read` or `send`.

Result:

```json
{"connection":"connected","tools":["telegram"],"protocol":"2025-11-25","poller":"resident agent only; GUI launcher does not call manager.start()"}
```

This validates local stdio negotiation and tool ownership without starting a
second inbound poller or making a Telegram send/read request.

## Deliberately not run

- The full polling `python -m lingtai.mcp_servers.telegram` entry point was
  **not started**; no second `getUpdates` poller was created.
- No Telegram send/read or other external network action was performed.
- Full upstream tdesktop C++ build was **not run**; only the isolated native
  `apps/lingtai_workspace` qmake target was built separately.
- No package was installed and no repository config/auth/runtime was changed.
