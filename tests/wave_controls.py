"""Check shared-device wave controls using synthetic SDL disk markers."""
import argparse
import shutil
from pathlib import Path
from uuid import uuid4

import kag3
from kag3_suite import disk_samples, marker, verify_audio


def verify_fades(dest):
    levels = [min(abs(l), abs(r)) for l, r in disk_samples(dest)]
    peak = max(levels, default=0)
    if peak < 1000:
        raise RuntimeError("silent loop")
    # A 75 ms source cannot sustain the plateau without looping.
    full = [i for i, level in enumerate(levels) if level >= peak * 0.95]
    if len(full) < 4410:
        raise RuntimeError("loop too short")
    for ramp in (levels[:full[0]], levels[full[-1]+1:]):
        if sum(peak * 0.1 < level < peak * 0.9 for level in ramp) < 2205:
            raise RuntimeError("missing fade ramp")


def verify_overlap(dest):
    # An equal-amplitude sum proves actual overlap. After the effect and
    # a silent gap, a distinct voice tail must still be present.
    samples = [min(abs(l), abs(r)) for l, r in disk_samples(dest)]
    mixed = [i for i, value in enumerate(samples) if value > 12000]
    if not mixed:
        raise RuntimeError("no simultaneous output")
    active = [i for i, value in enumerate(samples) if value > 500]
    gaps = [(a, b) for a, b in zip(active, active[1:]) if b - a > 4410]
    if len(gaps) != 1 or gaps[0][0] <= mixed[-1] or active[-1] - gaps[0][1] < 2205:
        raise RuntimeError("missing isolated or resumed audio")


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("--exe", type=Path, required=True)
    args.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    opts = args.parse_args()
    root = opts.out.resolve() / ("controls-" + uuid4().hex)
    print(root, flush=True)
    game = root / "game"
    shutil.copytree(kag3.TESTS / "smoke", game)
    marker(game / "voice.wav", 100, 13200)
    marker(game / "effect.wav", 60, 13200)
    marker(game / "short.wav", 100, 3300)
    for case in ("fades", "isolation", "overlap"):
        dest = root / case
        kag3.run(opts.exe, game, dest, dest, case=case, harness="harness_wave_controls.tjs", disk_audio=True)
        if case == "fades":
            verify_fades(dest)
        elif case == "overlap":
            verify_overlap(dest)
        else:
            # Effect only, resumed voice, seek before play and while paused, full replay.
            verify_audio(dest, [220, 132, 66, 66, 132])
        print("PASS", case)


if __name__ == "__main__":
    main()
