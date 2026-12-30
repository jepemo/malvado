import json
import os
from pathlib import Path
import re
import selectors
import shutil
import signal
import statistics
import subprocess as sp
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent.parent
RUNNER = REPO / 'build-probe/malvado-run'
WINDOWS = REPO / 'build-probe/window-probe'

OPTIONS = '{title = "E0.1 test", width = 420, height = 240, game_width = 210, game_height = 120}'
MAKE_CHILD = '''
assert(os.execute('sleep 120 </dev/null >/dev/null 2>&1 & echo $! > old-child.pid'))
'''
OLD = '''
local mv = require("malvado")
assert(_G.old_value == nil)
_G.old_value = {name = "old generation"}
''' + MAKE_CHILD + '''
local actor = mv.process(function(self)
    local image = mv.load_image("fixtures/red.png")
    local font = mv.load_font {path = "fixtures/fonts/AnonymousPro-Bold.ttf", size = 20}
    local sound = mv.load_sound("fixtures/silence.wav")
    local voice = assert(mv.play_sound(sound))
    mv.pause_sound(voice)
    local music = mv.load_music("fixtures/silence.ogg", {loop = true})
    mv.play_music(music)
    mv.pause_music(music)
    local sprite = mv.process(function(subject)
        subject.graph, subject.x, subject.y, subject.blend = image, 172, 92, "multiply"
        while true do mv.frame() end
    end)
    sprite()
    mv.set_window_position(150, 200)
    mv.set_window_size(600, 360)
    while true do
        mv.draw.rect {x = 20, y = 40, width = 60, height = 50, color = {255, 0, 0, 255}}
        mv.draw.text {text = "First generation", x = 20, y = 10, font = font}
        mv.frame()
    end
end)
mv.start(function() actor() end, OPTIONS)
'''.replace('OPTIONS', OPTIONS)
NEW = '''
local mv = require("malvado")
assert(_G.old_value == nil)
local actor = mv.process(function()
    for _ = 1, 45 do
        mv.draw.rect {x = 110, y = 40, width = 60, height = 50, color = {0, 0, 255, 255}}
        mv.frame()
    end
end)
mv.start(function() actor() end, OPTIONS)
print("SECOND DONE")
'''.replace('OPTIONS', OPTIONS)


def until(fn, deadline=3):
    stop = time.monotonic() + deadline
    while time.monotonic() < stop:
        val = fn()
        if val:
            return val
        time.sleep(0.01)
    raise AssertionError('condition did not become true before deadline')


def pid_file(work, name):
    path = work / name
    return until(lambda: int(path.read_text().strip()) if path.exists() and path.stat().st_size else None)


def proc_gone(pid):
    return not sp.run(['ps', '-p', str(pid), '-o', 'pid='], capture_output=True, check=False).stdout.strip()


def group_gone(pgid):
    try:
        os.killpg(pgid, 0)
        return False
    except ProcessLookupError:
        return True


def window_for(pid):
    with sp.Popen([WINDOWS], stdout=sp.PIPE, text=True) as monitor:
        try:
            found = until(lambda: next((w for w in json.loads(monitor.stdout.readline())['windows'] if w['pid'] == pid), None))
            return found
        finally:
            monitor.terminate()


class Host:
    def __init__(self, work):
        self.work = work
        self.log = work / 'runner.log'
        request, self.write = os.pipe()
        self.read, reply = os.pipe()
        with self.log.open('w') as log:
            self.proc = sp.Popen([RUNNER, 'old.lua', 'new.lua'], cwd=work, stdout=log, stderr=sp.STDOUT,
                                 process_group=0, pass_fds=(request, reply),
                                 env=dict(os.environ, E01_PROBE_READ_FD=str(request), E01_PROBE_WRITE_FD=str(reply)))
        os.close(request)
        os.close(reply)
        self.pid = self.proc.pid

    def receive(self, timeout=3):
        with selectors.DefaultSelector() as selector:
            selector.register(self.read, selectors.EVENT_READ)
            if not selector.select(timeout):
                return None
        value = os.read(self.read, 1)
        if not value:
            raise AssertionError(self.log.read_text())
        return value

    def send(self, value):
        os.write(self.write, value)

    def kill_group(self, sig):
        os.killpg(self.pid, sig)

    def close(self):
        if not group_gone(self.pid):
            self.kill_group(signal.SIGKILL)
        if self.proc.poll() is None:
            self.proc.kill()
        self.proc.wait(timeout=3)
        os.close(self.read)
        os.close(self.write)


def compatible(work):
    (work / 'old.lua').write_text(OLD)
    (work / 'new.lua').write_text(NEW)
    host = Host(work)
    try:
        assert host.receive() == b'F'
        time.sleep(0.15)
        first = window_for(host.pid)
        child = pid_file(work, 'old-child.pid')
        assert os.getpgid(child) == host.pid
        sent = time.monotonic()
        host.send(b'R')
        assert host.receive() == b'R'
        assert host.receive() == b'C'
        assert os.getpgid(host.pid) != host.pid
        host.kill_group(signal.SIGTERM)
        until(lambda: proc_gone(child) and group_gone(host.pid))
        host.send(b'N')
        assert host.receive() == b'F'
        elapsed = (time.monotonic() - sent) * 1000
        time.sleep(0.15)
        second = window_for(host.pid)
        assert first['id'] == second['id'], (first, second)
        assert all(abs(first['bounds'][k] - second['bounds'][k]) <= 4 for k in first['bounds']), (first, second)
        assert host.proc.wait(timeout=5) == 0
        logs = host.log.read_text()
        contexts = re.findall(r'PROBE CONTEXT (\S+)', logs)
        assert len(set(contexts)) == 2, logs
        resources = re.findall(r'PROBE RESOURCES (\S+) ([0-9 ]+)', logs)
        assert len(resources) == 4, logs
        first_count, between, second_count, after = [list(map(int, counts.split())) for _, counts in resources]
        assert first_count[:3] == [1, 1, 1] and first_count[3] > 0 and first_count[4:6] == [1, 1], resources
        assert first_count[6] > 0 and first_count[7:] == [0, 1], resources
        assert between == after == [0] * 9, resources
        assert second_count == [0, 0, 0, 0, 0, 1, 0, 0, 0], resources
        samples = re.findall(r'PROBE GEOMETRY ([0-9 -]+) PIXELS ([0-9 ]+)', logs)
        assert len(samples) == 2, logs
        assert samples[0][0] == samples[1][0], samples
        old_pixels, new_pixels = [list(map(int, sample[1].split())) for sample in samples]
        assert old_pixels[0] > old_pixels[2] and new_pixels[3] < new_pixels[5], samples
        assert old_pixels[:3] != new_pixels[:3] and old_pixels[3:] != new_pixels[3:], samples
        assert 'SECOND DONE' in logs
        print(f'Identical GLFW bounds {samples[0][0]}; verified changed render-target pixels {old_pixels} -> {new_pixels}')
        print(f'Same WindowServer ID {first["id"]}, same PID {host.pid}, Cocoa bounds {first["bounds"]} -> {second["bounds"]}; request to next frame {elapsed:.1f} ms')
        print(f'Fresh Lua globals and contexts {contexts}; resource counts {resources}; child {child} gone')
        return elapsed
    except Exception:
        print(host.log.read_text(), file=sys.stderr)
        raise
    finally:
        host.close()


def emergency(work, phase):
    yield_body = '''
local blocking = mv.process(function()
    while not io.open("block", "r") do mv.frame() end
    assert(io.open("blocked.pid", "w")):close()
    while true do end
end)
mv.start(function() blocking() end, OPTIONS)
'''.replace('OPTIONS', OPTIONS)
    cleanup_body = '''
_G.never_finalize = setmetatable({}, {__gc = function()
    assert(io.open("blocked.pid", "w")):close()
    while true do end
end})
local game = mv.process(function() while true do mv.frame() end end)
mv.start(function() game() end, OPTIONS)
'''.replace('OPTIONS', OPTIONS)
    init_body = '''
assert(io.open("blocked.pid", "w")):close()
while true do end
'''
    (work / 'old.lua').write_text('local mv = require("malvado")\n' + MAKE_CHILD + {
        'initialization': init_body, 'game': yield_body, 'cleanup': cleanup_body,
    }[phase])
    (work / 'new.lua').write_text(NEW)
    host = Host(work)
    try:
        child = pid_file(work, 'old-child.pid')
        if phase != 'initialization':
            assert host.receive() == b'F'
        if phase == 'game':
            (work / 'block').touch()
        if phase != 'cleanup':
            until(lambda: (work / 'blocked.pid').exists())
        host.send(b'R')
        if phase == 'cleanup':
            assert host.receive() == b'R'
            until(lambda: (work / 'blocked.pid').exists())
        assert host.receive(timeout=0.25) is None
        host.kill_group(signal.SIGKILL)
        assert host.proc.wait(timeout=3) == -signal.SIGKILL
        until(lambda: proc_gone(child) and group_gone(host.pid))
        replacement = sp.run([RUNNER, 'new.lua'], cwd=work, timeout=6, capture_output=True, text=True)
        assert replacement.returncode == 0 and 'SECOND DONE' in replacement.stdout, replacement.stderr
        print(f'Blocked {phase}: deadline expired, PID {host.pid} and child {child} reaped; clean replacement completed')
    except Exception:
        print(host.log.read_text(), file=sys.stderr)
        raise
    finally:
        host.close()


if __name__ == '__main__':
    elapsed = []
    for phase in sys.argv[1:]:
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            shutil.copytree(REPO / 'tests/fixtures', work / 'fixtures')
            if phase == 'compatible':
                elapsed.append(compatible(work))
            else:
                emergency(work, phase)
    if elapsed:
        print(f'Prototype request to next frame marker: {min(elapsed):.1f}/{statistics.median(elapsed):.1f}/{max(elapsed):.1f} ms min/median/max')
