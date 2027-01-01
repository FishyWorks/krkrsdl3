"""Extended KAG3 behavior and bookmark tests. All cases use fresh game and save copies."""
import argparse
import json
import shutil
import struct
import subprocess
import sys
import wave
from pathlib import Path
from uuid import uuid4

import kag3
from movie_fixture import movie

FIXTURES = kag3.TESTS / "kag3"
MARKERS = (("bgm/bed", 100), ("sound/effect", 60), ("sound/voice", 36))
MARKER_FRAMES = 13230
# The short clip reaches EOF in the very first 125 ms decode unit.
WAVE_FRAMES = {"wave": MARKER_FRAMES, "wave-short": 3300}
SCENES = ("semantics", "complex", "layout", "modes", "layers", "wipe", "blend", "audio", "video", "plugins", *WAVE_FRAMES)
SLOTS = ("data0.kdt", "data1.kdt", "data2.bmp", "data3.bmp")


def bitmap(path, width, height, colors):
    row = b"".join(bytes(rgb[::-1]) * (width // len(colors)) for rgb in colors)
    pixels = (row + bytes(-len(row) % 4)) * height
    path.write_bytes(struct.pack("<2sI4xIIiiHH24x", b"BM", 54 + len(pixels), 54, 40, width, height, 1, 24) + pixels)


def marker(path, period, frames=MARKER_FRAMES):
    with wave.open(str(path), "wb") as stream:
        stream.setparams((1, 2, 44100, 0, "NONE", ""))
        high = struct.pack("<h", 8000) * (period // 2)
        low = struct.pack("<h", -8000) * (period // 2)
        stream.writeframes((high + low) * (frames // period))


def prepare(data, game, story, reference):
    if story in WAVE_FRAMES:
        shutil.copytree(kag3.TESTS / "smoke", game)
        marker(game / "bed.wav", MARKERS[0][1], WAVE_FRAMES[story])
        return
    shutil.copytree(data, game)
    shutil.copyfile(FIXTURES / (story + ".ks"), game / "scenario/first.ks")
    if reference:
        shutil.copyfile(FIXTURES / "suite.tjs", game / "AfterInit.tjs")
    if story == "saves":
        shutil.copyfile(FIXTURES / "chapter.ks", game / "scenario/chapter.ks")
        bitmap(game / "bgimage/coast.bmp", 640, 480, [(0, 0, 255), (255, 0, 0)])
    elif story == "semantics":
        shutil.copyfile(FIXTURES / "bad.ks", game / "scenario/bad.ks")
    elif story == "complex":
        shutil.copyfile(FIXTURES / "ledger.ks", game / "scenario/ledger.ks")
    elif story in ("layers", "wipe"):
        for file, tone in (("night", 32), ("day", 192)):
            bitmap(game / f"bgimage/{file}.bmp", 640, 480, [(tone,) * 3])
        if story == "wipe":
            bitmap(game / "rule/halves.bmp", 640, 480, [(0, 0, 0), (255, 255, 255)])
        else:
            bitmap(game / "image/key.bmp", 240, 36, [(20, 80, 160), (30, 160, 80), (170, 60, 60)])
    elif story == "audio":
        # Synthetic channel markers only. The voice slot uses a third test signal.
        for path, period in MARKERS:
            marker(game / (path + ".wav"), period)
    elif story == "video":
        (game / "video/clip.avi").write_bytes(movie(False))


def verify_slot(path, index, *, fresh=False):
    data = path.read_bytes()
    if index < 2:
        if not data.startswith(b"\xfe\xfe" + bytes([index + 1]) + b"\xff\xfe"):
            raise RuntimeError(f"wrong KDT mode in {path}")
        return
    if not data.startswith(b"BM") or len(data) < 54:
        raise RuntimeError(f"missing bitmap in {path}")
    size, offset, width, height, depth = struct.unpack_from("<I4xI4xii2xH", data, 2)
    expected = (1078, 8) if index == 2 else (54, 24)
    if (width, height) != (133, 99) or (offset, depth) != expected:
        raise RuntimeError(f"unexpected bitmap header in {path}")
    stride = ((width * depth + 31) // 32) * 4
    if size != offset + height * stride or data[size:size+2] != b"\xff\xfe":
        raise RuntimeError(f"wrong bookmark offset in {path}")
    # Sample the blue and red halves away from the message and palette boundary.
    # 8-bit quantization and 24-bit compositing produce different intensities.
    for x, channel in ((20, 0), (110, 2)):
        pos = offset + stride * 40 + x * depth // 8
        if depth == 8:
            pos = 54 + data[pos] * 4
        bgr = data[pos:pos+3]
        if fresh and depth == 24 and bgr[channel] != 128:
            raise RuntimeError(f"incorrect 24-bit panel blend at {x}: {bgr.hex()}")
        if bgr[channel] < 100 or sum(bgr) != bgr[channel]:
            raise RuntimeError(f"unexpected thumbnail color at {x}: {bgr.hex()}")
    if fresh and depth == 24:
        # Z's strict linear filter spans the boundary at the center column.
        for row, expected in ((0, (129, 0, 126)), (40, (65, 0, 63))):
            pos = offset + stride * row + 66 * 3
            if data[pos:pos+3] != bytes(expected):
                raise RuntimeError(f"incorrect thumbnail edge at row {row}: {data[pos:pos+3].hex()}")


def disk_samples(dest):
    if "format=S16LE channels=2 freq=44100" not in kag3.read_text(dest / "console.log"):
        raise RuntimeError("expected SDL disk S16LE stereo 44100 Hz")
    pcm = (dest / "audio.raw").read_bytes()
    if len(pcm) % 4:
        raise RuntimeError("incomplete stereo sample")
    return struct.iter_unpack("<hh", pcm)


def verify_audio(dest, expected):
    # Count rising edges in each burst. A 150 ms gap separates channels.
    bursts = []
    last = -44100
    for i, (left, right) in enumerate(disk_samples(dest)):
        if left > 500 and right > 500:
            if i - last > 4410:
                bursts.append(0)
            if i - last > 1:
                bursts[-1] += 1
            last = i
    print("PCM cycles", bursts)
    (dest / "cycles.json").write_text(json.dumps(bursts) + "\n", encoding="utf-8")
    if bursts != expected:
        raise RuntimeError(f"expected PCM cycles {expected}, got {bursts}")


def execute(engine, exe, game, dest, case):
    if engine == "z":
        kag3.run_krkrz(exe, game, dest, case)
    elif case in WAVE_FRAMES:
        kag3.run(exe, game, dest, dest, case=case, harness="harness_wave.tjs", disk_audio=True)
        verify_audio(dest, [WAVE_FRAMES[case] // MARKERS[0][1]])
    else:
        kag3.run(exe, game, dest, dest, case=case, harness="kag3/suite.tjs", disk_audio=case == "audio")
        if case == "audio":
            verify_audio(dest, [MARKER_FRAMES // period for _, period in MARKERS])
        if case == "video":
            log = kag3.read_text(dest / "console.log")
            if "Movie: demuxer=ffmpeg video=ffmpeg codec=rawvideo" not in log:
                raise RuntimeError("FFmpeg raw video decoder not confirmed")
    if case == "write":
        for index, filename in enumerate(SLOTS):
            verify_slot(dest / filename, index, fresh=True)


def load_slot(engine, exe, game, dest, source, index):
    dest.mkdir()
    slot = dest / source.name
    shutil.copyfile(source, slot)
    before = kag3.snapshot(slot)
    try:
        execute(engine, exe, game, dest, f"read{index}")
    finally:
        if before != kag3.snapshot(slot) or slot.read_bytes() != source.read_bytes():
            raise RuntimeError("slot changed during load")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--data", type=Path, help="pinned KAG3 data directory (optional for wave and wave-short)")
    parser.add_argument("--out", type=Path, default=kag3.TESTS.parent / "out")
    parser.add_argument("--krkrz", type=Path, help="Windows 1.4.0r2 folder for optional reference runs")
    parser.add_argument("--only", nargs="+", choices=["saves", *SCENES])
    args = parser.parse_args()
    root = args.out.resolve() / f"suite-{uuid4().hex}"
    if args.data and args.data.resolve() in root.parents:
        parser.error("--out must be outside the template data directory")
    wave_only = args.only and all(case in WAVE_FRAMES for case in args.only)
    if not wave_only and (not args.data or kag3.data_hash(args.data) != kag3.DATA_SHA256):
        parser.error(f"expected unmodified data/ from krkrz/kag3@{kag3.REVISION}")
    if args.krkrz and sys.platform != "win32":
        parser.error("--krkrz requires Windows")
    root.mkdir(parents=True)
    print(root, flush=True)
    engines = {"sdl": args.exe}
    if args.krkrz:
        try:
            engines["z"] = kag3.stage_krkrz(args.krkrz, root / "runtime")
        except ValueError as exc:
            parser.error(str(exc))
    results = {}

    def attempt(name, func, *params):
        print("RUN", name, flush=True)
        try:
            func(*params)
            results[name] = "PASS"
        except (RuntimeError, OSError, struct.error, subprocess.TimeoutExpired) as error:
            results[name] = f"FAIL {error}"
            print(results[name], flush=True)
        (root / "results.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")

    for story in SCENES:
        if args.only and story not in args.only:
            continue
        for engine, exe in engines.items():
            if engine == "z" and story in ("audio", "video", "plugins", *WAVE_FRAMES):
                continue
            name = engine + "-" + story
            game = root / "games" / name
            prepare(args.data, game, story, engine == "z")
            attempt(name, execute, engine, exe, game, root / name, story)
    if not args.only or "saves" in args.only:
        for engine, exe in engines.items():
            game = root / engine / "game"
            prepare(args.data, game, "saves", engine == "z")
            attempt(engine + "-write", execute, engine, exe, game, root / engine / "write", "write")
        for writer in engines:
            for index, filename in enumerate(SLOTS):
                source = root / writer / "write" / filename
                for reader, exe in engines.items():
                    name = f"{writer}-to-{reader}-{filename}"
                    attempt(name, load_slot, reader, exe, root / reader / "game", root / name, source, index)

    failures = [name for name, status in results.items() if status != "PASS"]
    print(f"{len(results) - len(failures)}/{len(results)} passed in {root}")
    if failures:
        sys.exit("Failed: " + ", ".join(failures))


if __name__ == "__main__":
    main()
