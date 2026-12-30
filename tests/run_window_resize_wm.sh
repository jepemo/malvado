#!/bin/sh
set -eu

if [ "$#" -lt 1 ]; then
    echo "usage: $0 COMMAND [ARGS...]" >&2
    exit 2
fi

xvfb-run -a -s "-screen 0 1280x1024x24" sh -c '
    openbox >/dev/null 2>&1 &
    wm_pid=$!
    trap "kill \"$wm_pid\" 2>/dev/null || true" EXIT HUP INT TERM
    sleep 1
    MALVADO_EXPECT_WINDOW_MANAGER=1 "$@"
' sh "$@"
