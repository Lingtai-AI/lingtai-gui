# LingTaiWorkspace anatomy

The MVP is intentionally a small vertical slice rather than a new tdesktop
build target.

```text
lingtai-mvp/
├── run.py                    safe loopback CLI (`--demo` / `--real`)
├── lingtai_mvp/
│   ├── runner.py             argparse and lifecycle
│   ├── http_bridge.py        bounded HTTP + static asset serving
│   ├── bridge.py             validation and demo/real backend boundary
│   ├── mcp_client.py         MCP JSON-RPC stdio handshake and calls
    client_only_server.py current-version stdio launcher; no manager.start()
│   ├── demo_fixture.py       deterministic conversations/messages/card
│   └── static/               framework-free Telegram-style browser UI
└── tests/                    unittest tests with fakes and in-memory HTTP
```

## Request path

1. `runner.py` accepts explicit `--demo` or `--real` and rejects non-loopback
   bind hosts. The default is demo because it is immediately runnable and does
   not contact Telegram.
2. `WorkspaceBridge` validates IDs, text, media objects, absolute local paths,
   and mode boundaries before dispatching to a backend.
3. `DemoBackend` deep-copies the fixture and mutates only the current process.
   `McpBackend` starts the included `client_only_server.py` by absolute argv
   path (`shell=False`), with inherited environment and optional
   `LINGTAI_AGENT_DIR`. The launcher reuses the installed Telegram manager and
   server but omits `manager.start()`, so it never starts an inbound poller.
4. `MCPClient` offers MCP protocol `2025-11-25`, validates and stores the
   returned version, sends the required `notifications/initialized`
   notification, performs `tools/list`, and probes the local
   `telegram(action="accounts")` surface. Calls are `tools/call` with the exact
   public `telegram` name; `isError` and non-JSON text are failures, never fake
   success.
5. `http_bridge.py` maps the bridge to JSON endpoints and serves only files
   contained by the package `static/` directory. It caps request bodies at 64
   KiB and does not echo request paths in access logs.
6. `static/app.js` renders conversation/task lists, message history, composer,
   local document path entry, status indicators, and the Task Card panel. No
   external CDN or network request is used.

## MCP surface boundary

The checked upstream Telegram source has two related surfaces:

- `telegram/server.py` lists one public stdio tool named `telegram`; its manager
  schema provides the omnibus action enum and its `send` media contract.
- `telegram/task_card/controller.py` defines the host-agent `task_card` tool
  (`start`, `inspect`, `retry`, `stop`) and routes validated frames through the
  private `_lingtai_telegram_task_card` reverse channel. `server.py` deliberately
  does not list that private reverse tool.

The MVP discovers and uses the public `telegram` tool. It calls a discovered
`task_card` only if a future/host MCP endpoint actually advertises that exact
name; otherwise it returns an explicit unavailable result. It never guesses or
calls the private reverse channel.

## Safety choices

- Bind is IPv4 loopback by default; non-loopback hosts are refused.
- No shell invocation, command interpolation, package installation, network
  setup, auth changes, or native build is performed by this subtree.
- JSON input is bounded and typed. The browser cannot submit file bytes; a
  document entry is an already-local absolute path passed to the upstream MCP.
- No temporary files are created, and no path deletion/cleanup is implemented.
- MCP stderr is drained to prevent pipe deadlock but discarded. Tool errors are
  surfaced without logging credentials; token-shaped strings are redacted in
  protocol error text.
- Demo data is deterministic and in memory. Tests do not create or delete temp
  directories.

## Intentional limits

This is not a Telegram Desktop replacement and does not integrate Qt/C++
windows, native MTProto login, push notifications, attachment previews, or
browser-byte uploads. Conversation data in real mode is the projection returned
by the upstream bot MCP; the standalone stdio process may have no configured
account or local history, and the UI reports that outcome instead of fabricating
messages.
