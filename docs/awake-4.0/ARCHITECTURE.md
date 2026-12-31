# Architecture of the 4.0.0 interface

The core of the launcher is unchanged: C++ and Qt own the instances, accounts, downloads, game processes and settings. The interface is a Vue 3 page embedded in the executable. What changed is the browser that shows the page and the way the page talks to the core.

```text
MainWindow
└─ Awake::Web::Shell          one widget: loading picture, engine, retry and fallback
   ├─ Engine                  chosen at build time (Launcher_WEB_ENGINE)
   │   ├─ AwakeWebEngineWebView2.cpp   Windows default
   │   └─ AwakeWebEngineQt.cpp         every other platform, and optional on Windows
   ├─ Assets                  answers every request the page makes: page files, icons, covers
   │   └─ Covers              thumbnails, made on background threads
   └─ Bridge                  the only native methods and signals the page can use
       └─ Transport           JSON messages (WebView2) or QWebChannel (Qt WebEngine)
```

`Shell`, `Assets`, `Bridge` and `Covers` do not know which browser is used.

## Messages between the page and the core

`AwakeWebTransport.h` describes the format. The page opens a session with `hello`; the core answers with the protocol version, a session number, and the methods and signals that exist. Every call has a number that only increases, and gets exactly one `result` or `error`. Progress and changes arrive as events.

- A call from an older page, a repeated number, an unknown method, or an argument of the wrong type is refused.
- Messages over 8 Mi characters are refused. Images never travel in messages; the page asks for them by address.
- The page gives up on a call after a time limit and can cancel catalog requests.
- While the page is suspended, messages wait. Of a repeated status only the newest is kept.
- After a crash or reload the new page starts a new session and asks for the whole state again.

## What the page is allowed to do

The page lives at `awake://ui/`, a scheme that exists only inside the launcher. Every request is answered by `Assets` or refused, so the page cannot reach the network. Navigation, new windows, downloads and permission requests are refused; links open in the player's own browser after a check of the address. Developer tools, host objects, autofill, password saving and browser shortcuts are off. The browser sandbox stays on, and the browser session is private, so nothing of the page is stored.

## WebView2 on Windows

- Creation is asynchronous and starts while the window is being built. No nested event loops are used. Closing the window while the browser is still starting is safe.
- The browser keeps its files in `webview2` inside the launcher's data folder, apart from the instances.
- While minimized, the page is suspended. The core is not: downloads, games and sign-in continue.
- If the page crashes, it is loaded again. A page that is only slow is left alone, so that nothing the player typed is lost. If the browser crashes, it is created again. After three failures in a minute the launcher switches to the built-in widget interface.
- If the runtime is missing, the launcher offers Microsoft's installer and uses the widget interface until then.

## Choosing the engine

```powershell
cmake --preset windows_msvc -DLauncher_WEB_ENGINE=qtwebengine
```

`webview2` is the default with MSVC on Windows, `qtwebengine` everywhere else. Set the environment variable `AWAKE_FRONTEND=widgets` to start the widget interface instead.
