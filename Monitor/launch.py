"""Start the local monitor beside a Windows game window (no console required)."""
import argparse
import ctypes
from ctypes import wintypes
import hashlib
import os
from pathlib import Path
import subprocess
import threading
import time
import traceback

from server import Handler, Store, ThreadingHTTPServer

ROOT = Path(__file__).resolve().parent


def browser_path():
    for variable in ("ProgramFiles(x86)", "ProgramFiles", "LOCALAPPDATA"):
        base = os.environ.get(variable)
        if base:
            for relative in ("Microsoft/Edge/Application/msedge.exe", "Google/Chrome/Application/chrome.exe"):
                candidate = Path(base) / relative
                if candidate.is_file():
                    return candidate
    raise RuntimeError("Microsoft Edge or Google Chrome is required for the monitor window.")


def layout(work):
    width = work.right - work.left
    height = work.bottom - work.top
    game_width = int(width * 0.62)
    return (work.left, work.top, game_width, height), (work.left + game_width, work.top, width - game_width, height)


def run(hwnd):
    user = ctypes.WinDLL("user32", use_last_error=True)
    user.IsWindow.argtypes = [wintypes.HWND]
    user.MonitorFromWindow.argtypes = [wintypes.HWND, wintypes.DWORD]
    user.MonitorFromWindow.restype = wintypes.HANDLE
    user.GetMonitorInfoW.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
    user.MoveWindow.argtypes = [wintypes.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.BOOL]
    user.ShowWindow.argtypes = [wintypes.HWND, ctypes.c_int]
    user.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user.SetForegroundWindow.argtypes = [wintypes.HWND]
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user.EnumWindows.argtypes = [callback_type, wintypes.LPARAM]
    try:
        user.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    except AttributeError:
        pass

    class MonitorInfo(ctypes.Structure):
        _fields_ = [("size", wintypes.DWORD), ("monitor", wintypes.RECT),
                    ("work", wintypes.RECT), ("flags", wintypes.DWORD)]

    if not user.IsWindow(hwnd):
        return
    executable = browser_path()
    info = MonitorInfo()
    info.size = ctypes.sizeof(info)
    if not user.GetMonitorInfoW(user.MonitorFromWindow(hwnd, 2), ctypes.byref(info)):
        raise ctypes.WinError(ctypes.get_last_error())
    game_bounds, browser_bounds = layout(info.work)
    identity = hashlib.sha256(str(ROOT).casefold().encode("utf-8")).hexdigest()[:10]
    title = "월드 관측실 · " + identity
    port = 20000 + int(identity, 16) % 30000
    # A previous game's helper can take half a second to notice its window closed.
    for attempt in range(10):
        try:
            server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
            break
        except OSError:
            if attempt == 9:
                raise
            time.sleep(0.2)
    server.daemon_threads = True
    server.store = Store([ROOT / "world-state.json"])
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()

    def find_window():
        windows = []

        @callback_type
        def visit(window, _):
            buffer = ctypes.create_unicode_buffer(512)
            user.GetWindowTextW(window, buffer, len(buffer))
            if buffer.value.startswith(title):
                windows.append(window)
            return True

        user.EnumWindows(visit, 0)
        return windows[0] if windows else None

    try:
        window = find_window()
        if not window:
            x, y, width, height = browser_bounds
            profile = Path(os.environ.get("LOCALAPPDATA", str(ROOT))) / "SimpleGame" / "MonitorBrowser"
            subprocess.Popen([str(executable), f"--app=http://127.0.0.1:{port}/?instance={identity}",
                              f"--user-data-dir={profile}", "--no-first-run", "--no-default-browser-check",
                              f"--window-position={x},{y}", f"--window-size={width},{height}"])
            deadline = time.monotonic() + 15
            while user.IsWindow(hwnd) and time.monotonic() < deadline:
                window = find_window()
                if window:
                    break
                time.sleep(0.1)
        if window and user.IsWindow(hwnd):
            user.ShowWindow(hwnd, 9)
            user.MoveWindow(hwnd, *game_bounds, True)
            user.ShowWindow(window, 9)
            user.MoveWindow(window, *browser_bounds, True)
            user.SetForegroundWindow(hwnd)
        while user.IsWindow(hwnd):
            time.sleep(0.5)
    finally:
        server.shutdown()
        server.server_close()
        worker.join()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-window", type=int, required=True)
    args = parser.parse_args()
    try:
        run(args.game_window)
    except Exception:
        (ROOT / "launch-error.log").write_text(traceback.format_exc(), encoding="utf-8")
