# Performance of 4.0.0

Three release builds, measured on the same computer on 30 December 2026:

- **A:** 3.5.0 as released, with Qt WebEngine and the old interface.
- **B:** WebView2 with the old interface.
- **C:** 4.0.0, with WebView2 and the new interface.

## In short

- 4.0.0 starts faster, installs in about a sixth of the space, opens instances faster, and uses less memory of its own than 3.5.0.
- It costs more processor time on the first start, runs more processes, and closes about 0.15 s later. With shared memory counted, it uses more memory than 3.5.0.
- Switching to WebView2 alone (B) made memory use worse. The new interface (C) brought the memory of its own below 3.5.0 again.

## Goals

| Goal | 4.0.0 | Met |
|---|---|---|
| Processor when idle at most 0.5 % | 0.04 to 0.06 % | Yes |
| Graphics card when idle at most 0.5 % | 0 % | Yes |
| All processes together around or below 200 MB when idle | 131 to 136 MiB of their own (private working set). 266 to 268 MiB if reserved memory that is not in RAM counts too (private bytes), 444 to 446 MiB if shared memory is counted once per process | Yes by the first measure, no by the others |
| Usable in about 2 s or less | With 50 instances 1.93 s on the first start and 1.25 s afterwards. With 100: 2.52 s and 1.43 s. With 500: 10.1 s and 4.4 s | Up to 50 instances always, up to 100 after the first start |
| 60 frames per second when scrolling | 144 per second, one late frame with 500 instances | Yes |
| Responsive with 100 instances or more | See the tables below | Yes |

## Starting, resting, closing

50 instances, medians of 5 runs. The builds took turns, so that anything else the computer did affected all three.

First start with a new data folder:

| | A | B | C | B to A | C to A | C to B |
|---|---:|---:|---:|---:|---:|---:|
| Window visible | 2397 ms | 2081 ms | 1536 ms | −13 % | −36 % | −26 % |
| Library usable | 2637 ms | 2292 ms | 1928 ms | −13 % | −27 % | −16 % |
| Processor time used by the start | 3.38 s | 4.89 s | 4.78 s | +45 % | +41 % | −2 % |
| Processor, idle | 0.015 % | 0.053 % | 0.038 % | +253 % | +153 % | −28 % |
| Graphics card, idle | 0 % | 0 % | 0 % | | | |
| Graphics memory | 104 MiB | 65 MiB | 67 MiB | −37 % | −35 % | +3 % |
| Processes | 2 | 7 | 7 | | | |
| Memory, private working set | 146 MiB | 159 MiB | 136 MiB | +9 % | −7 % | −15 % |
| Memory, private bytes | 254 MiB | 289 MiB | 268 MiB | +14 % | +6 % | −7 % |
| Memory, working sets added up | 356 MiB | 499 MiB | 446 MiB | +40 % | +25 % | −11 % |
| Minimized: processor | 0.015 % | 0.023 % | 0.030 % | +53 % | +100 % | +30 % |
| Minimized: private working set | 142 MiB | 150 MiB | 126 MiB | +6 % | −11 % | −16 % |
| Time to close | 204 ms | 388 ms | 349 ms | +90 % | +71 % | −10 % |

Later starts, which is what players see every day:

| | A | B | C | B to A | C to A | C to B |
|---|---:|---:|---:|---:|---:|---:|
| Window visible | 1832 ms | 1559 ms | 827 ms | −15 % | −55 % | −47 % |
| Library usable | 2071 ms | 1756 ms | 1247 ms | −15 % | −40 % | −29 % |
| Processor time used by the start | 3.16 s | 3.55 s | 3.28 s | +12 % | +4 % | −8 % |
| Processor, idle | 0.022 % | 0.045 % | 0.056 % | +105 % | +155 % | +24 % |
| Memory, private working set | 147 MiB | 155 MiB | 131 MiB | +5 % | −11 % | −16 % |
| Memory, private bytes | 252 MiB | 283 MiB | 266 MiB | +12 % | +5 % | −6 % |
| Memory, working sets added up | 359 MiB | 501 MiB | 444 MiB | +39 % | +24 % | −11 % |
| Time to close | 164 ms | 349 ms | 328 ms | +113 % | +100 % | −6 % |

The idle processor values are a few hundredths of a percent of the whole computer. Their differences are close to what can be measured at all.

## Size

| | 3.5.0 | 4.0.0 | |
|---|---:|---:|---:|
| Installed | 287.5 MiB | 49.1 MiB | −83 % |
| Setup | 95.7 MiB | 16.2 MiB | −83 % |

The 4.0.0 figure includes 1.8 MiB of Microsoft runtime files that the measured 3.5.0 folder lacked. WebView2 itself is not counted: it is part of Windows 11 and shared by all programs.

## With few and many instances

First start with a new data folder, medians of 3 runs, builds taking turns.

Window visible:

| Instances | A | B | C | B to A | C to A | C to B |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1697 ms | 1426 ms | 854 ms | −16 % | −50 % | −40 % |
| 10 | 1914 ms | 1627 ms | 820 ms | −15 % | −57 % | −50 % |
| 100 | 3264 ms | 2894 ms | 2102 ms | −11 % | −36 % | −27 % |
| 250 | 5547 ms | 5354 ms | 4576 ms | −3 % | −18 % | −15 % |
| 500 | 10376 ms | 10108 ms | 9403 ms | −3 % | −9 % | −7 % |

Library usable:

| Instances | A | B | C | B to A | C to A | C to B |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 1914 ms | 1586 ms | 1254 ms | −17 % | −34 % | −21 % |
| 10 | 2123 ms | 1817 ms | 1251 ms | −14 % | −41 % | −31 % |
| 100 | 3532 ms | 3115 ms | 2517 ms | −12 % | −29 % | −19 % |
| 250 | 5912 ms | 5656 ms | 4991 ms | −4 % | −16 % | −12 % |
| 500 | 10955 ms | 10615 ms | 10080 ms | −3 % | −8 % | −5 % |

Memory, private working set:

| Instances | A | B | C | B to A | C to A | C to B |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 130 MiB | 143 MiB | 104 MiB | +10 % | −20 % | −27 % |
| 10 | 136 MiB | 149 MiB | 117 MiB | +9 % | −14 % | −21 % |
| 100 | 163 MiB | 171 MiB | 152 MiB | +5 % | −6 % | −11 % |
| 250 | 207 MiB | 209 MiB | 202 MiB | +1 % | −2 % | −3 % |
| 500 | 270 MiB | 272 MiB | 278 MiB | +1 % | +3 % | +3 % |

Library usable on later starts, medians of 3 runs, without B:

| Instances | A | C | C to A |
|---:|---:|---:|---:|
| 100 | 2260 ms | 1428 ms | −37 % |
| 500 | 5291 ms | 4396 ms | −17 % |

The launcher reads every instance before it shows its window, about 7 ms for each on later starts and longer the first time. That code is the same in all three builds, so the head start of 4.0.0 shrinks as the library grows. The window never shows an empty library while instances are still being read.

## In the page

One run each, measured inside the page from the input to the next drawn frame. Medians, except where noted. In A and B "open" selects the instance in the list; in C it opens the instance's page.

| | A, 100 | B, 100 | C, 100 | A, 500 | B, 500 | C, 500 |
|---|---:|---:|---:|---:|---:|---:|
| Search: typing | 7 ms | 4 ms | 10 ms | 20 ms | 10 ms | 25 ms |
| Search: clearing it | 38 ms | 16 ms | 37 ms | 191 ms | 75 ms | 186 ms |
| Open an instance | 66 ms | 61 ms | 10 ms | 266 ms | 103 ms | 29 ms |
| Scrolling: median frame | 16.7 ms | 7.0 ms | 7.0 ms | 16.7 ms | 7.0 ms | 7.0 ms |
| Scrolling: longest frame | 16.8 ms | 14.4 ms | 14.2 ms | 16.8 ms | 14.2 ms | 55.3 ms |

Qt WebEngine draws 60 frames per second here, WebView2 follows the display's 144.

Memory does not grow with use: three rounds of 72 page changes with searching and scrolling left the page at 5.1, 5.7, 5.8 and 5.9 MiB and the launcher's own process at 42 to 43 MiB.

## What got worse, and why

- **Processor time on the first start (+41 %).** WebView2 creates its browser profile once. Later starts cost about the same as 3.5.0.
- **Processes (2 to 7) and shared memory.** WebView2 keeps its browser, graphics, network, storage, crash and page processes apart. Adding up working sets counts the browser's code once for each of them, although it is in memory once.
- **Private bytes (+5 to +6 %).** The same separation. This counts memory the processes have reserved, whether it is in RAM or not; what is in RAM is below 3.5.0.
- **Closing (+0.15 s).** The time runs until the last process has ended, and there are seven to end instead of two.
- **Clearing a search with hundreds of instances** redraws every card, and the new cards are larger than the old rows. With 100 instances it takes two to six frames, with 500 it is noticeable. A list that draws only the visible cards would solve it, at the cost of keyboard and screen reader behaviour that works today.

## Not measured

- Time until a cover appears, apart from the start as a whole.
- Peak memory during downloads and imports.
- Starts with thousands of instances.
- Computers with slow disks, little memory, or no graphics card.

## Repeating it

```powershell
python scripts/bench-launcher.py --exe <folder>/awakelauncher.exe --out <results> --counts 50 --runs 5 --minimized
```

Add `--warm` for later starts. Every run uses its own disposable data folder, no account and a proxy that leads nowhere, and only the launcher's own processes are measured. The times run from starting the program to the lines "Main window shown" and "Awake frontend ready" in its log. The computer has 16 logical processors, Windows 11, and a 144 Hz display at 100 % scaling.
