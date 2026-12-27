"""Windows desktop smoke test for a build with ENABLE_DEVTOOLS=ON."""
import argparse
import ctypes as ct
import os
import shutil
import subprocess
import time
from ctypes import wintypes as wt
from pathlib import Path
from tempfile import mkdtemp

from run import read_text

TESTS = Path(__file__).resolve().parent
BACKENDS = {"software": "SWRender Backend:", "opengl": "OpenGL Version:",
            "vulkan": "Vulkan backend initialized:"}


def window(pid, title):
    user = ct.windll.user32
    user.FindWindowExW.restype = wt.HWND
    handle = None
    while True:
        handle = user.FindWindowExW(None, wt.HWND(handle), None, title)
        if not handle:
            return None
        owner = wt.DWORD()
        user.GetWindowThreadProcessId(wt.HWND(handle), ct.byref(owner))
        if owner.value == pid and user.IsWindowVisible(wt.HWND(handle)):
            return wt.HWND(handle)


def post(hwnd, message, key=0, data=0):
    if not ct.windll.user32.PostMessageW(hwnd, message, key, wt.LPARAM(data)):
        raise ct.WinError()


def press(hwnd, key, scan):
    # SDL routes key messages to its focused window. A background process can
    # otherwise receive an F12 with windowID 0, even with a valid target HWND.
    current = ct.windll.user32.GetForegroundWindow
    current.restype = wt.HWND
    deadline = time.monotonic() + 4
    while current() != hwnd.value:
        if time.monotonic() >= deadline:
            raise RuntimeError("Test window did not gain focus. Keep the test desktop active.")
        time.sleep(0.02)
    data = (scan << 16) | 1
    post(hwnd, 0x100, key, data)  # WM_KEYDOWN
    post(hwnd, 0x101, key, data | 0xC0000000)


def toggle(hwnd):
    press(hwnd, 0x7B, 0x58)  # F12


def click(hwnd):
    post(hwnd, 0x201, 1, 0x00400040)  # WM_LBUTTONDOWN / UP at (64, 64)
    post(hwnd, 0x202, 0, 0x00400040)


def client_size(hwnd):
    rect = wt.RECT()
    if not ct.windll.user32.GetClientRect(hwnd, ct.byref(rect)):
        raise ct.WinError()
    return rect.right - rect.left, rect.bottom - rect.top


def run(exe, renderer, enabled, modal=False, fullscreen=False, *, runtime_only=False):
    root = Path(mkdtemp(prefix="devtools-", dir=TESTS.parent / "out"))
    mode = "runtime-only" if runtime_only else ("enabled" if enabled else "disabled")
    print(renderer, mode, root, flush=True)
    game = root / "game"
    shutil.copytree(TESTS / "smoke", game)
    with (game / "startup.tjs").open("a", encoding="utf-8") as script:
        if fullscreen:
            script.write("""
win.fullScreen = true;
function restoreWindow(tick) {
    if (!Storages.isExistentStorage(System.dataPath + "restore.txt")) return;
    System.removeContinuousHandler(restoreWindow);
    if (global.win.fullScreen) Debug.message("GAME_STILL_FULLSCREEN");
    global.win.fullScreen = false;
    if (!global.win.fullScreen) Debug.message("GAME_LEFT_FULLSCREEN");
}
System.addContinuousHandler(restoreWindow);
""")
        if modal:
            script.write("""
function modalProbe(tick) {
    if (!Storages.isExistentStorage(System.dataPath + "open-modal.txt")) return;
    System.removeContinuousHandler(modalProbe);
    var a = System.inputString("Modal A", "Cancel", "first");
    if (a === void) Debug.message("MODAL_CANCEL_OK");
    var b = System.inputString("Modal B", "Accept", "second");
    if (b == "second") Debug.message("MODAL_ACCEPT_OK");
    var c = System.inputString("Modal C", "Close", "third");
    if (c === void) Debug.message("MODAL_CLOSE_OK");
}
System.addContinuousHandler(modalProbe);
""")
        script.write("""
Debug.startLogToFile();
win.onKeyDown = function(key, shift) {
    if (key == VK_F12) Debug.message("GAME_F12_DOWN");
};
win.onKeyUp = function(key, shift) {
    if (key == VK_F12) Debug.message("GAME_F12_UP");
};
var consoleCalls = 0;
function logHandler(line) {
    global.consoleCalls++;
    Debug.message("CONSOLE_NESTED");
}
Debug.addLoggingHandler(logHandler);
Debug.notice("CONSOLE_IMPORTANT");
Debug.removeLoggingHandler(logHandler);
var consoleHistory = Debug.getLastLog(2);
Debug.message("CONSOLE_AFTER_REMOVE");
if (consoleCalls == 1 && consoleHistory.indexOf("CONSOLE_IMPORTANT") >= 0 &&
    consoleHistory.indexOf("CONSOLE_NESTED") > consoleHistory.indexOf("CONSOLE_IMPORTANT"))
    Debug.message("CONSOLE_HANDLER_OK");
var originalCloseQuery = win.onCloseQuery;
var closeRequests = 0;
win.onCloseQuery = function(canClose) {
    global.closeRequests++;
    Debug.message("GAME_CLOSE_QUERY_" + global.closeRequests);
    global.originalCloseQuery(global.closeRequests > 1);
};
""")
    title = "KRKR " + root.name
    command = [str(exe), game.as_posix(), "-window=320x180", "-silent", "-render=" + renderer]
    # An ordinary runtime must leave F12 alone even if the flag is supplied.
    if enabled or runtime_only:
        command.append("-devtools")
    log = root / "console.log"
    with log.open("wb") as output, subprocess.Popen(
            command, cwd=root, env=dict(os.environ, KRKR_WINDOW_TITLE=title),
            stdout=output, stderr=subprocess.STDOUT) as app:
        def wait_for(condition, description):
            deadline = time.monotonic() + 6
            while time.monotonic() < deadline and app.poll() is None:
                result = condition()
                if result:
                    return result
                time.sleep(0.02)
            raise RuntimeError(f"Expected {description}, see {log}")

        def wait(name, visible=True):
            if visible:
                return wait_for(lambda: window(app.pid, name), f"{name} visible")
            wait_for(lambda: not window(app.pid, name), f"{name} hidden")

        try:
            main = wait(title)
            if fullscreen:
                wait_for(lambda: client_size(main)[0] > 320, "game to enter fullscreen")
                full_size = client_size(main)
            toggle(main)
            panel = "KRKR DevTools"
            if enabled:
                tool = wait(panel)
                time.sleep(0.3)
                if fullscreen and (ct.windll.user32.IsIconic(main) or client_size(main) != full_size):
                    raise RuntimeError(f"Game minimized or resized on tool open, see {log}")
                click(tool)
                time.sleep(0.15)
                post(tool, 0x10)  # WM_CLOSE
                wait(panel, False)
                toggle(wait(title))
                toggle(wait(panel))
                wait(panel, False)
                if fullscreen:
                    wait_for(lambda: ct.windll.user32.GetForegroundWindow() == main.value,
                             "fullscreen game to regain focus")
                    if ct.windll.user32.IsIconic(main) or client_size(main) != full_size:
                        raise RuntimeError(f"Game minimized or resized on tool hide, see {log}")
                    (game / "savedata" / "restore.txt").touch()
                    wait_for(lambda: client_size(main) == (320, 180), "original game size")
                    print("Fullscreen", full_size, "restored", client_size(main), flush=True)
                toggle(wait(title))
                tool = wait(panel)
                if modal:
                    (game / "savedata" / "open-modal.txt").touch()
                    dialog = wait("Modal A")
                    post(tool, 0x10)  # Closing the tool must not dismiss the dialog.
                    wait(panel, False)
                    press(dialog, 0x1B, 0x01)  # Escape
                    press(wait("Modal B"), 0x0D, 0x1C)  # Return
                    post(wait("Modal C"), 0x10)
                    wait("Modal C", False)
                    toggle(wait(title))
                    wait(panel)
            else:
                time.sleep(0.4)
                if window(app.pid, panel):
                    raise RuntimeError("DevTools opened without opt-in")
                click(main)  # Positive control for the script's click marker.
                time.sleep(0.15)
            post(wait(title), 0x10)  # Script vetoes the first game close request.
            wait_for(lambda: "GAME_CLOSE_QUERY_1" in read_text(log), "game close callback")
            if enabled:
                toggle(wait(panel))
                wait(panel, False)
                toggle(wait(title))
                wait(panel)
            post(wait(title), 0x10)
            if app.wait(timeout=6):
                raise RuntimeError(f"Exit {app.returncode}, see {log}")
        finally:
            if app.poll() is None:
                app.kill()
    data = read_text(log)
    if BACKENDS[renderer] not in data or "falling back to software" in data.lower():
        raise RuntimeError(f"Unconfirmed game backend, see {log}")
    if "KRKRSDL3 quit successfully!" not in data:
        raise RuntimeError(f"Missing clean shutdown, see {log}")
    if data.count("CLICK_RECEIVED") != (0 if enabled else 1):
        raise RuntimeError(f"Unexpected game click count, see {log}")
    for marker in ("GAME_F12_DOWN", "GAME_F12_UP"):
        if data.count(marker) != (0 if enabled else 1):
            raise RuntimeError(f"Unexpected {marker} count, see {log}")
    saved = read_text(game / "savedata" / "krkr.console.log")
    if fullscreen:
        for marker in ("GAME_STILL_FULLSCREEN", "GAME_LEFT_FULLSCREEN"):
            if data.count(marker) != 1:
                raise RuntimeError(f"Missing {marker}, see {log}")
    if modal:
        for marker in ("MODAL_CANCEL_OK", "MODAL_ACCEPT_OK", "MODAL_CLOSE_OK"):
            if data.count(marker) != 1:
                raise RuntimeError(f"Missing {marker}, see {log}")
    for marker in ("CONSOLE_NESTED", "CONSOLE_IMPORTANT", "CONSOLE_HANDLER_OK",
                   "GAME_CLOSE_QUERY_1", "GAME_CLOSE_QUERY_2"):
        if data.count(marker) != 1 or saved.count(marker) != 1:
            raise RuntimeError(f"Unexpected logging callback or file output for {marker}, see {log}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("--runtime-exe", type=Path,
                        help="also check F12 with a separate ENABLE_DEVTOOLS=OFF build")
    parser.add_argument("--renderer", choices=BACKENDS, default="software")
    parser.add_argument("--modal", action="store_true", help="also exercise System.inputString")
    parser.add_argument("--fullscreen", action="store_true", help="check game focus and size across F12")
    args = parser.parse_args()
    if args.fullscreen:
        # GetClientRect otherwise returns virtualized sizes on scaled desktops.
        ct.windll.user32.SetProcessDPIAware()
    (TESTS.parent / "out").mkdir(exist_ok=True)
    if args.runtime_exe:
        run(args.runtime_exe.resolve(), args.renderer, False, runtime_only=True)
    run(args.exe.resolve(), args.renderer, False)
    run(args.exe.resolve(), args.renderer, True, args.modal, args.fullscreen)
