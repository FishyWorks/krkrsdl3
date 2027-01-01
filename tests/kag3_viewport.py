"""Check Motion.Player and a two-root KAG viewport on selected renderers."""
import argparse
import shutil
from pathlib import Path
from uuid import uuid4

import kag3
from emote_fixture import sprite_psb


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, required=True)
    parser.add_argument("--gpu", action="store_true", help="also run OpenGL and Vulkan")
    parser.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    args = parser.parse_args()
    root = args.out.resolve() / ("viewport-" + uuid4().hex)
    if args.data.resolve() in root.parents or kag3.data_hash(args.data) != kag3.DATA_SHA256:
        parser.error(f"use krkrz/kag3@{kag3.REVISION} data and a separate output directory")
    print(root, flush=True)
    game = root / "game"
    shutil.copytree(args.data, game)
    (game / "scenario/first.ks").write_bytes(b"*ready\n[s]\n")
    (game / "signal.psb").write_bytes(sprite_psb())
    # Attach the multi-manager device before KAG creates its primary layer.
    window = game / "system/MainWindow.tjs"
    source = window.read_bytes()
    anchor = b"add(_primaryLayer = new Layer(this, null));"
    if source.count(anchor) != 1:
        raise RuntimeError("unexpected KAG window constructor")
    setup = (b'Plugins.link("DrawDeviceD2Dm.dll"); global.device = new DrawDeviceD2D();\n'
             b'global.device.setSize(scWidth, scHeight); this.drawDevice = global.device;\n')
    window.write_bytes(source.replace(anchor, setup + anchor))
    for renderer in (("software", "opengl", "vulkan") if args.gpu else ("software",)):
        dest = root / renderer
        print(renderer, flush=True)
        kag3.run(args.exe, game, dest, dest, case="probe", harness="kag3/probe.tjs", renderer=renderer)
        if renderer != "software":
            log = kag3.read_text(dest / "console.log")
            marker = {"opengl": "OpenGL Version:", "vulkan": "Vulkan backend initialized:"}[renderer]
            if marker not in log or "falling back to software" in log.lower():
                raise RuntimeError(f"{renderer} backend unconfirmed in {dest}")


if __name__ == "__main__":
    main()
