# Test results for 4.0.0

All runs on 30 December 2026, on Windows 11 with a release build. Every launcher that was started used a disposable data folder. No real profile, account, or game was used.

## Automatic tests

| What | Result |
|---|---|
| Native tests (`ctest`, WebView2 build) | 48 of 49 passed within their time limits |
| `AwakeTransactions`, the 49th | Went over its limit of 120 s in that run. Run without the limit: 35 passed, 1 skipped, 134 s |
| Interface tests of the Qt WebEngine build (`AwakeCovers`, `AwakeWebPolicy`, `AwakeWebBridge`, `AwakeWebShell`) | Passed. In `AwakeWebShell` 22 passed and 4 were skipped because they concern WebView2 |
| Interface: types, 63 unit tests, build | Passed |
| Interface: browser checks at several sizes and in four languages | 46 of 46 passed |
| Player data, two scenarios with the packaged executable | 28 of 28 passed, see [DATA_COMPATIBILITY.md](DATA_COMPATIBILITY.md) |
| Setup 3.5.0, 4.0.0, 3.5.0, 4.0.0 and uninstall, under a throwaway name | Every file correct, player files kept |
| Update handed over by a running launcher (`scripts/test-update-handoff.ps1`) | Passed |
| Walk through every page of the packaged launcher and three stress rounds with 72 page changes each, then resizing and 20 times minimizing | No page errors, no reload, page memory steady (5.1 to 5.9 MiB), launcher memory steady (42 to 43 MiB), normal exit |

`AwakeTransactions` normally takes 94 to 110 s on this computer, so its limit leaves little room. Neither the test nor the code it checks changed since 3.5.0.

`AwakeIntegration` failed once, during an earlier run under heavy load, and its output was lost. It passed in every later run, more than ten times. The cause is unknown.

## Checked by hand in the real launcher

- Typing, Ctrl+F from Settings, select all and Tab, with real key presses in the packaged launcher.
- The page crashed three times in a row: back after 0.4 to 1.1 s each time.
- 100, 125, 150 and 200 % scaling in Thai, Simplified Chinese, Traditional Chinese and English at the smallest window size. The scaling was simulated.
- The Qt WebEngine build starts and shows the same interface.

## Independent review

Two reviewers who had not written the code read all changes. They found no critical defect. Every defect that could be confirmed was fixed, with a test where a test can show the problem. The most important:

| Found | Fixed by |
|---|---|
| A slow page was reloaded, which discarded unsaved notes | Only a page that has crashed is reloaded |
| A new cover on a copy made with symbolic links replaced the cover of the original | The link is replaced, not its target |
| A setting changed while another action ran was not saved | Settings no longer wait for other actions |
| The window size buttons saved only the width | The same change |

One of the new tests then exposed a crash: closing a window while the browser was starting could overflow the stack. Before the fix, 4 of 5 runs of the window test crashed on a busy computer; after it, none of 5.

The tests also showed that the Qt WebEngine build replaced the page with the widget interface when any navigation was refused, as 3.5.0 did. Now only the first load decides. The Windows package does not contain this engine.

Some remarks about tests were only partly followed. A page that stops answering, the fallback after a fourth crash, and the browser's own suspension (rather than slowed timers) still have no automatic test.

## Not tested

- A display that really uses more than 100 % scaling, and moving between two such displays.
- Signing in to Microsoft, starting a game, and installing real packs or mods in 4.0.0. Their code did not change, but the pages that lead to them did.
- A copy of a real player's profile.
- `scripts/test-windows-setup.ps1`, which needs a clean Windows account, and the changed release workflow. Both run on GitHub.
- Windows 10, and computers without a graphics card.
- Linux and macOS builds. They keep Qt WebEngine; the shared code was built with it on Windows only.
- Screen readers. Names, roles and keyboard use are checked automatically, listening to it is not.
