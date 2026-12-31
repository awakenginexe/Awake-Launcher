# SPDX-License-Identifier: GPL-3.0-only
"""Check that an upgrade, a restart, a crash, and a rollback leave player data alone (Windows only).

An older installed launcher first writes a disposable profile. The new one is then started on it several times, and every file
that belongs to the player is compared by hash. Like bench-launcher.py, this only ever uses profiles it created itself.

  python scripts/check-data-safety.py --old W:/install-350/awakelauncher.exe --new W:/install/awakelauncher.exe --out check
"""
import argparse
import hashlib
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

spec = importlib.util.spec_from_file_location("bench", Path(__file__).with_name("bench-launcher.py"))
bench = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bench)

# Rebuilt by the launcher at any time; nothing here belongs to the player.
DISPOSABLE = {"cache", "logs", "webview2", "meta", "metacache", "translations", "awake_update.cfg", "qtwebengine"}
# Window state and first-run notes that every start may write.
VOLATILE = {"MainWindowGeometry", "MainWindowState", "ConfigVersion"}
failures = []


def check(ok, what, detail=""):
    print(("ok     " if ok else "FAILED ") + what + (f"\n         {detail}" if not ok and detail else ""))
    if not ok:
        failures.append(what)


def inventory(root):
    """Hash of every player file, without following links out of the profile."""
    found = {}
    for folder, folders, files in os.walk(root):
        relative = Path(folder).relative_to(root)
        if relative == Path("."):
            folders[:] = [f for f in folders if f not in DISPOSABLE]
            files = [f for f in files if f not in DISPOSABLE and f != "awakelauncher.cfg"]
        found.update({str(relative / f) + "/": "folder" for f in folders})
        for name in files:
            found[str(relative / name)] = hashlib.sha256((Path(folder) / name).read_bytes()).hexdigest()
    return found


def settings(data):
    pairs = (line.split("=", 1) for line in (data / "awakelauncher.cfg").read_text("utf-8").splitlines() if "=" in line)
    return {key: value for key, value in pairs if key not in VOLATILE}


def difference(before, after):
    changed = [f"changed {k}" for k in before if k in after and before[k] != after[k]]
    return "; ".join([f"lost {k}" for k in before if k not in after] + changed + [f"new {k}" for k in after if k not in before])[:900]


def close_dialogs(pid):
    """Close any visible owned warning dialog (e.g. missing-folder notice) before closing the main window."""
    found = []
    @bench.C.WINFUNCTYPE(bench.W.BOOL, bench.W.HWND, bench.W.LPARAM)
    def visit_wnd(hwnd, _):
        owner = bench.W.DWORD()
        bench.user32.GetWindowThreadProcessId(hwnd, bench.C.byref(owner))
        if owner.value == pid and bench.user32.IsWindowVisible(hwnd) and bench.user32.GetWindow(hwnd, 4):
            found.append(hwnd)
        return True
    bench.user32.EnumWindows(visit_wnd, 0)
    for hwnd in found:
        bench.user32.PostMessageW(hwnd, 0x10, 0, 0)
    if found:
        time.sleep(0.2)


def visit(exe, data, seconds=2.0):
    row = {}
    process = bench.start(exe, data, row)
    time.sleep(seconds)
    close_dialogs(process.pid)
    bench.stop(process, row)
    if row["exitCode"] != 0 or row["leftover"]:
        check(False, "launcher closes cleanly", str(row))
    return "".join(p.read_text("utf-8", "replace") for p in (data / "logs").glob("*-0.log"))


def fixture(data, image, instances):
    """What years of use leave behind: odd names, overrides, packs, worlds, links, and damaged instances."""
    bench.fixture(data, 6, image)
    shutil.move(data / "instances", instances) if instances != data / "instances" else None
    (data / "icons").mkdir(exist_ok=True)
    shutil.copy(image, data / "icons" / "my icon.png")
    (data / "accounts.json").write_text(json.dumps({"formatVersion": 3, "accounts": [
        {"type": "Offline", "active": True, "profile": {"id": "0" * 32, "name": "Fixture", "skin": {"id": "", "url": "", "variant": ""}, "capes": []},
         "entitlement": {"canPlayMinecraft": True, "ownsMinecraft": True}, "ygg": {"extra": {"clientToken": "fixture", "userName": "Fixture"}, "iat": 1, "token": "0"}}]}))
    with open(data / "awakelauncher.cfg", "a", encoding="utf-8") as config:
        config.write("JvmArgs=-Dfixture=1\nMaxMemAlloc=5120\nCloseAfterLaunch=true\nAwakePinnedInstances=fixture-002\nInstSortMode=LastLaunch\n")
        if instances != data / "instances":
            config.write(f"InstanceDir={instances.as_posix()}\n")

    def instance(folder, config, components='{"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.20.1","important":true}]}'):
        target = instances / folder
        (target / "minecraft").mkdir(parents=True)
        if config is not None:
            (target / "instance.cfg").write_bytes(config if isinstance(config, bytes) else config.encode())
        if components is not None:
            (target / "mmc-pack.json").write_text(components, "utf-8")
        return target

    base = "[General]\nConfigVersion=1.3\nInstanceType=OneSix\n"
    lived = instance("Café ไทย 整合包 (v1.0)", base + "name=Caf\\xe9 \\x0e44\\x0e17\\x0e22\niconKey=my icon\nnotes=Keep me\nOverrideMemory=true\nMaxMemAlloc=6144\nlinkedInstances=[]\n")
    for path, content in {"saves/My World/level.dat": b"\x0a\x00\x00", "options.txt": b"fov:0.5\n", "mods/example mod.jar": b"PK\x05\x06" + bytes(18),
                          "screenshots/broken.png": b"\x89PNG\r\n\x1a\nnope", "screenshots/empty.png": b"", "config/a.toml": "ก=1\n".encode()}.items():
        (lived / "minecraft" / path).parent.mkdir(parents=True, exist_ok=True)
        (lived / "minecraft" / path).write_bytes(content)
    os.chmod(lived / "minecraft" / "options.txt", 0o444)
    instance("pack", base + "name=Pack\nManagedPack=true\nManagedPackType=modrinth\nManagedPackID=AABBCCDD\nManagedPackName=Fixture\nManagedPackVersionID=11223344\nManagedPackVersionName=1.0\n")
    instance("damaged settings", b"\x00\xff\xfe garbage \x00" * 40)
    instance("empty settings", "")
    instance("damaged components", base + "name=Damaged components\n", '{"formatVersion":1,"compo')
    instance("no components", base + "name=No components\n", None)
    instance("not an instance", None, None)
    outside = data.parent / (data.name + " elsewhere")
    (outside / "minecraft").mkdir(parents=True)
    (outside / "instance.cfg").write_text(base + "name=Linked\n")
    (outside / "mmc-pack.json").write_text('{"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.20.1","important":true}]}')
    subprocess.run(["cmd", "/c", "mklink", "/J", str(instances / "linked"), str(outside)], check=True, capture_output=True)
    return outside


def scenario(name, args, image, external):
    print(f"-- {name}")
    data = Path(args.out).resolve() / f"{name} {time.time_ns()}"
    data.mkdir(parents=True)
    instances = data.parent / (data.name + " games ไทย") if external else data / "instances"
    outside = fixture(data, image, instances)
    everything = lambda: {**inventory(data), **{f"games/{k}": v for k, v in (inventory(instances) if external else {}).items()},
                          **{f"outside/{k}": v for k, v in inventory(outside).items()}}
    loaded = lambda log: log.count("Loaded instance")

    old_log = visit(args.old, data)
    before, config = everything(), settings(data)
    new_log = visit(args.new, data)
    after = everything()
    check(before == after, f"upgrade leaves all {len(before)} player files and folders unchanged", difference(before, after))
    now = settings(data)
    lost = {k: v for k, v in config.items() if now.get(k) != v}
    check(not lost, "upgrade keeps every launcher setting", str(lost))
    check(loaded(new_log) == loaded(old_log) > 0, "both versions find the same instances", f"{loaded(old_log)} then {loaded(new_log)}")

    visit(args.new, data)
    check(everything() == before, "a restart changes nothing", difference(before, everything()))

    for number, moment in enumerate((0.15, 0.4, 0.8, 1.2, 1.8)):
        process = subprocess.Popen([str(Path(args.new).resolve()), "--dir", str(data)], cwd=data)
        time.sleep(moment)
        family = bench.tree(process.pid)
        process.kill()
        bench.wait_exit({pid: p["created"] for pid, p in family.items()}, 10)
    check(everything() == before, "being killed while starting changes nothing", difference(before, everything()))

    covers = data / "cache" / "awake-covers"
    for number, file in enumerate(sorted(covers.glob("**/*.webp"))):
        file.write_bytes((b"", b"garbage", file.read_bytes()[:100])[number % 3])
    check(any(covers.glob("**/*.webp")), "covers were cached")
    visit(args.new, data)
    check(everything() == before, "a damaged cover cache is harmless", difference(before, everything()))
    shutil.rmtree(covers)
    covers.write_bytes(b"in the way")
    visit(args.new, data)
    check(everything() == before, "a cache that cannot be written is harmless", difference(before, everything()))
    covers.unlink()

    away = instances.with_name(instances.name + " away")
    os.rename(instances, away)
    visit(args.new, data)
    if instances.exists():
        check(not any(p.is_dir() for p in instances.iterdir()), "nothing is made up while the instance folder is away", str(list(instances.iterdir())))
        shutil.rmtree(instances)
    os.rename(away, instances)
    log = visit(args.new, data)
    check(everything() == before, "an instance folder that was away for one start comes back whole", difference(before, everything()))
    check(loaded(log) == loaded(old_log), "its instances are listed again", str(loaded(log)))

    log = visit(args.old, data)
    check(everything() == before, "rolling back to the old version leaves every player file unchanged", difference(before, everything()))
    check(loaded(log) == loaded(old_log), "the old version still finds every instance", str(loaded(log)))

    groups = data / "instgroups.json"
    broken = groups.read_bytes()[:40]
    groups.write_bytes(broken)
    visit(args.new, data)
    kept = [p.name for p in data.glob("instgroups.json*") if p.read_bytes() == broken]
    check(bool(kept), "an unreadable group file is not overwritten", groups.read_text("utf-8", "replace")[:200])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--old", required=True)
    parser.add_argument("--new", required=True)
    parser.add_argument("--out", required=True, help="folder for the disposable profiles")
    parser.add_argument("--scenario", choices=["portable", "external"], action="append")
    args = parser.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for name in args.scenario or ["portable", "external"]:
        image = out / f"{name}.png"
        bench.screenshot(image)
        scenario(name, args, image, name == "external")
    print(f"{len(failures)} failed" if failures else "all passed")
    sys.exit(bool(failures))


if __name__ == "__main__":
    main()
