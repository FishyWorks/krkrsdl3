"""Drive the unmodified Kirikiri SDL2 demo scenarios on the pinned KAG3 template."""
import argparse
import shutil
import sys
from pathlib import Path
from uuid import uuid4

import kag3

REVISION = "56b5ec7aacf09bb8e0095192dfb423d1dfd93046"
DEMO_SHA256 = "b1d7110f5d596818638554c290bed8f1c690e25c72941cdf38bdc597285b0fc8"


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("exe", "data", "demo"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--krkrz", type=Path)
    parser.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    args = parser.parse_args()
    root = args.out.resolve() / ("demo-" + uuid4().hex)
    if any(p.resolve() in root.parents for p in (args.demo, args.data)):
        parser.error("use a separate output directory")
    if kag3.data_hash(args.data) != kag3.DATA_SHA256:
        parser.error(f"expected krkrz/kag3@{kag3.REVISION} data")
    if kag3.data_hash(args.demo) != DEMO_SHA256:
        parser.error(f"expected krkrsdl2/krkrsdl2-kag3-demo@{REVISION} data-demo")
    if args.krkrz and sys.platform != "win32":
        parser.error("--krkrz requires Windows")
    root.mkdir(parents=True)
    print(root, flush=True)
    game = root / "game"
    shutil.copytree(args.data, game)
    shutil.copytree(args.demo, game, dirs_exist_ok=True)
    dest = root / "sdl"
    kag3.run(args.exe, game, dest, dest, case="demo", harness="kag3/demo.tjs", timeout=90)
    if args.krkrz:
        zexe = kag3.stage_krkrz(args.krkrz, root / "runtime")
        shutil.copyfile(kag3.TESTS / "kag3/demo.tjs", game / "AfterInit.tjs")
        kag3.run_krkrz(zexe, game, root / "z", "demo", timeout=90)


if __name__ == "__main__":
    main()
