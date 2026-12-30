"""One-off Windows experiment for #135; does not change the watcher."""

import ctypes as c
from ctypes import wintypes as w
import json
from pathlib import Path
from queue import Queue
import shutil
import subprocess as sp
import sys
import tempfile
import threading
import time


LUA_HOST = r'''
while true do
    local command = io.read("*l")
    if command == "start" then
        local exec = 'start "" /b "%PROBE_PYTHON%" worker.py execute >NUL 2>&1 <NUL'
        local pipe = 'start "" /b "%PROBE_PYTHON%" worker.py popen >NUL 2>&1 <NUL'
        assert(os.execute(exec))
        local f = assert(io.popen(pipe))
        assert(f:close())
        print("READY")
    elseif command == "ping" then
        print("PONG")
    elseif command == "quit" then
        return
    else
        error("unexpected command")
    end
    io.stdout:flush()
end
'''


def worker(label):
    child = sp.Popen([sys.executable, __file__, 'sleep'], stdin=sp.DEVNULL,
                     stdout=sp.DEVNULL, stderr=sp.DEVNULL)
    marker = Path(label + '.tmp')
    marker.write_text(json.dumps([__import__('os').getpid(), child.pid]))
    marker.replace(label + '.json')
    child.wait(timeout=120)


class ProcessList(c.Structure):
    _fields_ = [('assigned', w.DWORD), ('listed', w.DWORD), ('pids', c.c_size_t * 64)]


def win_api():
    kernel = c.WinDLL('kernel32', use_last_error=True)
    signatures = {
        'CreateJobObjectW': ([c.c_void_p, w.LPCWSTR], w.HANDLE),
        'AssignProcessToJobObject': ([w.HANDLE, w.HANDLE], w.BOOL),
        'QueryInformationJobObject': ([w.HANDLE, c.c_int, c.c_void_p, w.DWORD, c.c_void_p], w.BOOL),
        'OpenProcess': ([w.DWORD, w.BOOL, w.DWORD], w.HANDLE),
        'IsProcessInJob': ([w.HANDLE, w.HANDLE, c.POINTER(w.BOOL)], w.BOOL),
        'WaitForSingleObject': ([w.HANDLE, w.DWORD], w.DWORD),
        'TerminateProcess': ([w.HANDLE, w.UINT], w.BOOL),
        'TerminateJobObject': ([w.HANDLE, w.UINT], w.BOOL),
        'CloseHandle': ([w.HANDLE], w.BOOL),
    }
    for name, (arguments, result) in signatures.items():
        function = getattr(kernel, name)
        function.argtypes = arguments
        function.restype = result
    return kernel


def checked(result):
    if not result:
        raise c.WinError(c.get_last_error())
    return result


def job_members(kernel, job):
    result = ProcessList()
    BASIC_PROCESS_ID_LIST = 3
    checked(kernel.QueryInformationJobObject(job, BASIC_PROCESS_ID_LIST,
                                              c.byref(result), c.sizeof(result), None))
    assert result.assigned == result.listed
    return set(result.pids[:result.listed])


def terminate_member(kernel, job, pid):
    ACCESS = 0x100000 | 0x1000 | 1  # synchronize, query, terminate
    handle = kernel.OpenProcess(ACCESS, False, pid)
    if not handle and c.get_last_error() == 87:  # no process with this PID
        return
    checked(handle)
    try:
        still_in_job = w.BOOL()
        checked(kernel.IsProcessInJob(handle, job, c.byref(still_in_job)))
        if still_in_job.value and kernel.WaitForSingleObject(handle, 0) != 0:
            if not kernel.TerminateProcess(handle, 1):
                assert kernel.WaitForSingleObject(handle, 0) == 0
            assert kernel.WaitForSingleObject(handle, 3000) == 0
    finally:
        checked(kernel.CloseHandle(handle))


def wait_for_marker(work, label):
    path = work / (label + '.json')
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if path.exists():
            return set(json.loads(path.read_text()))
        time.sleep(0.02)
    raise RuntimeError(f'{label} did not launch its process tree')


def verify(runner):
    import os

    kernel = win_api()
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        shutil.copyfile(__file__, work / 'worker.py')
        (work / 'host.lua').write_text(LUA_HOST)
        job = checked(kernel.CreateJobObjectW(None, None))
        host = sp.Popen([runner, '--headless', 'host.lua'], cwd=work,
                        env=dict(os.environ, PROBE_PYTHON=sys.executable),
                        stdin=sp.PIPE, stdout=sp.PIPE, text=True)
        messages = Queue()

        def read_output():
            for line in host.stdout:
                messages.put(line.strip())

        def send(command, expected):
            host.stdin.write(command + '\n')
            host.stdin.flush()
            assert messages.get(timeout=15) == expected

        threading.Thread(target=read_output, daemon=True).start()
        try:
            checked(kernel.AssignProcessToJobObject(job, int(host._handle)))
            for generation in range(1, 4):
                send('start', 'READY')
                members = wait_for_marker(work, 'execute') | wait_for_marker(work, 'popen')
                assert len(members) == 4
                assert job_members(kernel, job) == members | {host.pid}
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline:
                    remaining = job_members(kernel, job) - {host.pid}
                    if not remaining:
                        break
                    for pid in remaining:
                        terminate_member(kernel, job, pid)
                assert job_members(kernel, job) == {host.pid}
                send('ping', 'PONG')
                print(f'Generation {generation}: all four Lua descendants exited; host {host.pid} replied', flush=True)
                for label in ('execute', 'popen'):
                    (work / (label + '.json')).unlink()
            host.stdin.write('quit\n')
            host.stdin.flush()
            assert host.wait(timeout=8) == 0
        finally:
            kernel.TerminateJobObject(job, 1)
            if host.poll() is None:
                host.kill()
                host.wait(timeout=5)
            checked(kernel.CloseHandle(job))


if __name__ == '__main__':
    if sys.argv[1] == 'sleep':
        time.sleep(120)
    elif sys.argv[1] in ('execute', 'popen'):
        worker(sys.argv[1])
    else:
        verify(Path(sys.argv[1]).resolve())
