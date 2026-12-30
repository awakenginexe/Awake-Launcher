# Awake Launcher 4.0.0: state of the work

Branch `feature/awake-launcher-4.0`, local only. Nothing has been pushed, merged, or released.

## Done and checked

- WebView2 hosts the interface on Windows. Qt WebEngine is still selectable with `-DLauncher_WEB_ENGINE=qtwebengine`.
- The redesigned interface runs in the native window. `AwakeWebShell` passed 26 of 26 and the browser checks passed 44 of 44 before the last wording change (see below).
- `scripts/check-data-safety.py` passed for a normal and an external instance folder: upgrade from 3.5.0, restart, kill during start, damaged or unwritable cover cache, instance folder missing for one start, rollback to 3.5.0, unreadable group file.
- `launcher/awake-web/tests/launcher.mjs` walked every page of the real launcher and ran five stress rounds twice without leaks, page errors, or warnings.
- By hand in the real launcher: Ctrl+F, typing, select all and Tab with real key input; three renderer crashes in a row, each recovered in 0.4 to 1.1 s with every card back.

## Not done

1. Build the full launcher as the Qt WebEngine variant (`build-350`). Its web tests were rebuilt after the redesign and pass (`AwakeWebPolicy`, `AwakeWebBridge`, `AwakeWebShell`).
2. Run the full `ctest` on the current state. Rerun `npm test` and the browser checks: the English `editorNoItems` text changed to "No {section} yet." after their last run.
3. Startup and memory work. WebView2 used more startup CPU than Qt WebEngine (5.28 s against 3.42 s) and more private working set (159.6 against 149.1 MiB) with the old interface.
4. Display scaling at 100 to 200 percent, and Thai and Chinese at 960x600, in the real launcher.
5. Version 4.0.0 in `CMakeLists.txt` and `launcher/awake-web/package.json`; the launcher still reports 3.5.0. Release notes in `docs/releases/v4.0.0.md`.
6. Packaging: workflows, `scripts/package-*.ps1`, `scripts/test-update-handoff.ps1`, and `program_info/awake_install.nsi` still expect Qt WebEngine files. An upgrade must also remove the old ones. Add the WebView2 loader licence. Update README and BUILDING.
7. Independent review by a separate agent.
8. Final benchmark of 3.5.0, WebView2 with the old interface, and WebView2 with the new interface, on an otherwise idle computer. The WebView2 run at 100 instances had an outlier and must be repeated.
9. The remaining documents and the final report.

## Behaviour change to mention in the release notes

The old interface showed a random screenshot of the selected instance and changed it every minute. Covers now use a chosen cover, else the newest screenshot, else a generated landscape, and stay put.

## Running a development build safely

Always pass `--dir` with a disposable folder. The `build` folder in the main checkout holds a live telemetry token; do not start the launcher from it for tests.
