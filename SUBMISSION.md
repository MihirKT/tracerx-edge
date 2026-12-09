# TraceRx Edge — Devpost submission

**Name:** TraceRx Edge
**Pitch:** Offline pharma pack verification and cold-chain monitoring on QNX 8.0. Catches counterfeit, expired and recalled packs at the shelf, and syncs the evidence to the cloud when the network is back.
**Category:** Robotics & Medical
**Built with:** qnx, c, qemu, libcurl, django, django-rest-framework, python, gs1

---

## About the project (paste into Devpost)

## Inspiration
The WHO estimates that 1 in 10 medicines in low- and middle-income countries is substandard or falsified, and vaccines, insulin and biologics spoil quietly outside 2–8 °C. Serialization laws (US DSCSA, EU FMD) give every pack a unique GS1 DataMatrix code, but checking it usually needs a live connection to a central system. Cold rooms and rural clinics are exactly where that connection fails. We build TraceRx, a platform that helps pharma companies get serialization-ready, and wanted the last metre: a small, deterministic device at the shelf that keeps working when the network doesn't.

## What it does
- **Scan a pack:** parses the GS1 element string (GTIN, expiry, lot, serial), validates the GTIN check digit and checks the pack against an on-device registry. Verdict: `VALID`, `DUPLICATE` (same serial seen twice, a counterfeit signal), `EXPIRED`, `RECALLED`, `UNKNOWN` (never commissioned) or `BADCODE`. Anything not valid raises the alarm.
- **Guard the cold chain:** samples temperature at a fixed 1 Hz; 3 consecutive readings outside 2–8 °C start an excursion. One spike doesn't.
- **Live status:** `cat /dev/tracerx` shows scan counts, last scan, temperature and alarm state.
- **Store and forward:** every event goes to an append-only outbox and uploads to the TraceRx backend when the network is there. Retries never create duplicates.

## How we built it
Plain C11 on **QNX SDP 8.0**, built with `qcc`, running on a QNX 8.0 x86_64 QEMU image made with `mkqnximage`. Four small processes:
- **`tracerxd`**: a QNX resource manager that owns `/dev/tracerx`. `io_read` serves the status snapshot; `message_attach` receives typed messages from the other processes.
- **`scand` / `tempd`**: open `/dev/tracerx` and push every event with `MsgSend()`. On QNX a file descriptor *is* a connection ID, so this is synchronous, priority-inheriting IPC with no extra plumbing.
- **`tempd`**: runs `SCHED_FIFO` with an absolute-time `clock_nanosleep(TIMER_ABSTIME)` loop, so the sampling period doesn't drift under load.
- **`syncd`**: uploads with the libcurl that ships in the QNX SDP. Each event's sequence number is its byte offset in the outbox; the server keeps `(device, seq)` unique, so a resent batch is a no-op. The offset is committed atomically (tmp + rename) only after HTTP 200.
- **Backend:** a new `edge` app in our Django/DRF TraceRx backend: per-device API keys stored only as SHA-256 hashes, a validated ingest endpoint, idempotent writes.

Hardware access sits behind one header (`hal.h`). In QEMU the scanner reads scans from stdin and the sensor reads a file, so the demo can drive them. Everything above that layer is the real code; a Raspberry Pi 5 layer (USB 2D scanner, I2C temperature sensor, GPIO LED/buzzer) is the next step.

## Where QNX is used (for reviewers)
| File | QNX APIs |
|---|---|
| `src/tracerxd.c` | `dispatch_create`, `resmgr_attach("/dev/tracerx")`, `iofunc_func_init`, `iofunc_read_verify`, `message_attach`, `MsgReply`, `MsgError` |
| `src/notify.c` | `open("/dev/tracerx")` + `MsgSend()` (fd used as connection ID) |
| `src/trx_msg.h` | message types above `_IO_MAX` |
| `src/tempd.c` | `sched_setscheduler(SCHED_FIFO)`, `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)` |
| `src/syncd.c` | libcurl from the QNX SDP target libraries |
| `Makefile` | `qcc -Vgcc_ntox86_64` (QEMU target); `qcc -Vgcc_ntoaarch64le` also builds for aarch64le |

The demo video shows it running on QNX 8.0: `pidin` listing the processes, `cat /dev/tracerx` updating live, and events arriving in TraceRx.

## Build and run
- **QNX version:** QNX SDP 8.0 (non-commercial license)
- **Target:** QNX 8.0 x86_64 on QEMU (`mkqnximage --type=qemu --arch=x86_64`). The aarch64le build compiles but has not run on hardware yet.
- **Toolchain:** `qcc` (GCC 12.2) from QNX SDP 8.0
- Full steps in the repository README: `make qnx-x86`, copy to the target, `./start.sh`.

## Challenges
- Getting the resource manager's read path right: the reply buffer must outlive the handler.
- Making sync correct on a bad network: at-least-once delivery from the device plus idempotent storage on the server gives exactly one record per event.
- GS1 edge cases: variable-length fields with GS separators, check digits, and "day 00" expiry meaning end of month.

## Accomplishments
- End to end on QNX 8.0: scan, verdict, `/dev/tracerx`, TraceRx database.
- Unit tests for the parser, verifier, alarm logic and outbox batching; backend tests for device auth and idempotent ingest.

## What we learned
QNX message passing makes "talk to a driver" and "talk to another process" the same thing. A device file turned out to be the most natural status API we could have picked.

## What's next
- A Raspberry Pi 5 hardware layer: real 2D scanner, I2C temperature sensor, LED and buzzer.
- Signed registry and recall updates pushed from TraceRx.
- TLS with pinned certificates and a tamper-evident outbox.
