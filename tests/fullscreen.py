"""Run the plugin scene in a visible window and verify fullscreen/input behavior."""
import ctypes
from ctypes import wintypes
import re
import subprocess
import sys
import time
from pathlib import Path

from run import read_text

TESTS = Path(__file__).resolve().parent


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: python -B tests/fullscreen.py <exe>")
    exe = Path(sys.argv[1]).resolve()
    root = TESTS.parent / "out" / ("b003-fullscreen-" + tempfile_name())
    root.mkdir(parents=True)
    game = root / "game"
    import shutil
    shutil.copytree(TESTS / "smoke", game)
    title = "KRKRSDL3 B003 " + root.name
    harness = (TESTS / "harness_fullscreen.tjs").read_text(encoding="utf-8")
    (game / "fullscreen.tjs").write_text(harness, encoding="utf-8")
    out = root / "run"
    cmd = [
        sys.executable, "-B", str(TESTS / "run.py"), "--exe", str(exe),
        "--game", str(game), "--out", str(out), "--visible", "--window", "320x180",
        "--renderer", "opengl", "--harness", str(game / "fullscreen.tjs"),
        "--arg", "display-title=" + title, "--timeout", "20", "--frames", "200000",
    ]
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.FindWindowW.restype = wintypes.HWND
    process = subprocess.Popen(cmd, stdout=(root / "runner.log").open("wb"),
                               stderr=subprocess.STDOUT)
    metrics = []
    start = time.monotonic()
    while process.poll() is None:
        handle = user32.FindWindowW(None, title)
        if handle:
            rect = wintypes.RECT()
            if user32.GetClientRect(handle, ctypes.byref(rect)):
                metrics.append((rect.right, rect.bottom, user32.GetDpiForWindow(handle)))
        if time.monotonic() - start > 25:
            process.kill()
            raise RuntimeError("visible fullscreen test timed out")
        time.sleep(0.02)
    if process.returncode:
        raise RuntimeError(f"visible test exited {process.returncode}")
    report = read_text(out / "state.txt")
    if not re.search(r"full=1 size=\d+x\d+ clicked=1", report):
        raise RuntimeError(f"fullscreen assertion failed: {report!r}")
    if not re.search(r"restored=0 size=320x180", report):
        raise RuntimeError(f"window restore assertion failed: {report!r}")
    if not metrics:
        raise RuntimeError("could not observe the visible window")
    if max(width for width, _, _ in metrics) <= 320:
        raise RuntimeError(f"window never reached physical fullscreen: {metrics!r}")
    (root / "metrics.log").write_text("\n".join(map(str, metrics)) + "\n", encoding="utf-8")
    print(root)
    print(report, end="")
    print("window samples", metrics[:3], "...", metrics[-3:])


def tempfile_name():
    import uuid
    return uuid.uuid4().hex[:8]


if __name__ == "__main__":
    main()
