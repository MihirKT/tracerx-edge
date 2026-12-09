# TraceRx Edge — Devpost write-up (draft)

**Tagline:** Offline pack verification and cold-chain monitoring for pharmacies and cold rooms, on QNX.

## Inspiration
Falsified and degraded medicines kill. Serialization laws (DSCSA, EU FMD) give every pack a unique GS1 DataMatrix code, but checking it usually needs a live connection to a central repository, and cold rooms are exactly where Wi-Fi is worst. We build TraceRx, a platform that helps pharma companies get serialization-ready. We wanted the last metre: a small, deterministic device at the shelf that keeps working when the network doesn't.

## What it does
- **Scan a pack** (2D barcode scanner): parses the GS1 element string (GTIN, expiry, lot, serial), validates the GTIN check digit, and checks the pack against an on-device registry in microseconds. Result: `VALID`, `DUPLICATE` (same serial seen twice, a counterfeit signal), `EXPIRED`, `RECALLED`, `UNKNOWN` (never commissioned) or `BADCODE`. LED + buzzer for anything not valid.
- **Guard the cold chain:** samples temperature at a fixed 1 Hz; 3 consecutive readings outside 2–8 °C raise an excursion alarm. One spike doesn't.
- **Live status:** `cat /dev/tracerx` shows counts, last scan, temperature and alarm state.
- **Store and forward:** every event goes to an append-only outbox and uploads to TraceRx when the network is there. Retries never duplicate.

## How we built it
Plain C11, no frameworks, on **QNX SDP 8.0** (x86_64 VM, Raspberry Pi 5 target).
- **`tracerxd`**: a QNX **resource manager** that owns `/dev/tracerx`. `io_read` serves the status snapshot; `message_attach` receives typed messages.
- **`scand` / `tempd`**: open `/dev/tracerx` and push every event with **`MsgSend()`**. On QNX the fd *is* the connection ID, so it's synchronous, priority-inheriting IPC.
- **`tempd`**: **`SCHED_FIFO`** priority, `clock_nanosleep(TIMER_ABSTIME)` loop, so the period doesn't drift with load.
- **`syncd`**: libcurl from the QNX SDP. Each event's sequence number is its byte offset in the outbox; the server keeps `(device, seq)` unique, so a resent batch is a no-op. The offset is committed atomically (tmp + rename) only after HTTP 200.
- **Backend:** a new `edge` app in our Django/DRF TraceRx backend: per-device API keys stored as SHA-256 only, a validated ingest endpoint, idempotent writes.
- Hardware boundary is one header (`hal.h`): simulated scanner/sensor in the VM, USB HID scanner + I2C sensor + GPIO on the Pi.

## Challenges
- Getting the resource manager's read path right: the reply buffer must outlive the handler.
- Making sync correct under bad networks: at-least-once delivery from the device plus idempotent storage on the server gives exactly-once records.
- GS1 edge cases: variable-length fields with GS separators, check digits, "day 00" expiry meaning end of month.

## Accomplishments
- Runs on QNX 8.0 end to end: scan → verdict → `/dev/tracerx` → TraceRx database.
- Unit tests for the parser, verifier, alarm logic and outbox batching; 5 backend tests for auth and idempotency; existing 1,300-test backend suite still green.

## What we learned
QNX's message passing makes "talk to a driver" and "talk to another process" the same thing. A device file was the most natural status API we could have picked.

## What's next
- Signed registry updates pushed from TraceRx (commissioned serials, recalls).
- TLS with pinned certificates, tamper-evident outbox.
- Multiple sensors per cold room, dashboard view in TraceRx.

## Built with
`qnx` `c` `raspberry-pi` `libcurl` `django` `django-rest-framework` `gs1` `python`

---
Before submitting: replace with real Pi photos and the video link. Keep claims to what the video shows. If the demo runs on the VM only, say so.
