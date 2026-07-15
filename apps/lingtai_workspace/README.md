# LingTai Workspace (isolated Qt5 MVP)

`lingtai_workspace` is a small, standalone Qt Widgets + Network desktop shell
contained in this fork. It is deliberately **not native Telegram integration**:
it has no Telegram login, MTProto, TDLib, private Telegram API, credential
reading, Telegram storage, or tdesktop build dependency.

The window has three zones:

- a left conversation/task list;
- a center message timeline and composer;
- a compact right bridge-status and Task Card panel.

The footer and status panel visibly identify the shell as an isolated,
fork-contained MVP. Its model/data-source boundary uses app-owned `Chat`,
`Message`, and `TaskCard` values. A future native `LingTaiWorkspace` can replace
the data source without adopting Telegram `History`, MTP, IDs, or storage.

## Modes

- `--demo` uses deterministic built-in fixture data and shows `Demo`. It makes
  no HTTP request.
- Normal mode uses `http://127.0.0.1:8765` by default. It checks the loopback
  bridge and shows `Connected` when the expected REST data loads. A failure
  falls back to the same fixture and shows `Offline`.
- `--bridge-url URL` changes the normal-mode base URL. The client accepts only
  an `http` URL whose host is `127.0.0.1`, `localhost`, or `::1`; it never
  contacts a non-loopback host.
- `--smoke` constructs `QApplication`, the fixture data source/model, and the
  complete window, verifies fixture integrity, prints a pass line, and exits 0.
  It does not construct a network data source or make requests.
- `--smoke-bridge` constructs the complete window/model with the loopback HTTP
  source, waits up to five seconds for status/conversations/messages to load,
  prints `BRIDGE SMOKE PASS` only after the model reaches `Connected`, and exits.

Use `--help` for the command summary.

## Bridge contract assumption

The isolated HTTP adapter is intentionally the only place that knows the
bridge route shape. It assumes these endpoints:

| Method | Endpoint | Expected payload |
| --- | --- | --- |
| `GET` | `/api/status` | the bridge's demo/connected/offline JSON status |
| `GET` | `/api/conversations` | a JSON array of conversation objects |
| `GET` | `/api/messages?chat_id=...` | a JSON array of message objects |
| `POST` | `/api/send` | `{ "chat_id": string, "text": string }`; response may contain a `message` object |

Chat/message fields follow the deterministic fixture names (`chat_id`, `title`,
`preview`, `task`, `sender`, `text`, `time`, and `direction`). Telegram chat IDs
are stored as signed 64-bit integers so both large private IDs and negative
`-100...` group IDs work; sends serialize the ID as a decimal string, which the
Python bridge explicitly accepts without precision loss. The adapter accepts a
few harmless object/array response variants. It does not silently broaden the
API surface. The bridge implementation can evolve behind this one class.

## Build and run

The verified local toolchain is Qt 5.15.2 qmake:

```sh
/Users/huangzesen/anaconda3/bin/qmake apps/lingtai_workspace/lingtai_workspace.pro CONFIG+=sdk_no_version_check
make -j2
QT_QPA_PLATFORM=offscreen ./lingtai_workspace.app/Contents/MacOS/lingtai_workspace --smoke
```

For a real desktop run, use `./lingtai_workspace.app/Contents/MacOS/lingtai_workspace`
with `--demo` or an explicitly loopback `--bridge-url`. Build out of tree so
qmake products do not enter the source directory. The preserved validation
record is `VALIDATION.md`.
