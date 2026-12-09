# Demo video script (target 2:30, hard max 3:00)

Record with OBS / SimpleScreenRecorder, 1080p. Terminal font ≥ 18 pt, dark theme.
Layout: tmux with 4 panes, all `ssh root@<vm-ip>` in `/data/tracerx`
(Pi: same, `BIN=./qnx-aarch64le`).

```
┌──────────────────────────┬──────────────────────────┐
│ A: scand (type scans)    │ B: watch status          │
├──────────────────────────┼──────────────────────────┤
│ C: tempd log / sim temp  │ D: TraceRx admin (browser)│
└──────────────────────────┴──────────────────────────┘
```

Before recording:
```sh
# host: backend + tunnel into the VM (keep running)
cd ~/Desktop/TraceRx-Backend/pharm_serialization
ALLOWED_HOSTS=127.0.0.1,localhost ../env/bin/python manage.py runserver 127.0.0.1:8000
ssh -R 8000:127.0.0.1:8000 root@<vm-ip>          # pane A, keeps the tunnel open
# VM: fresh logs. Do NOT delete outbox.jsonl*: seq = byte offset, so a new outbox
# reuses offsets the server already has and new events are silently de-duplicated away.
cd /data/tracerx && rm -f *.log && ./start.sh http://127.0.0.1:8000/edge/events/
# pane B
while true; do clear; cat /dev/tracerx; sleep 1; done
# pane C
tail -f tempd.log
```
Or run `./video-setup.sh <vm-ip>` on the host: it opens this whole layout in tmux.

## Shots

| Time | Show | Say |
|---|---|---|
| 0:00–0:20 | Title card / photo of the device | "1 in 10 medicines in low- and middle-income countries is substandard or falsified (WHO). Pharmacies and cold rooms often have no reliable internet. TraceRx Edge verifies every pack and guards the cold chain offline, on QNX." |
| 0:20–0:35 | `pidin ar \| grep -E "tracerxd\|tempd\|syncd"` | "Three small QNX processes: a resource manager that owns /dev/tracerx, a hard-periodic temperature monitor, and a store-and-forward uploader." |
| 0:35–1:20 | Pane A: paste scans from `data/demo_scans.txt` one by one. Pane B updates. | "Valid pack. Same serial again: DUPLICATE, a counterfeit signal. Expired. Recalled lot. A serial never commissioned. A bad check digit. All decided on-device in microseconds, no network." |
| 1:20–1:50 | Pane C: `echo 9.5 > sim_temp.txt` (Pi: warm the sensor in your hand). Alarm ON after 3 s, excursions +1. Then `echo 5.0 > sim_temp.txt`, alarm OFF. | "tempd runs SCHED_FIFO on an absolute-time 1 Hz loop. Three bad samples in a row trip the alarm; one spike doesn't." |
| 1:50–2:15 | Pane D: TraceRx admin → Edge events. Rows appear. Kill the tunnel, scan two packs, restart it: they arrive, no duplicates. | "Every event lands in TraceRx. If the link drops, the outbox keeps them; on reconnect they upload exactly once." |
| 2:15–2:30 | README architecture diagram | "Message passing, a resource manager, real-time scheduling: QNX doing what it's built for. TraceRx Edge." |

Tips: rehearse twice; cut dead time in editing; no secrets on screen (never `cat device.key`).
