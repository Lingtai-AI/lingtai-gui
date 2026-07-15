# Anatomy

## Source boundary

`workspace.h/.cpp` contains the app-owned data vocabulary and two interchangeable
sources:

- `FixtureDataSource` owns a deterministic three-chat snapshot and local send
  behavior. It is the offline/demo fallback and is checked by `fixtureIntegrity`.
- `HttpBridgeDataSource` owns `QNetworkAccessManager` and all REST assumptions.
  It performs health → chats → per-chat messages and sends only to the four
  documented loopback routes. URL validation happens before any request.
- `WorkspaceModel` owns selection, snapshot adoption, source state, and fallback.
  It reports `Demo`, `Connected`, or `Offline` to the view. This is the narrow
  replacement seam for a future native source.

No Telegram domain class is imported. There is no credential, login, storage,
MTP, TDLib, or native Telegram state in this target.

## View

`mainwindow.h/.cpp` builds the desktop shell directly with Qt Widgets:

1. `buildSidebar()` creates the conversation/task list and local-scope notice.
2. `buildConversationPane()` creates the active-chat header, timeline bubbles,
   composer, and explicit isolated-MVP notice.
3. `buildTaskPane()` creates bridge status, Task Card progress/details, and the
   source-boundary limitations.

`UiMetrics` centralizes the main window and zone dimensions. The stylesheet
keeps the three panels visually distinct while remaining a small native Qt5
shell rather than a browser or Telegram client.

## Entry point

`main.cpp` parses `--demo`, `--bridge-url`, and `--smoke`. Smoke mode deliberately
passes `nullptr` for the primary HTTP source, constructs the full window/model,
starts the fixture, checks all expected fixture IDs/messages/task fields, and
returns 0 without entering the event loop.

## Deliberate limits

This MVP does not implement authentication, Telegram accounts, native Telegram
history, media upload, pagination, reconnect policy, rich text, persistence,
or full bridge schema negotiation. The REST adapter is isolated so those
concerns can be added without changing the UI contract or making this shell
claim native Telegram integration.
