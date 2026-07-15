# LingTai in this Telegram Desktop fork

This repository remains an actual `telegramdesktop/tdesktop` fork. Its first
LingTai candidate is an isolated, fork-contained vertical slice named
**LingTaiWorkspace**, with two runnable companion surfaces:

- [`lingtai-mvp/`](lingtai-mvp/) — a Python 3.11+ loopback bridge and polished
  static Telegram-style web workspace with deterministic demo and real MCP modes;
- [`apps/lingtai_workspace/`](apps/lingtai_workspace/) — a standalone native
  Qt5 Widgets + Network shell for the same local workspace contract.

Real MCP mode uses the installed current-version Telegram manager/tool schema but
does not call `manager.start()`: the resident agent remains the only inbound
Bot API poller. The Qt shell connects only to the loopback bridge and keeps
Telegram chat IDs as signed 64-bit values.

Start the bridge/web candidate without a Telegram account or external process:

```sh
cd lingtai-mvp && python3 run.py --demo
```

Then open <http://127.0.0.1:8765>, or build the native shell and run it against
that URL:

```sh
/Users/huangzesen/anaconda3/bin/qmake apps/lingtai_workspace/lingtai_workspace.pro CONFIG+=sdk_no_version_check
make -j2
./lingtai_workspace.app/Contents/MacOS/lingtai_workspace
```

Build out of tree in normal use. The shell is native Qt, but remains isolated
from tdesktop's MTProto/session/history/storage domain; deeper in-tree Telegram
integration is future work, not an MVP claim.

Prerequisites, MCP surfaces, file entry behavior, safety boundaries and exact
validation are documented in the READMEs, ANATOMY files and VALIDATION records
under both MVP directories.
