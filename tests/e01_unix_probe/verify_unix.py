import os
from pathlib import Path
import selectors
import signal
import subprocess
import time


def request(host, value):
    host.stdin.write(value + '\n')
    host.stdin.flush()
    with selectors.DefaultSelector() as selector:
        selector.register(host.stdout, selectors.EVENT_READ)
        assert selector.select(3), f'No response for {value}'
    return host.stdout.readline().strip()


def wait_for_group_exit(pgid, pids):
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        outstanding = [pid for pid in pids if subprocess.run(
            ['ps', '-p', str(pid), '-o', 'pid='],
            capture_output=True, check=False,
        ).stdout.strip()]
        if not outstanding:
            try:
                os.killpg(pgid, 0)
            except ProcessLookupError:
                return
        time.sleep(0.02)
    raise AssertionError(f'Group {pgid} did not disappear; outstanding {outstanding}')


if os.getsid(0) != os.getpid():
    os.setsid()

host = subprocess.Popen([Path.cwd() / 'unix_host'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                        text=True, env=dict(os.environ, WATCH_PID_FILE='execute.pid'), process_group=0)
try:
    for i in range(3):
        pid, generation_group, execute_pid, popen_pid = map(int, request(host, 'start').split())
        assert pid == host.pid == generation_group
        assert os.getpgid(execute_pid) == os.getpgid(popen_pid) == generation_group
        assert request(host, 'release') == f'released {pid} {os.getpgrp()}'
        os.killpg(generation_group, signal.SIGTERM)
        wait_for_group_exit(generation_group, [execute_pid, popen_pid])
        assert request(host, 'ping') == f'pong {pid}'
        print(f'Generation {i + 1}: Lua children {execute_pid}, {popen_pid} gone; host {pid} responsive')
    host.stdin.write('quit\n')
    host.stdin.flush()
    assert host.wait(timeout=3) == 0
finally:
    try:
        os.killpg(host.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    if host.poll() is None:
        host.kill()
        host.wait(timeout=3)
    Path('execute.pid').unlink(missing_ok=True)
