"""Run the stock krkrz/kag3 template and a two-route bookmark round trip."""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from pathlib import Path
from uuid import uuid4

from run import read_text

TESTS = Path(__file__).resolve().parent
# Hash the unpacked data tree so archive metadata does not affect the baseline.
REVISION = "1f3ab309106d210e3169bbbe0fb4e066ae463b42"
DATA_SHA256 = "8c3539e224f04b11834552acd3708d55800c038b6bbf01eb1af6956b391e1f22"


def data_hash(folder):
    names = sorted(p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file())
    digest = hashlib.sha256()
    for name in names:
        digest.update(name.encode("utf-8") + b"\0")
        digest.update(hashlib.sha256((folder / name).read_bytes()).digest())
    return digest.hexdigest()


def run(exe, game, dest, saves, *, case=None, harness="harness_kag3.tjs", disk_audio=False,
        timeout=20, renderer="software"):
    case = case or dest.name
    dest.mkdir(exist_ok=dest == saves)
    saves.mkdir(exist_ok=True)
    if (dest / "state.txt").exists():
        raise RuntimeError(f"stale state in {dest}")
    cmd = [
        sys.executable, "-B", str(TESTS / "run.py"), "--exe", str(exe),
        "--game", str(game), "--harness", str(TESTS / harness),
        "--window", "640x480", "--renderer", renderer, "--dump-last", "--out", str(dest),
        "--frames", "200000", "--timeout", str(timeout), "--arg", f"kag-case={case}",
        "--arg", f"save-dir={saves.as_posix()}",
    ]
    if renderer == "software":
        cmd.append("--dummy")
    env = os.environ.copy()
    if disk_audio:
        cmd.append("--nosound")
        env.update(SDL_AUDIO_DRIVER="disk", SDL_AUDIO_DISK_OUTPUT_FILE=str(dest / "audio.raw"))
    with (dest / "runner.log").open("wb") as log:
        result = subprocess.run(cmd, env=env, stdout=log, stderr=subprocess.STDOUT)
    verify(dest, case, result.returncode)


def verify(dest, case, code):
    state = dest / "state.txt"
    report = read_text(state) if state.is_file() else ""
    print(report.rstrip(), flush=True)
    if code or not report.rstrip().endswith(f"\nDONE {case}"):
        raise RuntimeError(f"{case} failed (exit={code}), see reports in {dest}")


def snapshot(slot):
    return slot.stat().st_mtime_ns, hashlib.sha256(slot.read_bytes()).hexdigest()


# Official 1.4.0r2 portable release. Stage only these three files to avoid
# unrelated patches, plugins and configuration next to the supplied executable.
KRKRZ = {
    "tvpwin64.exe": "7def704da321326a2a072a3180f88d3eb7313ac1668279c5e847c730496afcd3",
    "plugin64/KAGParser.dll": "291d9d9832caef79a7d8153320543e2bf788f7f201718378f3088875c535ddd5",
    "plugin64/menu.dll": "a41b479e05e651512056a2fe43eb2d375b49ebed4847de77c41f19e9499f40e6",
}


def stage_krkrz(source, dest):
    for name, expected in KRKRZ.items():
        path = source / name
        content = path.read_bytes() if path.is_file() else b""
        if hashlib.sha256(content).hexdigest() != expected:
            raise ValueError(f"expected krkrz 1.4.0r2 file: {path}")
        target = dest / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(content)
    return dest / "tvpwin64.exe"


def trace(dest):
    steps = [line for line in read_text(dest / "state.txt").splitlines()
             if line.startswith(("first.ks ", "route="))]
    if not steps:
        raise RuntimeError(f"empty scenario trace in {dest}")
    return steps


def run_krkrz(exe, game, dest, case, baseline=None, *, timeout=20):
    dest.mkdir(exist_ok=True)
    if (dest / "state.txt").exists():
        raise RuntimeError(f"stale state in {dest}")
    cmd = [str(exe), str(game), f"-datapath={dest}", f"-kag-case={case}",
           "-logoutput=yes", "-logerror=yes", "-debugwin=no"]
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = subprocess.SW_HIDE
    print(f"Kirikiri Z {dest}", flush=True)
    # Z writes a legacy code page. Keep it separate from UTF-8 paths and status.
    with (dest / "runner.log").open("w", encoding="utf-8") as log, (dest / "console.log").open("wb") as console:
        print(subprocess.list2cmdline(cmd), file=log, flush=True)
        result = subprocess.run(cmd, cwd=exe.parent, startupinfo=startup, timeout=timeout,
                                stdout=console, stderr=subprocess.STDOUT)
        print(f"exit={result.returncode}", file=log)
    verify(dest, case, result.returncode)
    if baseline is not None and trace(dest) != trace(baseline / case):
        raise RuntimeError(f"scenario trace differs from SDL3 in {dest}")


def copy_slot(source, dest):
    # Transfer only the bookmark, never system variables or the previous report.
    dest.mkdir()
    slot = dest / "data0.kdt"
    shutil.copyfile(source, slot)
    if source.read_bytes() != slot.read_bytes():
        raise RuntimeError(f"bookmark copy differs in {dest}")
    return slot


def compare_krkrz(root, exe, zexe, data):
    ref = root / "krkrz"
    game = ref / "game"
    shutil.copytree(data, game)
    shutil.copyfile(TESTS / "harness_krkrz.tjs", game / "AfterInit.tjs")
    run_krkrz(zexe, game, ref / "template", "template", root)
    for name in ("first.ks", "station.ks"):
        shutil.copyfile(root / "game/scenario" / name, game / "scenario" / name)
    run_krkrz(zexe, game, ref / "save", "save", root)
    zslot = ref / "save/data0.kdt"
    sdl_slot = root / "saves/data0.kdt"
    for source, name in ((zslot, "load"), (sdl_slot, "from-sdl")):
        slot = copy_slot(source, ref / name)
        before = snapshot(slot)
        run_krkrz(zexe, game, ref / name, "load", root)
        if snapshot(slot) != before:
            raise RuntimeError(f"reference load modified {slot}")

    dest = root / "from-krkrz"
    slot = copy_slot(zslot, dest)
    before = snapshot(slot)
    run(exe, root / "game", dest / "load", dest)
    if snapshot(slot) != before:
        raise RuntimeError(f"SDL3 load modified {slot}")
    if trace(dest / "load") != trace(root / "load"):
        raise RuntimeError("SDL3 scenario trace changed with Kirikiri Z bookmark")
    for shot in ("choice.png", "ending.png"):
        if (dest / "load" / shot).read_bytes() != (root / "load" / shot).read_bytes():
            raise RuntimeError(f"SDL3 {shot} changed with Kirikiri Z bookmark")
    print(f"PASS Kirikiri Z and both bookmark directions, Z slot 0 SHA256 {before[1]}")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True, help=f"unmodified krkrz/kag3@{REVISION} data/")
    parser.add_argument("--out", type=Path, default=TESTS.parent / "out")
    parser.add_argument("--krkrz", type=Path, help="also test both bookmark directions with the Windows 1.4.0r2 folder")
    args = parser.parse_args()
    if args.krkrz and sys.platform != "win32":
        parser.error("--krkrz requires Windows")
    root = args.out.resolve() / f"kag3-{uuid4().hex}"
    if args.data.resolve() in root.parents:
        parser.error("--out must be outside the template data directory")
    if data_hash(args.data) != DATA_SHA256:
        parser.error(f"expected unmodified data/ from krkrz/kag3@{REVISION}")
    root.mkdir(parents=True)
    print(root, flush=True)
    if args.krkrz:
        try:
            zexe = stage_krkrz(args.krkrz, root / "krkrz/runtime")
        except ValueError as exc:
            parser.error(str(exc))
    game = root / "game"
    shutil.copytree(args.data, game)
    run(args.exe, game, root / "template", root / "template-saves")

    for name in ("first.ks", "station.ks"):
        shutil.copyfile(TESTS / "kag3" / name, game / "scenario" / name)
    saves = root / "saves"
    slot = saves / "data0.kdt"
    run(args.exe, game, root / "save", saves)
    before = snapshot(slot)
    run(args.exe, game, root / "load", saves)
    if before != snapshot(slot):
        raise RuntimeError("loading modified slot 0")
    choice = (root / "save/choice.png").read_bytes()
    if choice != (root / "load/choice.png").read_bytes():
        raise RuntimeError("choice frame changed after loading")
    shots = ("template/greeting", "save/opening", "save/choice", "save/ending", "load/before-load", "load/ending")
    frames = set()
    for shot in shots:
        image = (root / f"{shot}.png").read_bytes()
        if not image or image in frames:
            raise RuntimeError(f"empty or repeated frame at {shot}")
        frames.add(image)
    print(f"PASS KAG3 template and bookmark round trip, slot 0 SHA256 {before[1]}")
    if args.krkrz:
        compare_krkrz(root, args.exe, zexe, args.data)


if __name__ == "__main__":
    main()
