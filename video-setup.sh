#!/bin/bash
# Host-side: open the 4-pane demo layout in tmux (see DEMO.md).
#   ./video-setup.sh <vm-ip>
# Window "demo": A scand shell (+ tunnel) | B live /dev/tracerx | C tempd log | D spare shell
# Window "server": Django dev server for TraceRx on 127.0.0.1:8000
set -euo pipefail
VM=${1:?usage: $0 <vm-ip>}
S=trx
BACKEND=~/Desktop/TraceRx-Backend/pharm_serialization
SSH="ssh -t -o StrictHostKeyChecking=accept-new"

tmux kill-session -t "$S" 2>/dev/null || true
tmux new-session -d -s "$S" -n server \
  "cd $BACKEND && ALLOWED_HOSTS=127.0.0.1,localhost ../env/bin/python manage.py runserver 127.0.0.1:8000"
sleep 3

# A: owns the reverse tunnel, starts the daemons, leaves a shell for typing scans
tmux new-window -t "$S" -n demo \
  "$SSH -R 8000:127.0.0.1:8000 root@$VM 'cd /data/tracerx && rm -f *.log && ./start.sh http://127.0.0.1:8000/edge/events/; exec sh'"
sleep 2
tmux split-window -h -t "$S:demo" \
  "$SSH root@$VM 'cd /data/tracerx; while true; do clear; cat /dev/tracerx; sleep 1; done'"
tmux split-window -v -t "$S:demo.0" \
  "$SSH root@$VM 'cd /data/tracerx; sleep 2; tail -f tempd.log'"
tmux split-window -v -t "$S:demo.2" \
  "$SSH root@$VM 'cd /data/tracerx; exec sh'"
tmux select-pane -t "$S:demo.0"
tmux attach -t "$S:demo"
