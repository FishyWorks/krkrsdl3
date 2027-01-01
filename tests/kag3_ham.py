"""Verify the upstream Ham menu, quick slots, history and system variables."""
import argparse
import shutil
import sys
from pathlib import Path
from uuid import uuid4

import kag3

REVISION = "78906d60b61ca9dd5793920b134e22f8c15917b5"
DATA_SHA256 = "554b4e64c6ce088d46061418011ba7b7628ff569d21ee51aafc4564d5a0e0d0b"


def run(engine, exe, game, dest, case):
    if engine == "z":
        kag3.run_krkrz(exe, game, dest, case)
    else:
        kag3.run(exe, game, dest, dest, case=case, harness="kag3/ham.tjs")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--krkrz", type=Path)
    parser.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    args = parser.parse_args()
    root = args.out.resolve() / ("ham-" + uuid4().hex)
    if args.data.resolve() in root.parents or kag3.data_hash(args.data) != DATA_SHA256:
        parser.error(f"use original krkrz/kag3_ham@{REVISION} data and a separate output directory")
    if args.krkrz and sys.platform != "win32":
        parser.error("--krkrz requires Windows")
    root.mkdir(parents=True)
    print(root, flush=True)
    engines = {"sdl": args.exe}
    if args.krkrz:
        engines["z"] = kag3.stage_krkrz(args.krkrz, root / "runtime")
    for engine, exe in engines.items():
        game = root / engine / "game"
        shutil.copytree(args.data, game)
        with (game / "scenario/1.ks").open("ab") as chapter:
            chapter.write(b"\n" + (kag3.TESTS / "kag3/ham.ks").read_bytes())
        if engine == "z":
            shutil.copyfile(kag3.TESTS / "kag3/ham.tjs", game / "AfterInit.tjs")
        run(engine, exe, game, root / engine / "write", "write")
    for writer in engines:
        for reader, exe in engines.items():
            dest = root / (writer + "-to-" + reader)
            dest.mkdir()
            for name in ("data500.bmp", "datasu.ksd", "datasc.ksd"):
                shutil.copyfile(root / writer / "write" / name, dest / name)
            slot = dest / "data500.bmp"
            before = kag3.snapshot(slot)
            run(reader, exe, root / reader / "game", dest, "read")
            if kag3.snapshot(slot) != before:
                raise RuntimeError(f"quick slot changed during load: {dest}")
            print("PASS", dest.name)


if __name__ == "__main__":
    main()
