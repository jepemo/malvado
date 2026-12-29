#!/bin/sh
set -eu

if [ "$#" -ne 2 ]; then
    echo "usage: $0 WINDOW_RESIZE_TEST CASE" >&2
    exit 2
fi

window_resize_test=$1
test_case=$2

xvfb-run -a -s "-screen 0 1280x1024x24" sh -c '
    openbox >/dev/null 2>&1 &
    wm_pid=$!
    trap "kill \"$wm_pid\" 2>/dev/null || true" EXIT HUP INT TERM
    sleep 1
    MALVADO_EXPECT_WINDOW_MANAGER=1 "$1" "$2"
' sh "$window_resize_test" "$test_case"
