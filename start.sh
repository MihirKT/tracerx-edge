#!/bin/sh
# Start TraceRx Edge daemons on the QNX target.
#   ./start.sh                     -> tracerxd + tempd (offline)
#   ./start.sh http://host:8000/edge/events/   -> also syncd (needs ./device.key)
# BIN=./qnx-aarch64le ./start.sh   on the Pi.
cd "$(dirname "$0")" || exit 1
BIN=${BIN:-./qnx-x86_64}

slay -f tracerxd tempd syncd 2>/dev/null
"$BIN/tracerxd" >/dev/null 2>>tracerxd.log &
sleep 1
[ -f sim_temp.txt ] || echo 5.0 > sim_temp.txt
"$BIN/tempd" outbox.jsonl >/dev/null 2>>tempd.log &

if [ -n "$1" ]; then
    if [ -f device.key ]; then
        TRACERX_DEVICE_KEY=$(cat device.key) "$BIN/syncd" "$1" outbox.jsonl >>syncd.log 2>&1 &
    else
        echo "no device.key: sync not started" >&2
    fi
fi

echo "TraceRx Edge running.  status: cat /dev/tracerx"
echo "scan:  $BIN/scand data/serials.txt data/recalls.txt outbox.jsonl"
