"""Run two reviewed, externally supplied scenario trees in isolated copies."""
import argparse
import shutil
import sys
import wave
from pathlib import Path
from uuid import uuid4

import kag3


def silence(path):
    path.parent.mkdir(exist_ok=True)
    with wave.open(str(path), "wb") as stream:
        stream.setparams((1, 2, 44100, 0, "NONE", ""))
        stream.writeframes(bytes(44100))


def haunting(exe, game, root):
    # The game mixes Japanese, Chinese and UTF-16 system scripts. Its scenario
    # files are ASCII. Keep its saves away from the executable directory.
    for path in game.rglob("*"):
        if path.suffix not in (".ks", ".tjs"):
            continue
        data = path.read_bytes()
        if data.isascii():
            continue
        encoding = "cp932" if path.name in ("startup.tjs", "autolabel.ks") else "gbk"
        text = data.decode("utf-16" if data.startswith(b"\xff\xfe") else encoding)
        text = text.replace('saveDataLocation = "savedata"', 'saveDataLocation = System.dataPath')
        path.write_bytes(b"\xff\xfe" + text.encode("utf-16-le"))
    for name in ("UnwrittenReturn", "InYourArms", "FunkGameLoop", "PhantomfromSpace", "Words"):
        silence(game / "bgm" / (name + ".wav"))
    dest = root / "ending"
    kag3.run(exe, game, dest, dest, harness="kag3/ending.tjs", timeout=120)


def yozakura(exe, game, root):
    for name in ("bgm/mainpage", "bgm/mitisugara", "bgm/rest", "sound/hito_ge_kawaugoki08",
                 "sound/hito_ge_kawaugoki07", "sound/foxmoe001", "sound/sei_ge_srai_door_op01",
                 "sound/sen_ge_panchi09"):
        silence(game / (name + ".wav"))
    for name in ("title.ks", "logo.ks", "c1-1.ks"):
        path = game / "scenario" / name
        path.write_bytes(path.read_bytes().replace(b".ogg", b".wav"))
    # The published chapter stops after a shake with no end tag.
    with (game / "scenario/c1-1.ks").open("ab") as chapter:
        chapter.write(b"\n*end_probe\n[s]\n")
    writer = root / "write"
    reader = root / "read"
    kag3.run(exe, game, writer, writer, harness="kag3/route.tjs", timeout=55)
    reader.mkdir()
    for name in ("data0.bmp", "datasc.ksd", "datasu.ksd"):
        shutil.copyfile(writer / name, reader / name)
    slot = reader / "data0.bmp"
    before = kag3.snapshot(slot)
    kag3.run(exe, game, reader, reader, harness="kag3/route.tjs", timeout=55)
    if kag3.snapshot(slot) != before or slot.read_bytes() != (writer / slot.name).read_bytes():
        raise RuntimeError("chapter load modified the bookmark")


PROFILES = {
    "haunting": (haunting, "ee6bda8284a53f6b6b4602d362ee07d942f0d886c4462295b665782ebf81e720"),
    "yozakura": (yozakura, "0cccb125006d90feb392851c3ff92d083a6d3762abd583a828713c27d639628a"),
}


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profile", choices=PROFILES)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    args = parser.parse_args()
    run, expected = PROFILES[args.profile]
    root = args.out.resolve() / (args.profile + "-" + uuid4().hex)
    if args.data.resolve() in root.parents or kag3.data_hash(args.data) != expected:
        parser.error("expected the exact script and image subset listed in tests/autotest.md and separate output")
    game = root / "game"
    shutil.copytree(args.data, game)
    print(root, flush=True)
    run(args.exe, game, root)


if __name__ == "__main__":
    main()
