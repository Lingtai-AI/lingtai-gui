# Validation record

Validated only the standalone `apps/lingtai_workspace` qmake target with the
local Qt 5.15.2 toolchain. Build products remain in the preserved out-of-tree
directory below; no source-directory qmake products are used.

## Toolchain

Command:

```sh
/Users/huangzesen/anaconda3/bin/qmake -v
```

Result:

```text
QMake version 3.1
Using Qt version 5.15.2 in /Users/huangzesen/anaconda3/lib
```

## Successful build and smoke run

The following commands were run from the repository working directory, with
`STAMP=20260715132422`:

```sh
ROOT="$PWD/work/lingtai-gui-mvp-20260715/repo/apps/lingtai_workspace"
STAMP=20260715132422
BUILD="$PWD/work/lingtai-gui-mvp-20260715/validation/qt-build-$STAMP"
mkdir -p "$BUILD"
cd "$BUILD"
/Users/huangzesen/anaconda3/bin/qmake "$ROOT/lingtai_workspace.pro" CONFIG+=sdk_no_version_check
make -j2
QT_QPA_PLATFORM=offscreen ./lingtai_workspace.app/Contents/MacOS/lingtai_workspace --smoke
```

Results:

- qmake completed successfully.
- `make -j2` completed successfully (exit 0); the target linked as
  `lingtai_workspace.app/Contents/MacOS/lingtai_workspace`.
- Smoke completed successfully (exit 0):

```text
SMOKE PASS: Qt app/window/model constructed; fixture integrity verified; no network source created
```

Preserved build directory:

```text
work/lingtai-gui-mvp-20260715/validation/qt-build-20260715132422
```

Smoke constructed the application, window, fixture source, and model. It did
not construct `HttpBridgeDataSource`, start a bridge, or make network requests.

## Earlier toolchain check

An initial out-of-tree debug configuration was also preserved at
`validation/qt-build-20260715132132`. The exact commands were:

```sh
ROOT="$PWD/work/lingtai-gui-mvp-20260715/repo/apps/lingtai_workspace"
BUILD="$PWD/work/lingtai-gui-mvp-20260715/validation/qt-build-20260715132132"
mkdir -p "$BUILD"
cd "$BUILD"
/Users/huangzesen/anaconda3/bin/qmake "$ROOT/lingtai_workspace.pro" CONFIG+=debug
make -j2
```

That attempt exited 2 at link time because this Qt installation provides the
release libraries (`libQt5*.dylib`) but not the requested debug libraries
(`libQt5*_debug.dylib`). Compilation and moc generation completed; the
successful release validation above is the authoritative result.

## Known limits

- The HTTP adapter uses the documented `/api/status`, `/api/conversations`,
  `/api/messages?chat_id=...`, and `POST /api/send` response shapes described in
  `README.md`; the assumption is isolated to `HttpBridgeDataSource`.
- The shell has no login, credential handling, media upload, pagination,
  persistence, reconnect policy, or native Telegram integration.
- Normal mode falls back to fixture data when status or data loading fails and
  labels that state `Offline`; only loopback HTTP URLs are accepted.

## Parent repair and integrated bridge smoke

Parent review found two integration defects in the worker candidate: the Qt
adapter used `/api/health` and `/api/chats` instead of the Python bridge's
`/api/status` and `/api/conversations`, and it narrowed Telegram chat IDs to
positive 32-bit integers. The repair aligns routes and uses signed `qint64`
through the model/data-source/signals/UI, accepting large private IDs and
negative `-100...` group IDs while reserving zero as the empty sentinel.

A fresh out-of-tree release build and fixture smoke passed at:

```text
work/lingtai-gui-mvp-20260715/validation/qt-parent-20260715133211
```

A second fresh build then started the actual Python demo bridge on loopback and
ran:

```sh
QT_QPA_PLATFORM=offscreen lingtai_workspace --smoke-bridge --bridge-url http://127.0.0.1:8877
```

Result: **PASS**; the native model reached `Connected`, loaded 3 conversations
and selected chat ID 1001. Preserved evidence:

```text
work/lingtai-gui-mvp-20260715/validation/qt-integrated-20260715133359
```
