# From Qt WebEngine to WebView2

On Windows the interface now runs in Microsoft Edge WebView2, which Windows keeps up to date, instead of the copy of Chromium that Qt WebEngine added to every download. The page, the native bridge and the core did not have to change for this.

## What had to be replaced

| Qt WebEngine | WebView2 |
|---|---|
| `QWebEngineView` | `ICoreWebView2Controller` in a child window of the launcher |
| `QWebChannel` | JSON messages, see [ARCHITECTURE.md](ARCHITECTURE.md) |
| `QWebEngineUrlSchemeHandler` | A registered custom scheme and `WebResourceRequested` |
| `QWebEngineUrlRequestInterceptor` | The same handler answers every request, or refuses it |
| Page lifecycle states | `TrySuspend` and `Resume` |
| Render process signal | `ProcessFailed` |
| Off-the-record profile | A private (InPrivate) controller |

None of the Chromium switches 3.5.0 used were carried over. The default sandbox and security settings of WebView2 are in place.

## Problems worth knowing about

- **Window edges.** The browser's window covers the launcher's and swallows the mouse at the edges of a frameless window. A nearly invisible frame above it passes those clicks on.
- **Keyboard focus.** Qt keeps the focus on its own windows. Whenever one of them receives it on behalf of the page, it is handed on.
- **Shortcuts.** Keys go to the browser first. Launcher shortcuts are passed back; editing keys stay with the page.
- **Closing.** Windows sends focus messages while a window is being destroyed. The host must not ask Qt for its window handle then (`winId()`), because Qt tries to create the window again without end. `internalWinId()` is used instead.
- **A slow page.** WebView2 reports a page as unresponsive when the computer is only busy. The launcher does not reload it, because that would discard what the player typed.
- **Suspended pages** receive no messages, so they are kept until the page resumes.

## The runtime

WebView2 is part of Windows 11 and of updated Windows 10 systems. It is not bundled. If it is missing, the launcher says so, offers Microsoft's installer, and uses the widget interface.

## Going back to Qt WebEngine

Configure with `-DLauncher_WEB_ENGINE=qtwebengine` and install the Qt modules `qtwebengine`, `qtwebchannel` and `qtpositioning`. The release workflow no longer installs them, and `scripts/package-windows-setup.ps1` no longer requires their files.
