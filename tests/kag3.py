"""Run the stock krkrz/kag3 template and a two-route bookmark round trip."""
import argparse
import hashlib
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


def run(exe, game, dest, saves):
    case = dest.name
    dest.mkdir()
    saves.mkdir(exist_ok=True)
    cmd = [
        sys.executable, "-B", str(TESTS / "run.py"), "--exe", str(exe),
        "--game", str(game), "--harness", str(TESTS / "harness_kag3.tjs"),
        "--window", "640x480", "--dummy", "--dump-last", "--out", str(dest),
        "--frames", "200000", "--timeout", "20", "--arg", f"kag-case={case}",
        "--arg", f"save-dir={saves.as_posix()}",
    ]
    with (dest / "runner.log").open("wb") as log:
        result = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT)
    state = dest / "state.txt"
    report = read_text(state) if state.is_file() else ""
    print(report, end="", flush=True)
    if result.returncode or not report.rstrip().endswith(f"\nDONE {case}"):
        raise RuntimeError(f"{case} failed (exit={result.returncode}), see {dest / 'runner.log'}")


def snapshot(slot):
    return slot.stat().st_mtime_ns, hashlib.sha256(slot.read_bytes()).hexdigest()


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True, help=f"unmodified krkrz/kag3@{REVISION} data/")
    parser.add_argument("--out", type=Path, default=TESTS.parent / "out")
    args = parser.parse_args()
    root = args.out.resolve() / f"kag3-{uuid4().hex}"
    if args.data.resolve() in root.parents:
        parser.error("--out must be outside the template data directory")
    if data_hash(args.data) != DATA_SHA256:
        parser.error(f"expected unmodified data/ from krkrz/kag3@{REVISION}")
    root.mkdir(parents=True)
    print(root, flush=True)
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


if __name__ == "__main__":
    main()
