#!/usr/bin/env bash
# Malvado 2; SPDX-License-Identifier: Apache-2.0
set -euo pipefail

cli=${1:?Expected the installed SDK CLI}
downloads=${2:?Expected the built example downloads directory}
root=$(cd "$(dirname "$0")/../.." && pwd)
export LIBGL_ALWAYS_SOFTWARE=1
xvfb-run -a -e /dev/stderr -s '-screen 0 1280x1024x24 -noreset' bash -euc '
  if ! timeout 10 bash -c "until xdotool getdisplaygeometry >/dev/null 2>&1; do sleep 0.1; done"; then
    echo "Cannot connect to Xvfb on $DISPLAY" >&2
    exit 1
  fi
  openbox &
  openbox_pid=$!
  trap '\''kill "$openbox_pid" 2>/dev/null || true'\'' EXIT
  if ! timeout 10 bash -c '\''until wmctrl -m >/dev/null 2>&1; do kill -0 "$1" || exit 1; sleep 0.1; done'\'' bash "$openbox_pid"; then
    echo "Openbox did not start on $DISPLAY" >&2
    exit 1
  fi
  (
    cd "$1"
    MALVADO_INVENTORY_ASSETS=1 MALVADO_INVENTORY_WINDOWED=1 \
      timeout 15 "$2" run tests/lua_module_inventory.lua
  )
  python3 "$1/tests/docs_examples.py" "$2" "$3"
' bash "$root" "$(realpath "$cli")" "$(realpath "$downloads")"
