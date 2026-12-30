"""One-off Windows E0 graphical baseline for #135."""

import ctypes as c
from ctypes import wintypes as w
import os
from pathlib import Path
from queue import Empty, Queue
import signal
import statistics
import subprocess as sp
import sys
import tempfile
import threading
import time


TITLE = 'Watch E0 baseline'
FOCUS_TITLE = 'E0 baseline focus probe'
user = c.WinDLL('user32', use_last_error=True)
kernel = c.WinDLL('kernel32', use_last_error=True)
CALLBACK = c.WINFUNCTYPE(w.BOOL, w.HWND, w.LPARAM)


def api(library, name, args, result):
    method = getattr(library, name)
    method.argtypes = args
    method.restype = result
    return method


enum_windows = api(user, 'EnumWindows', [CALLBACK, w.LPARAM], w.BOOL)
get_window_text = api(user, 'GetWindowTextW', [w.HWND, w.LPWSTR, c.c_int], c.c_int)
window_visible = api(user, 'IsWindowVisible', [w.HWND], w.BOOL)
get_window_pid = api(user, 'GetWindowThreadProcessId', [w.HWND, c.POINTER(w.DWORD)], w.DWORD)
get_foreground = api(user, 'GetForegroundWindow', [], w.HWND)
set_foreground = api(user, 'SetForegroundWindow', [w.HWND], w.BOOL)
set_window_pos = api(user, 'SetWindowPos', [w.HWND, w.HWND] + [c.c_int] * 4 + [w.UINT], w.BOOL)
get_rect = api(user, 'GetWindowRect', [w.HWND, c.POINTER(w.RECT)], w.BOOL)
open_process = api(kernel, 'OpenProcess', [w.DWORD, w.BOOL, w.DWORD], w.HANDLE)
close_handle = api(kernel, 'CloseHandle', [w.HANDLE], w.BOOL)
wait_single = api(kernel, 'WaitForSingleObject', [w.HANDLE, w.DWORD], w.DWORD)


def find_window(title, skip_pid=None):
    matches = []

    @CALLBACK
    def collect(handle, _):
        text = c.create_unicode_buffer(256)
        if window_visible(handle) and get_window_text(handle, text, len(text)) and text.value == title:
            pid = w.DWORD()
            get_window_pid(handle, c.byref(pid))
            if pid.value != skip_pid:
                matches.append((handle, pid.value))
        return True

    assert enum_windows(collect, 0)
    return matches[0] if matches else None


def geometry(handle):
    rect = w.RECT()
    assert get_rect(handle, c.byref(rect))
    return rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top


def until(fn, timeout=8):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = fn()
        if value:
            return value
        time.sleep(0.02)
    return None


def editor():
    import tkinter as tk

    root = tk.Tk()
    root.title(FOCUS_TITLE)
    root.geometry('350x100+20+20')
    tk.Label(root, text='Focus probe').pack()
    root.mainloop()


def baseline(cli):
    with tempfile.TemporaryDirectory() as root:
        work = Path(root)
        script = work / 'main.lua'
        editor_proc = sp.Popen([sys.executable, __file__, 'editor'])
        watcher = None
        process_handles = []
        try:
            probe = until(lambda: find_window(FOCUS_TITLE), timeout=4)
            print('Foreground probe:', probe, flush=True)

            def edit(revision):
                pending = script.with_suffix('.tmp')
                pending.write_text(f'''local mv = require("malvado")
mv.import_globals()
local marker = process(function()
    local first = true
    while true do
        mv.draw.rect {{x = {20 + 30 * revision}, y = 40, width = 60, height = 60,
                      color = {'RED' if revision % 2 else 'BLUE'}}}
        frame()
        if first then
            print("PRESENTED {revision}")
            io.stdout:flush()
            first = false
        end
    end
end)
start(function() marker() end, {{title = "{TITLE}", width = 420, height = 240}})
''')
                stamp = time.monotonic()
                pending.replace(script)
                return stamp

            edit(0)
            watcher = sp.Popen([cli, 'run', '--watch', '--log-level', 'debug', script],
                               cwd=work, stdout=sp.PIPE, stderr=sp.STDOUT, text=True,
                               creationflags=sp.CREATE_NEW_PROCESS_GROUP)
            events = Queue()
            output = []

            def collect():
                for line in watcher.stdout:
                    output.append(line.rstrip())
                    events.put((time.monotonic(), line.strip()))

            def wait_marker(mark):
                end = time.monotonic() + 15
                while time.monotonic() < end:
                    try:
                        now, line = events.get(timeout=max(0, end - time.monotonic()))
                    except Empty:
                        break
                    if line == f'PRESENTED {mark}':
                        return now
                raise RuntimeError('\n'.join(output[-35:]))

            threading.Thread(target=collect, daemon=True).start()
            wait_marker(0)
            old = until(lambda: find_window(TITLE))
            assert old, 'No visible game HWND on this desktop'
            process_handles.append(open_process(0x100000, False, old[1]))
            assert process_handles[-1]
            assert set_window_pos(old[0], None, 100, 130, 600, 360, 0x14)  # no z-order or activation
            time.sleep(0.2)
            print('Adjusted initial geometry:', geometry(old[0]), flush=True)
            times = []
            for revision in range(1, 7):
                if probe:
                    set_foreground(probe[0])
                focus_before = get_foreground()
                stamp = edit(revision)
                ms = round((wait_marker(revision) - stamp) * 1000)
                new = until(lambda: find_window(TITLE, skip_pid=old[1]))
                assert new, 'No visible replacement HWND'
                time.sleep(0.15)
                focus_after = get_foreground()
                assert wait_single(process_handles[-1], 0) == 0
                process_handles.append(open_process(0x100000, False, new[1]))
                assert process_handles[-1]
                times.append(ms)
                print(f'Restart {revision}: {ms} ms, HWND {old[0]} -> {new[0]}, PID {old[1]} -> {new[1]}, '
                      f'focus {focus_before} -> {focus_after}, window bounds {geometry(new[0])}', flush=True)
                old = new
            watcher.send_signal(signal.CTRL_BREAK_EVENT)
            assert watcher.wait(timeout=8) == 0
            assert all(wait_single(handle, 0) == 0 for handle in process_handles)
            print(f'Save to first frame marker min/median/max: {min(times)}/{statistics.median(times)}/{max(times)} ms', flush=True)
            print('Console break returned 0; all seven game processes exited', flush=True)
        finally:
            if watcher and watcher.poll() is None:
                watcher.send_signal(signal.CTRL_BREAK_EVENT)
                try:
                    watcher.wait(timeout=7)
                except sp.TimeoutExpired:
                    watcher.kill()
                    watcher.wait(timeout=3)
            if editor_proc.poll() is None:
                editor_proc.terminate()
                editor_proc.wait(timeout=3)
            for handle in process_handles:
                if handle:
                    close_handle(handle)


if __name__ == '__main__':
    if sys.argv[1] == 'editor':
        editor()
    else:
        baseline(Path(sys.argv[1]).resolve())
