# SPDX-License-Identifier: GPL-3.0-only
"""Measure an installed Awake Launcher build on synthetic instances (Windows only).

Every run uses a fresh data folder passed with --dir, a dead local proxy, and no
accounts, so a benchmark can never read or write a real launcher profile.
Only the launcher this script starts, and the children of that process, are measured or closed.

  python scripts/bench-launcher.py --exe W:/install-350/awakelauncher.exe --out bench/A --counts 50 --runs 5
"""
import argparse
import ctypes as C
import json
import re
import shutil
import statistics
import subprocess
import time
from ctypes import wintypes as W
from pathlib import Path

k32 = C.WinDLL("kernel32", use_last_error=True)
psapi = C.WinDLL("psapi")
user32 = C.WinDLL("user32")
k32.OpenProcess.restype = W.HANDLE
k32.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
k32.CloseHandle.argtypes = [W.HANDLE]
k32.CreateToolhelp32Snapshot.restype = W.HANDLE
k32.GetProcessTimes.argtypes = [W.HANDLE] + [C.POINTER(C.c_ulonglong)] * 4
psapi.GetProcessMemoryInfo.argtypes = [W.HANDLE, C.c_void_p, W.DWORD]
CORES = C.c_int(k32.GetActiveProcessorCount(0xFFFF)).value


class Entry(C.Structure):
    _fields_ = [("dwSize", W.DWORD), ("cntUsage", W.DWORD), ("pid", W.DWORD), ("heap", C.c_void_p), ("module", W.DWORD),
                ("threads", W.DWORD), ("ppid", W.DWORD), ("pri", C.c_long), ("flags", W.DWORD), ("exe", W.WCHAR * 260)]


class Memory(C.Structure):  # PROCESS_MEMORY_COUNTERS_EX2
    _fields_ = [("cb", W.DWORD), ("faults", W.DWORD), ("peakWs", C.c_size_t), ("ws", C.c_size_t), ("a", C.c_size_t), ("b", C.c_size_t),
                ("c", C.c_size_t), ("d", C.c_size_t), ("pagefile", C.c_size_t), ("peakPagefile", C.c_size_t), ("private", C.c_size_t),
                ("privateWs", C.c_size_t), ("sharedCommit", C.c_ulonglong)]


def processes():
    snapshot = k32.CreateToolhelp32Snapshot(2, 0)
    entry, found = Entry(dwSize=C.sizeof(Entry)), {}
    more = k32.Process32FirstW(W.HANDLE(snapshot), C.byref(entry))
    while more:
        found[entry.pid] = (entry.ppid, entry.exe)
        more = k32.Process32NextW(W.HANDLE(snapshot), C.byref(entry))
    k32.CloseHandle(snapshot)
    return found


def sample(pid):
    handle = k32.OpenProcess(0x1000, False, pid)
    if not handle:
        return None
    memory, times = Memory(cb=C.sizeof(Memory)), [C.c_ulonglong() for _ in range(4)]
    ok = psapi.GetProcessMemoryInfo(handle, C.byref(memory), C.sizeof(memory)) and k32.GetProcessTimes(handle, *map(C.byref, times))
    k32.CloseHandle(handle)
    if times[1].value:  # exited; the object only survives because someone still holds a handle
        return None
    return ok and {"created": times[0].value, "cpu": (times[2].value + times[3].value) / 1e7, "ws": memory.ws, "private": memory.private,
                   "privateWs": memory.privateWs}


def tree(root):
    """The launcher plus its descendants. A child must be younger than its parent, which rejects reused process ids."""
    table, result, queue = processes(), {}, [root]
    while queue:
        pid = queue.pop()
        data = sample(pid)
        if not data:
            continue
        result[pid] = {**data, "exe": table.get(pid, (0, "?"))[1]}
        queue += [child for child, (parent, _) in table.items()
                  if parent == pid and child not in result and (sample(child) or {"created": 0})["created"] >= data["created"]]
    return result


def window(pid):
    found = []

    @C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def visit(hwnd, _):
        owner, box = W.DWORD(), W.RECT()
        user32.GetWindowThreadProcessId(hwnd, C.byref(owner))
        user32.GetWindowRect(hwnd, C.byref(box))
        if owner.value == pid and user32.IsWindowVisible(hwnd) and not user32.GetWindow(hwnd, 4):
            found.append(((box.right - box.left) * (box.bottom - box.top), hwnd))
        return True

    user32.EnumWindows(visit, 0)
    return max(found)[1] if found else None


def gpu(pids, seconds):
    """Mean GPU engine utilisation (the busiest engine type, as Task Manager shows it) and GPU memory."""
    script = ("$e=@(Get-Counter '\\GPU Engine(*)\\Utilization Percentage','\\GPU Process Memory(*)\\Dedicated Usage' -SampleInterval 1 "
              f"-MaxSamples {seconds} -ErrorAction SilentlyContinue);"
              "$e|%{$i=$_.Timestamp.Ticks;$_.CounterSamples|?{$_.InstanceName -match '^pid_(" + "|".join(map(str, pids)) + ")_'}|"
              "%{\"$i|$($_.InstanceName)|$($_.CookedValue)\"}}")
    text = subprocess.run(["powershell", "-NoProfile", "-Command", script], capture_output=True, text=True).stdout
    engines, memory = {}, {}
    for stamp, name, value in re.findall(r"^(\d+)\|(\S+)\|([\d.,Ee+-]+)\s*$", text, re.M):
        kind = re.search(r"engtype_(.+)$", name)
        target = engines if kind else memory
        key = (stamp, kind.group(1) if kind else "")
        target[key] = target.get(key, 0) + float(value.replace(",", "."))
    kinds = {k for _, k in engines}
    busiest = max((sum(v for (_, k), v in engines.items() if k == kind) / seconds for kind in kinds), default=0.0)
    return round(busiest, 3), round(max(memory.values(), default=0) / 2**20, 1)


def idle(root, seconds):
    before, start = tree(root), time.perf_counter()
    gpu_percent, gpu_memory = gpu(before, seconds)
    elapsed, after = time.perf_counter() - start, tree(root)
    cpu = sum(p["cpu"] - before.get(pid, {"cpu": 0})["cpu"] for pid, p in after.items())
    total = lambda key: round(sum(p[key] for p in after.values()) / 2**20, 1)
    return {"cpuPercent": round(100 * cpu / elapsed / CORES, 3), "gpuPercent": gpu_percent, "gpuMemoryMiB": gpu_memory, "processes": len(after),
            "privateWorkingSetMiB": total("privateWs"), "privateBytesMiB": total("private"), "workingSetSumMiB": total("ws"),
            "byProcess": sorted(([p["exe"], round(p["privateWs"] / 2**20, 1)] for p in after.values()), key=lambda x: -x[1])}


def fixture(data, count, image):
    """Synthetic profile: varied names, groups, playtime, and a screenshot in every second instance."""
    (data / "awakelauncher.cfg").write_text(
        "[General]\nConfigVersion=1.3\nLanguage=en_US\nIconTheme=pe_dark\nIgnoreJavaWizard=true\nAutomaticJavaDownload=true\n"
        "AutomaticJavaSwitch=true\nUserAskedAboutAutomaticJavaDownload=true\nAutoUpdate=false\nProxyType=HTTP\nProxyAddr=127.0.0.1\nProxyPort=9\n")
    loaders = [("net.fabricmc.fabric-loader", "0.16.14"), ("net.neoforged", "21.1.180"), ("net.minecraftforge", "47.4.0"), None]
    versions, groups = ["1.21.8", "1.21.1", "1.20.1", "1.19.2"], {}
    for index in range(count):
        name, folder = f"Fixture Pack {index + 1:03}", data / "instances" / f"fixture-{index + 1:03}"
        (folder / "minecraft").mkdir(parents=True)
        components = [{"uid": "net.minecraft", "version": versions[index % 4], "important": True}]
        if loaders[index % 4]:
            components.append(dict(zip(("uid", "version"), loaders[index % 4])))
        (folder / "mmc-pack.json").write_text(json.dumps({"formatVersion": 1, "components": components}))
        (folder / "instance.cfg").write_text(
            f"[General]\nConfigVersion=1.3\nInstanceType=OneSix\nname={name}\niconKey=grass\ntotalTimePlayed={index * 977 % 90000}\n"
            f"lastLaunchTime={1790000000000 - index * 86400000 if index % 3 else 0}\n")
        if index % 2 == 0:
            (folder / "minecraft" / "screenshots").mkdir()
            shutil.copy(image, folder / "minecraft" / "screenshots" / "2026-01-01_12.00.00.png")
        if index % 5 < 3:
            groups.setdefault(f"Group {index % 5 + 1}", {"hidden": False, "instances": []})["instances"].append(folder.name)
    (data / "instances").mkdir(exist_ok=True)
    (data / "instances" / "instgroups.json").write_text(json.dumps({"formatVersion": "1", "groups": groups}))


def screenshot(path):
    from PIL import Image, ImageFilter
    noise = Image.effect_noise((480, 270), 90).resize((1920, 1080)).filter(ImageFilter.GaussianBlur(3))
    Image.merge("RGB", (noise, noise.rotate(180), Image.linear_gradient("L").resize((1920, 1080)))).save(path)


def wait_exit(pids, limit):
    start = time.perf_counter()
    while time.perf_counter() - start < limit:
        alive = [p for p, created in pids.items() if (sample(p) or {}).get("created") == created]
        if not alive:
            return round((time.perf_counter() - start) * 1000), []
        time.sleep(0.02)
    return None, alive


def start(exe, data, row):
    # The markers must come from this start, not from an earlier one.
    shutil.rmtree(data / "logs", ignore_errors=True)
    began = time.perf_counter()
    process = subprocess.Popen([str(Path(exe).resolve()), "--dir", str(data)], cwd=data)
    markers = {"windowMs": "Main window shown.", "readyMs": "Awake frontend ready"}
    while markers and time.perf_counter() - began < 60:
        if process.poll() is not None:
            raise RuntimeError(f"launcher exited early with {process.returncode}, see {data}")
        text = "".join(p.read_text("utf-8", "replace") for p in (data / "logs").glob("*-0.log"))
        for key in [k for k, marker in markers.items() if marker in text]:
            row[key] = round((time.perf_counter() - began) * 1000)
            del markers[key]
        time.sleep(0.01)
    if markers:
        process.kill()
        raise RuntimeError(f"no {list(markers)} marker within 60 s, see {data}")
    return process


def stop(process, row):
    pids = {pid: p["created"] for pid, p in tree(process.pid).items()}
    user32.PostMessageW(window(process.pid), 0x10, 0, 0)
    row["exitMs"], row["leftover"] = wait_exit(pids, 20)
    row["exitCode"] = None if row["leftover"] is None or process.pid in row["leftover"] else process.wait(5)


def run(args, count, index, image):
    data = Path(args.out).resolve() / f"data-{count}-{index}-{time.time_ns()}"
    data.mkdir(parents=True)
    fixture(data, count, image)
    row = {"instances": count, "run": index}
    if args.warm:
        # The first start also pays for antivirus scans of the new files, which players do not see again.
        first = start(args.exe, data, {})
        time.sleep(3)
        stop(first, {})
    process = start(args.exe, data, row)
    try:
        time.sleep(args.settle)
        row["startupCpuSeconds"] = round(sum(p["cpu"] for p in tree(process.pid).values()), 2)
        row["idle"] = idle(process.pid, args.seconds)
        if args.minimized:
            hwnd = window(process.pid)
            user32.ShowWindow(hwnd, 6)
            time.sleep(args.settle)
            row["minimized"] = idle(process.pid, args.seconds)
            user32.ShowWindow(hwnd, 9)
            time.sleep(1)
        stop(process, row)
    finally:
        if process.poll() is None:
            process.kill()
    if not args.keep:
        shutil.rmtree(data, ignore_errors=True)
    return row


def flatten(row, prefix=""):
    for key, value in row.items():
        if isinstance(value, dict):
            yield from flatten(value, f"{prefix}{key}.")
        elif isinstance(value, (int, float)) and key not in ("instances", "run"):
            yield prefix + key, value


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--counts", default="50")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--settle", type=float, default=8)
    parser.add_argument("--seconds", type=int, default=10)
    parser.add_argument("--minimized", action="store_true")
    parser.add_argument("--warm", action="store_true", help="measure the second start on the same data")
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    image = out / "screenshot.png"
    screenshot(image)
    package = [p.stat().st_size for p in Path(args.exe).resolve().parent.rglob("*") if p.is_file()]
    report = {"exe": args.exe, "packageMiB": round(sum(package) / 2**20, 1), "packageFiles": len(package), "cores": CORES, "rows": [], "median": {}}
    for count in map(int, args.counts.split(",")):
        rows = [run(args, count, index + 1, image) for index in range(args.runs)]
        report["rows"] += rows
        values = {}
        for row in rows:
            for key, value in flatten(row):
                values.setdefault(key, []).append(value)
        report["median"][count] = {key: round(statistics.median(v), 3) for key, v in values.items()}
        print(count, json.dumps(report["median"][count]), flush=True)
        (out / "report.json").write_text(json.dumps(report, indent=1))


if __name__ == "__main__":
    main()
