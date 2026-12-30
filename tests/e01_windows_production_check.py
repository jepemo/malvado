"""Run the production watcher checks with the app-local Mesa SDK."""

import os
from pathlib import Path
import sys
import tempfile

from cli_installed import check_graphical_watch_retained

sdk_cli = Path(sys.argv[1]).resolve()
sdk_runner = sdk_cli.parent.parent / "libexec" / "malvado" / "malvado-run.exe"
with tempfile.TemporaryDirectory() as work:
    # Export relocation does not copy the development SDK's app-local Mesa DLLs;
    # the full graphical export suite is verified separately on macOS and Linux.
    print('Running retained window checks', flush=True)
    check_graphical_watch_retained(sdk_cli, sdk_runner, Path(work), os.environ.copy())
    print('Installed retained-window lifecycle checks passed', flush=True)

from e01_windows_retained_latency import retained
retained(sdk_cli)
