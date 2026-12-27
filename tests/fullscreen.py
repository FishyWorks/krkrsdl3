"""Check the visible DrawDeviceD2D scene and monitor bounds on Windows."""
import argparse
import ctypes as ct
import re
import shutil
import subprocess
import sys
import time
from ctypes import wintypes as wt
from pathlib import Path
from tempfile import mkdtemp

from run import read_text

TESTS = Path(__file__).resolve().parent


class MonitorInfo(ct.Structure):
    _fields_ = [("size", wt.DWORD), ("monitor", wt.RECT), ("work", wt.RECT), ("flags", wt.DWORD)]


def observe(user, title):
    handle = user.FindWindowW(None, title)
    if not handle:
        return None
    hwnd = wt.HWND(handle)
    if not user.IsWindowVisible(hwnd) or user.IsIconic(hwnd):
        return None
    rect, origin = wt.RECT(), wt.POINT()
    monitor = user.MonitorFromWindow(hwnd, 0)
    info = MonitorInfo(ct.sizeof(MonitorInfo))
    dpi = user.GetDpiForWindow(hwnd)
    if not (monitor and dpi and user.GetMonitorInfoW(wt.HMONITOR(monitor), ct.byref(info))
            and user.GetClientRect(hwnd, ct.byref(rect)) and user.ClientToScreen(hwnd, ct.byref(origin))):
        return None  # The window may disappear between polling and measurement.
    bounds = info.monitor
    return (rect.right, rect.bottom, dpi, origin.x - bounds.left, origin.y - bounds.top,
            bounds.right - bounds.left, bounds.bottom - bounds.top)


def verify(samples, report, log, renderer):
    marker = {"software": "SWRender Backend:", "opengl": "OpenGL Version:",
              "vulkan": "Vulkan backend initialized:"}[renderer]
    if marker not in log or "falling back to software" in log.lower():
        raise RuntimeError(f"unconfirmed render backend: {renderer}")
    match = re.search(r"full=1 size=(\d+)x(\d+) refreshed=", report)
    if not (match and report.rstrip().endswith("ms DONE") and "PASS restored size 320x180" in report
            and "PASS two managers and ZoomView refresh" in report and report.count("PASS click ") == 20):
        raise RuntimeError(f"incomplete visible render test:\n{report}")
    full = tuple(map(int, match.groups()))
    if full == (320, 180):
        raise RuntimeError("fullscreen size unchanged")
    # Require window -> exact monitor bounds -> restored window, in that order.
    stage = 0
    for width, height, _, x, y, mw, mh in samples:
        if (width, height) == (320, 180):
            if stage == 2:
                return
            stage = 1
        elif stage == 1 and full == (width, height) == (mw, mh) and x == y == 0:
            stage = 2
    raise RuntimeError(f"missing visible window transition: {samples}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--renderer", choices=("software", "opengl", "vulkan"), default="opengl")
    args = parser.parse_args()
    if sys.platform != "win32":
        parser.error("requires a Windows desktop")
    user = ct.WinDLL("user32", use_last_error=True)
    user.FindWindowW.restype = wt.HWND
    user.MonitorFromWindow.restype = wt.HMONITOR
    user.SetThreadDpiAwarenessContext.restype = ct.c_void_p
    output = TESTS.parent / "out"
    output.mkdir(exist_ok=True)
    root = Path(mkdtemp(prefix="fullscreen-", dir=output))
    print(root, flush=True)
    game = root / "game"
    shutil.copytree(TESTS / "smoke", game)
    shutil.copy2(TESTS / "harness_regression.tjs", game)
    title = "KRKRSDL3 " + root.name
    out = root / "run"
    cmd = [
        sys.executable, "-B", str(TESTS / "run.py"), "--exe", str(args.exe.resolve()),
        "--game", str(game), "--out", str(out), "--visible", "--window", "320x180",
        "--renderer", args.renderer, "--harness", str(TESTS / "harness_fullscreen.tjs"),
        "--arg", "display-title=" + title, "--arg", "scenario=render", "--dump-last",
        "--timeout", "20", "--frames", "200000",
    ]
    samples = []
    # Only the observing thread uses PER_MONITOR_AWARE_V2. Leave the engine unchanged.
    previous = user.SetThreadDpiAwarenessContext(ct.c_void_p(-4))
    if not previous:
        raise ct.WinError(ct.get_last_error())
    try:
        with (root / "runner.log").open("wb") as log, subprocess.Popen(
                cmd, stdout=log, stderr=subprocess.STDOUT) as process:
            deadline = time.monotonic() + 25
            while process.poll() is None:
                if time.monotonic() > deadline:
                    process.kill()
                    raise RuntimeError("visible fullscreen runner timed out")
                sample = observe(user, title)
                if sample and (not samples or samples[-1] != sample):
                    samples.append(sample)
                time.sleep(0.01)
    finally:
        user.SetThreadDpiAwarenessContext(ct.c_void_p(previous))
        (root / "metrics.log").write_text(
            "width height dpi offsetX offsetY monitorWidth monitorHeight\n" +
            "".join(" ".join(map(str, row)) + "\n" for row in samples), encoding="utf-8")
    if process.returncode or not (out / "state.txt").is_file():
        raise RuntimeError(f"exit={process.returncode}, see {root / 'runner.log'}")
    verify(samples, read_text(out / "state.txt"), read_text(out / "console.log"), args.renderer)
    print(args.renderer, samples)


if __name__ == "__main__":
    main()
