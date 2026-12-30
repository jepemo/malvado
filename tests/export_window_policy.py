#!/usr/bin/env python3
"""Verify the X11 size hints of a real exported Lua player."""
# Malvado 2; SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time


def verify(cli, work):
    elsewhere = work / 'elsewhere'
    elsewhere.mkdir()
    for policy in ('omitted', 'false', 'true'):
        project = work / policy
        project.mkdir()
        window = '' if policy == 'omitted' else f'[window]\nresizable = {policy}\n'
        (project / 'malvado.toml').write_text('[project]\nlanguage = "lua"\n' + window)
        title = 'Export window policy ' + policy
        (project / 'main.lua').write_text(f'''
local mv = require("malvado")
local task = mv.process(function()
    for _ = 1, 600 do mv.frame() end
end)
return {{title = "{title}", width = 320, height = 240, init = function() task() end}}
''')
        exported = work / f'export-{policy}'
        subprocess.run([cli, 'export', exported], cwd=project, check=True, timeout=20)
        with subprocess.Popen([exported / 'game'], cwd=elsewhere) as player:
            try:
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline and player.poll() is None:
                    windows = subprocess.run(
                        ['xdotool', 'search', '--onlyvisible', '--name', f'^{title}$'],
                        capture_output=True, text=True, timeout=2).stdout.split()
                    if len(windows) == 1:
                        hints = subprocess.check_output(
                            ['xprop', '-id', windows[0], 'WM_NORMAL_HINTS'],
                            text=True, timeout=2)
                        sizes = dict(re.findall(
                            r'program specified (minimum|maximum) size: (\d+ by \d+)', hints))
                        fixed = bool(sizes) and sizes.get('minimum') == sizes.get('maximum')
                        if fixed != (policy == 'false'):
                            raise RuntimeError(f'{policy}: unexpected OS size hints:\n{hints}')
                        if fixed and sizes['minimum'] != '320 by 240':
                            raise RuntimeError(f'{policy}: wrong fixed size:\n{hints}')
                        print(f'PASS: packaged window resizable={policy}', flush=True)
                        break
                    time.sleep(0.05)
                else:
                    raise RuntimeError(f'{policy}: packaged player window did not appear')
            finally:
                if player.poll() is None:
                    player.kill()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='malvado-export-window-') as directory:
        verify(Path(sys.argv[1]).resolve(), Path(directory))
