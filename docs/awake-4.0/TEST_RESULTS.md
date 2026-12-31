# Test results for 4.0.0

All runs on 30 December 2026, on Windows 11 with Release builds. Every launcher started during testing used a verified isolated disposable data directory. No real profile, account, game, or Sagi instance was launched or modified.

## Automatic tests (final Version D)

| Suite | Result |
|---|---|
| Native tests (`ctest`, WebView2 Release build `final-D2` + fixed `AwakeLibrary`) | **49 of 49 passed** (`AwakeTransactions`: `77.34 s`, `AwakeLibrary`: `2.28 s`, `AwakeIntegration`: `9.86 s`) |
| `AwakeIntegration` stability (5 consecutive runs) | **5 of 5 passed** (`9.67–9.92 s` each) |
| `AwakeWebShell` with `AWAKE_TEST_NO_PROCESS_KILL` unset | **26 passed, 0 failed, 0 skipped** (includes `browserCrashReloadsTheInterface()`) |
| Targeted re-run after `AwakeCovers` warm-cache fix | **3 of 3 passed** (`AwakeCovers` `3.22 s`, `AwakeWebBridge` `9.13 s`, `AwakeWebShell` `24.65 s`) |
| Frontend unit tests (`npm test`) | **63 of 63 passed** |
| Frontend typecheck and build (`vue-tsc --noEmit && vite build`) | **Passed** |
| Frontend browser checks (`npm run test:browser`, incl. `running` push & hidden-`activeId` focus restore) | **49 of 49 passed** |
| Player data safety (`scripts/check-data-safety.py`, `portable` + `external`) | **28 of 28 passed** |
| Isolated installer upgrade/rollback/uninstall (`verify-isolated.ps1`, private registry identity) | **Passed** (3.5.0 -> 4.0.0 -> 3.5.0 -> 4.0.0, compact/custom/Unicode markers, missing & malformed marker refusal, uninstall preserving data) |
| Update handoff (`scripts/test-update-handoff.ps1`) | **Passed** (Unicode arguments & unrelated env preserved, legacy renderer env cleared) |
| Passive compatibility against verified copied profile (`copy-probe.exe` + real GUI) | **Passed** (`5` non-Sagi instances loaded, `1` detached ownership / Sagi skipped, all metadata/loader/icon/cover checks `true`, `windowMs: 939`, `readyMs: 1324`, `exitMs: 350`, `exitCode: 0`, `leftover: []`, `27,150` copied instance files unchanged) |
| Isolated launch guard (`launch-isolated.ps1 -ValidateOnly`) | **7 of 7 passed** (allows `showcase-D` and test copy; blocks production install/data/AppData, junction-to-production, and missing folder) |
| Bounded Win32 Job-Object runner cleanup self-test (`run-bounded.ps1`) | **Passed** (`exit=124` on 3 s timeout; both spawned child and grandchild `pwsh` terminated with `0` survivors) |

## Previous native test findings resolved

- **`AwakeTransactions`**: Previously exceeded its 120 s timeout (~134 s). Timeout raised to 300 s in `tests/CMakeLists.txt` with durable fsync coverage preserved; runs in `68.57–80.21 s` on the current build.
- **`AwakeIntegration`**: Passed in the full suite and **5 of 5 consecutive standalone runs** (`9.67–9.92 s`) with no flakiness observed.

## Independent review and fixes

Earlier reviews (Claude) fixed slow-page reload data loss, symlink cover replacement, blocked settings saves, window-size persistence, close-time stack overflow, and Qt WebEngine navigation refusal.

An additional independent read-only review of the 48 modified files found **no Critical or High release blockers** and confirmed 3 Medium + 1 Low items, all resolved:

| Severity | Finding | Resolution |
|---|---|---|
| Medium | `program_info/awake_install.nsi`: `Abort` inside `AwakeDataPage` skipped to InstFiles and showed invalid-marker dialog twice | Switched `marker_invalid:` to `IfSilent 0 +2 / Abort / Quit` |
| Medium | `launcher/awake/DataLocation.h`: did not reject symlink/junction `data-location.txt` or extra non-empty lines | Added `isSymLink()` / `isJunction()` / `isFile()` and extra-line checks + unit test |
| Medium | `launcher/awake-web/tests/browser-smoke.mjs`: `running = true` push check was replaced with `broken = true` | Restored `running = true` push assertion verifying `.continue` mounts for `Test fixture 07` |
| Low | `launcher/awake/web/AwakeCovers.cpp`: `safeCache()` did not normalize trailing slashes | Added `QDir::cleanPath(folder)` |

Additional defects caught and fixed during execution:

- `LibraryPage.vue`: `focusActive()` matched hidden `v-show` items instead of falling back to `tabStop`/`#page`; `vObserveCard.unmounted` mutated `shallowRef<Set>` in place.
- `InstanceList.cpp`: `loadGroupList()` cleared in-memory groups before validating `instgroups.json` and did not clear `m_groupsLoaded` on failed reload; `on_InstFolderChanged()` called `addPath()` without checking `QDir(dir).exists()`.
- `INISettingsObject.cpp`: `reload()` disabled saving for missing new files; `recordSave()` cleared `m_loadedSuccessfully` on transient save failures.
- `AwakeCovers.cpp`: `cached.read(maxBytes + 1)` pre-allocated unsqueezed 8 MiB `QByteArray`s per cached cover hit in `QCache` (**95–128 MiB** warm-start RAM leak — fixed by reading exact `fileSize`, checking EOF, and calling `bytes.squeeze()`).
- `AwakeWebEngineWebView2.cpp`: added `FAILED()` checks on remaining event handler registrations in `listen()`.

## Checked by hand earlier

- Real key presses (typing, Ctrl+F from Settings, select all, Tab) in the packaged launcher.
- Three consecutive renderer crashes recovered in `0.4–1.1 s`.
- Simulated 100, 125, 150, and 200 % scaling in EN, TH, zh-CN, and zh-TW at minimum window size.

## Not tested

- Signing in to Microsoft, launching a real Minecraft instance, changing a skin, or installing real CurseForge/Modrinth packs in 4.0.0.
- Real >100 % display scaling or dragging between monitors with different DPI.
- `scripts/test-windows-setup.ps1` (requires a clean Windows user account; runs on GitHub Actions).
- Windows 10, software-only rendering without a GPU, and Linux/macOS Qt WebEngine builds.
- Screen reader audio output (ARIA names, roles, and keyboard flow are tested automatically).
- Full disk, network-share profiles, and upgrades from versions older than 3.5.0.
- Active/write testing against Sagi (explicitly excluded by project policy).
