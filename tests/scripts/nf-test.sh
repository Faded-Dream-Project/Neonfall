#!/bin/bash
# Common helpers for driving Neonfall under Xvfb with xdotool input injection.
# Usage: source nf-test.sh  (from any directory)
#
# The app window is 1280x720 mapped at (0,0) of the 1920x1080 Xvfb screen.
# All injected mouse coords must be inside the window.

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TOOLS=$ROOT/third_party/tools/usr
export DISPLAY=:99
export LD_LIBRARY_PATH=$TOOLS/lib/x86_64-linux-gnu
export PATH=$TOOLS/bin:$PATH

nf_start_app() {   # args: <extra neonfall args...>  — runs in background
    cd "$ROOT" || exit 1
    pkill -f "$ROOT/neonfall" 2>/dev/null; sleep 0.2
    NF_LOG=/tmp/nf_app.$$.log
    "$ROOT/neonfall" "$@" > "$NF_LOG" 2>&1 &
    NF_PID=$!
    for i in $(seq 1 40); do
        # only accept a window that belongs to THIS process
        NF_WIN=$(xdotool search --pid "$NF_PID" --name NEONFALL 2>/dev/null | head -1)
        [ -n "$NF_WIN" ] && break
        sleep 0.1
    done
    if [ -z "${NF_WIN:-}" ]; then echo "FATAL: app window not found"; tail -5 /tmp/nf_app.log; return 1; fi
    NF_X=$(xdotool getwindowgeometry --shell "$NF_WIN" | grep '^X=' | cut -d= -f2)
    NF_Y=$(xdotool getwindowgeometry --shell "$NF_WIN" | grep '^Y=' | cut -d= -f2)
    echo "app pid=$NF_PID win=$NF_WIN at $NF_X,$NF_Y"
}

nf_stop_app() {
    [ -n "${NF_PID:-}" ] && kill "$NF_PID" 2>/dev/null && wait "$NF_PID" 2>/dev/null
    NF_PID=""; NF_WIN=""
}

nf_collect_shots() {   # move TakeScreenshot output into shots/
    cd "$ROOT" || return 1
    mkdir -p shots
    mv shot_*.png shots/ 2>/dev/null
    ls shots/ 2>/dev/null | tail -20
}

# frame rate is 60fps (or wall-clock clamped); screenshot cadence is every 120
# frames => ~2s per shot. sleep_until uses real seconds.
nf_key()   { xdotool windowfocus "$NF_WIN" >/dev/null 2>&1; xdotool key --clearmodifiers "$1"; }
nf_click() { xdotool click "$1"; }
nf_move()  { xdotool mousemove "$1" "$2"; }           # screen coords
nf_move_local() { xdotool mousemove $((NF_X + $1)) $((NF_Y + $2)); }  # window coords
nf_wheel() { local n=$1 dir=$2; for ((i=0;i<n;i++)); do xdotool click "$dir"; sleep 0.1; done; }
nf_drag() {  # from WINDOW-LOCAL $1,$2 to $3,$4 with button $5 (steps of ~20px, 40ms)
    local x1=$(( NF_X + $1 )) y1=$(( NF_Y + $2 )) x2=$(( NF_X + $3 )) y2=$(( NF_Y + $4 )) btn=$5 steps
    steps=$(( ( ${x2#-} > ${y2#-} ? ${x2#-} : ${y2#-} ) ))
    steps=$(( (steps + 19) / 20 ))
    [ "$steps" -lt 1 ] && steps=1
    xdotool mousemove "$x1" "$y1"
    xdotool mousedown "$btn"
    for ((i=1; i<=steps; i++)); do
        xdotool mousemove $(( x1 + (x2-x1)*i/steps )) $(( y1 + (y2-y1)*i/steps ))
        sleep 0.04
    done
    xdotool mouseup "$btn"
}
