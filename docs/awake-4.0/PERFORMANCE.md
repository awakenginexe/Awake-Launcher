# Performance of 4.0.0

Release builds measured on the same computer on 30 December 2026:

- **A:** 3.5.0 as released, with Qt WebEngine and the old interface.
- **B:** WebView2 with the old interface.
- **C:** Initial 4.0.0, with WebView2 and the new interface.
- **D:** Final optimized 4.0.0 (after Codex startup/library optimizations and the `AwakeCovers` warm-cache buffer fix).

## In short

- Compared with 3.5.0 (A), **D** cuts warm startup to usable library by **50.4 %** (`2071` -> `1028 ms`), warm startup CPU by **20.9 %** (`3.16` -> `2.50 s`), warm private working set by **13.1 %** (`147` -> `127.8 MiB`), 500-instance warm startup by **66.2 %** (`5291` -> `1789 ms`), 500-instance search clearing by **59.5 %** (`191` -> `77.3 ms`), and installed size by **83.0 %** (`287.5` -> `49.0 MiB`).
- Compared with initial 4.0.0 (C), **D** cuts warm startup by **17.6 %**, warm startup CPU by **23.8 %**, 500-instance cold startup by **55.0 %**, 500-instance warm startup by **59.3 %**, and 500-instance search clearing by **58.4 %**.
- During benchmarking of D, a major warm-cache memory regression was caught and fixed in `launcher/awake/web/AwakeCovers.cpp`: `cached.read(maxBytes + 1)` caused Qt 6.11 to retain unsqueezed 8 MiB `QByteArray` buffers inside `QCache` (inflating warm 50 private working set from `127.8` to `222.9 MiB`, warm 100 to `268.7 MiB`, and warm 500 to `331.7 MiB`). Reading exact `fileSize` bytes with an EOF check and `bytes.squeeze()` eliminated the entire **95–128 MiB** overhead.

## Starting, resting, closing (50 instances, medians of 5 runs)

First start with a new data folder (cold):

| Metric | A | B | C | D | D vs A | D vs C |
|---|---:|---:|---:|---:|---:|---:|
| Window visible | 2397 ms | 2081 ms | 1536 ms | **1218 ms** | −49.2 % | −20.7 % |
| Library usable | 2637 ms | 2292 ms | 1928 ms | **1591 ms** | −39.7 % | −17.5 % |
| Startup CPU time | 3.38 s | 4.89 s | 4.78 s | **4.53 s** | +34.0 % | −5.2 % |
| Idle CPU | 0.015 % | 0.053 % | 0.038 % | **0.028 %** | +86.7 % | −26.3 % |
| Idle GPU | 0 % | 0 % | 0 % | **0 %** | — | — |
| GPU memory | 104 MiB | 65 MiB | 67 MiB | **68.4 MiB** | −34.2 % | +2.1 % |
| Processes | 2 | 7 | 7 | **7** | — | — |
| Private working set | 146 MiB | 159 MiB | 136 MiB | **129.5 MiB** | −11.3 % | −4.8 % |
| Private bytes | 254 MiB | 289 MiB | 268 MiB | **260.5 MiB** | +2.6 % | −2.8 % |
| Summed working sets | 356 MiB | 499 MiB | 446 MiB | **438.5 MiB** | +23.2 % | −1.7 % |
| Minimized private WS | 142 MiB | 150 MiB | 126 MiB | **127.5 MiB** | −10.2 % | +1.2 % |
| Shutdown | 204 ms | 388 ms | 349 ms | **329 ms** | +61.3 % | −5.7 % |

Later starts (warm, what players see every day):

| Metric | A | B | C | D | D vs A | D vs C |
|---|---:|---:|---:|---:|---:|---:|
| Window visible | 1832 ms | 1559 ms | 827 ms | **658 ms** | −64.1 % | −20.4 % |
| Library usable | 2071 ms | 1756 ms | 1247 ms | **1028 ms** | −50.4 % | −17.6 % |
| Startup CPU time | 3.16 s | 3.55 s | 3.28 s | **2.50 s** | −20.9 % | −23.8 % |
| Idle CPU | 0.022 % | 0.045 % | 0.056 % | **0.028 %** | +27.3 % | −50.0 % |
| Private working set | 147 MiB | 155 MiB | 131 MiB | **127.8 MiB** | −13.1 % | −2.4 % |
| Private bytes | 252 MiB | 283 MiB | 266 MiB | **262.0 MiB** | +4.0 % | −1.5 % |
| Summed working sets | 359 MiB | 501 MiB | 444 MiB | **440.6 MiB** | +22.7 % | −0.8 % |
| Minimized private WS | — | — | — | **125.3 MiB** | — | — |
| Shutdown | 164 ms | 349 ms | 328 ms | **309 ms** | +88.4 % | −5.8 % |

## Size

| Artifact | 3.5.0 | C (4.0.0) | D (4.0.0 final) | D vs 3.5.0 |
|---|---:|---:|---:|---:|
| Installed (`release-D/install`) | 287.5 MiB | 49.1 MiB | **49.0 MiB** | −83.0 % |
| Setup EXE | 95.7 MiB | 16.2 MiB | **16.25 MiB** | −83.0 % |
| Portable ZIP | — | 22.3 MiB | **22.28 MiB** | — |

WebView2 itself is not counted: it is part of Windows 11 and shared across applications.

## WebView2 process breakdown (D, 50 instances warm)

Single measurement (`bench-D2/memory-breakdown.json`), restore latency from minimized: **20.7 ms**.

| Process role | Idle Private WS | Idle Private Bytes | Idle WS | Min Private WS |
|---|---:|---:|---:|---:|
| Main (`awakelauncher.exe`) | 31.04 MiB | 37.47 MiB | 82.88 MiB | 31.05 MiB |
| WebView2 GPU | 30.07 MiB | 130.21 MiB | 82.90 MiB | 30.07 MiB |
| WebView2 Renderer | 29.07 MiB | 39.20 MiB | 86.73 MiB | 25.31 MiB |
| WebView2 Browser | 27.30 MiB | 35.70 MiB | 121.34 MiB | 27.35 MiB |
| WebView2 Utility (Network) | 7.26 MiB | 12.13 MiB | 35.28 MiB | 6.66 MiB |
| WebView2 Utility (Storage) | 2.86 MiB | 7.27 MiB | 20.41 MiB | 2.86 MiB |
| WebView2 Crashpad | 1.75 MiB | 2.79 MiB | 10.68 MiB | 1.75 MiB |
| **Total (7 processes)** | **129.35 MiB** | **264.77 MiB** | **440.22 MiB** | **125.05 MiB** |

## Scaling across instance counts

Cold start (medians of 3 runs; D cold scale measured before the warm-cache-read fix, which does not execute on an empty cache):

| Instances | A usable | C usable | D usable | D vs A | D vs C | D private WS |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1914 ms | 1254 ms | **1196 ms** | −37.5 % | −4.6 % | 102.5 MiB |
| 10 | 2123 ms | 1251 ms | **1248 ms** | −41.2 % | −0.2 % | 115.8 MiB |
| 100 | 3532 ms | 2517 ms | **1859 ms** | −47.4 % | −26.1 % | 143.0 MiB |
| 250 | 5912 ms | 4991 ms | **2866 ms** | −51.5 % | −42.6 % | 171.3 MiB |
| 500 | 10955 ms | 10080 ms | **4538 ms** | −58.6 % | −55.0 % | 216.8 MiB |

Warm start (medians of 3 runs, final D binary):

| Instances | A usable | C usable | D usable | D vs A | D vs C | D startup CPU | D private WS |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 100 | 2260 ms | 1428 ms | **1112 ms** | −50.8 % | −22.1 % | 2.66 s | 141.2 MiB |
| 500 | 5291 ms | 4396 ms | **1789 ms** | −66.2 % | −59.3 % | 3.41 s | 213.6 MiB |

Intermediate Codex profiling (`timing1` -> `timing2`, 500 instances) had already shown cold startup dropping from `9753` to `4985 ms` and warm from `1746` to `1720 ms` after replacing per-instance `reload(Net::Mode::Offline)` with `loadForLibrary()`, batching first-time UUID writes across up to 4 threads, and deduplicating icons by `iconKey`.

## In-page interaction (100 and 500 instances)

Measured via Playwright on the built Vue bundle (`bench-D2/in-page.json`, 5 rounds for search, 60 scroll steps, 1 open click):

| Metric | A (100) | C (100) | D (100) | A (500) | C (500) | D (500) |
|---|---:|---:|---:|---:|---:|---:|
| Search typing (median) | 7 ms | 10 ms | **12.6 ms** | 20 ms | 25 ms | **29.2 ms** |
| Search clearing (median) | 38 ms | 37 ms | **22.6 ms** | 191 ms | 186 ms | **77.3 ms** |
| Open an instance | 66 ms | 10 ms | **17.3 ms** | 266 ms | 29 ms | **28.2 ms** |
| Scroll median frame | 16.7 ms | 7.0 ms | **7.0 ms** | 16.7 ms | 7.0 ms | **11.2 ms** |
| Scroll max frame | 16.8 ms | 14.2 ms | **17.2 ms** | 16.8 ms | 55.3 ms | **22.3 ms** |
| DOM nodes | — | — | 2456 | — | — | 6424 |

Keeping cards mounted with `v-show`, sharing the `matches` computed property, and deferring offscreen card artwork/icons (`IntersectionObserver` + scroll-jump fallback) cut 500-instance search clearing from `186` to `77.3 ms` (**−58.4 %**) and scroll max frame from `55.3` to `22.3 ms` (**−59.7 %**).

## Targets and remaining tradeoffs

- **Met:** 50 cold/warm startup (`1591` / `1028 ms`), warm startup CPU (`2.50 s`), idle CPU (`0.014–0.028 %`), idle GPU (`0 %`), 500 cold (`4.54 s`), 500 warm (`1.79 s`), 500 typing (`29.2 ms`), installed/Setup size (`−83 %`).
- **Close / architectural tradeoff:**
  - 50 private WS: `127.8` warm / `129.5` cold MiB (slightly above the 120 MiB stretch goal, well below 3.5.0's `146–147 MiB`).
  - Summed working sets: `438.5–440.6 MiB` (WebView2 splits browser, GPU, renderer, network, storage, and crashpad into 7 processes, so shared Chromium DLLs are counted once per process).
  - Cold startup CPU: `4.53 s` (WebView2 creates its browser profile on first launch; warm starts drop to `2.50 s`).
  - Shutdown: `309–329 ms` (closing 7 processes cleanly without force-kill vs 2 in 3.5.0).
  - 500-instance clear search: `77.3 ms` (just above 50 ms target, down from `186 ms` in C; full virtualization was avoided to preserve keyboard and screen-reader behavior).

## Repeating it

```powershell
python scripts/bench-launcher.py --exe <folder>/awakelauncher.exe --out <results> --counts 50 --runs 5 --minimized
```

Add `--warm` for later starts. Every run uses a disposable data folder, no account, and a dead local proxy (`127.0.0.1:9`). Measured on Windows 11, 16 logical processors, 144 Hz display at 100 % scaling. Raw reports for D are stored locally under `.validation/awake4/D-20261230/bench-D/` and `.validation/awake4/D-20261230/bench-D2/`.
