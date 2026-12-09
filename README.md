# TraceRx Edge

**Offline pharma pack verification and cold-chain monitoring on QNX 8.0.**
It catches counterfeit, expired and recalled packs at the shelf, guards the 2–8 °C cold chain, and syncs
the evidence to the cloud when the network comes back.

QNX Global Hackathon 2026 · Robotics & Medical ·
[Demo video](https://youtu.be/XnltZnCN9SE) · [Devpost](https://devpost.com/software/tracerx-edge) ·
[Codelab](codelab/)

![Architecture](docs/gallery/1-architecture.png)

## Why

The WHO estimates that about 1 in 10 medicines in low- and middle-income countries is substandard or falsified. Vaccines,
insulin and biologics also spoil quietly outside 2–8 °C. Serialization laws (US DSCSA, EU FMD) put a unique GS1
DataMatrix code on every pack, but checking it usually needs a live connection to a central system. Cold
rooms and rural clinics are exactly where that connection fails. TraceRx Edge is the small, deterministic
device at the shelf that keeps working when the network doesn't.

## What it does

| | |
|---|---|
| **Scan a pack** | Parses the GS1 element string (GTIN, expiry, lot, serial), checks the GTIN check digit and looks the pack up in the on-device registry. Verdict: `VALID`, `DUPLICATE` (same serial twice, a counterfeit signal), `EXPIRED`, `RECALLED`, `UNKNOWN` (never commissioned) or `BADCODE`. Anything not valid raises the alarm. |
| **Guard the cold chain** | Samples temperature at a fixed 1 Hz. Three consecutive readings outside 2–8 °C start an excursion; a single spike doesn't. |
| **Live status** | `cat /dev/tracerx` shows scan counts, the last scan, temperature and alarm state. |
| **Store and forward** | Every event goes to an append-only outbox and uploads when the network is there. Retries never create duplicates. |

## How it uses QNX

Four small processes, written in plain C11 and built with `qcc` from QNX SDP 8.0:

| File | Process | QNX features |
|---|---|---|
| [`src/tracerxd.c`](src/tracerxd.c) | `tracerxd` | Resource manager owning `/dev/tracerx`: `dispatch_create`, `resmgr_attach`, `iofunc_func_init`, custom `io_read` (`iofunc_read_verify`), `message_attach`, `MsgReply`, `MsgError` |
| [`src/notify.c`](src/notify.c), [`src/trx_msg.h`](src/trx_msg.h) | `scand`, `tempd` | `open("/dev/tracerx")` then `MsgSend()` on the fd (an fd *is* a connection id); message types above `_IO_MAX` |
| [`src/tempd.c`](src/tempd.c) | `tempd` | `SCHED_FIFO` via `sched_setscheduler`, and an absolute-time `clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME)` so the 1 Hz period doesn't drift |
| [`src/syncd.c`](src/syncd.c) | `syncd` | libcurl from the QNX SDP 8.0 target libraries |
| [`Makefile`](Makefile) | | `qcc -Vgcc_ntox86_64` (QEMU) and `qcc -Vgcc_ntoaarch64le` (Raspberry Pi 5) |

**Sync without duplicates.** Each event's sequence number is its byte offset in `outbox.jsonl`. `syncd`
commits the offset atomically (tmp + rename) only after HTTP 200, and the server keeps `(device, seq)`
unique, so a resent batch is a no-op. At-least-once delivery plus idempotent storage gives exactly one
record per event.

## Build and run

**Tested on:** QNX SDP 8.0 (QNX Everywhere, non-commercial licence) and QNX 8.0 x86_64 on QEMU, built with
`mkqnximage`. Toolchain: `qcc` (GCC 12.2). Host: Ubuntu 24.04 / Linux Mint 22.

### 1. Host unit tests (no QNX needed)

```sh
make && make test
make demo                     # 6 scans, one of each verdict
```

### 2. Build for QNX

```sh
bash -c 'source ~/qnx800/qnxsdp-env.sh && make qnx-x86'   # -> build/qnx-x86_64/{scand,tempd,tracerxd,syncd}
bash -c 'source ~/qnx800/qnxsdp-env.sh && make qnx-pi'    # -> build/qnx-aarch64le/ (cross-compiles; see Hardware)
```

`qnxsdp-env.sh` is a bash script, so from zsh wrap commands in `bash -c`.

### 3. QEMU target

```sh
mkdir ~/qnxvm && cd ~/qnxvm
bash -c 'source ~/qnx800/qnxsdp-env.sh && \
  mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --build'
bash -c 'source ~/qnx800/qnxsdp-env.sh && mkqnximage --run=-h'   # headless boot
ip neigh show dev virbr0                                       # find the VM IP
```

If QEMU complains about `qemu-bridge-helper`, run `mkqnximage --run` once with `sudo`.

### 4. Run on QNX

```sh
ssh root@<vm-ip> mkdir -p /data/tracerx
scp -r build/qnx-x86_64 data start.sh root@<vm-ip>:/data/tracerx/
ssh root@<vm-ip>
cd /data/tracerx
./start.sh                                        # tracerxd + tempd (add a URL to also start syncd)
./qnx-x86_64/scand data/serials.txt data/recalls.txt outbox.jsonl < data/demo_scans.txt
cat /dev/tracerx                                  # live status from the resource manager
echo 9.5 > sim_temp.txt                           # cold-chain excursion after 3 s
pidin ar | grep qnx-x86_64                        # the processes
```

### 5. Cloud sync (optional)

`syncd` posts batches of `{"events":[...]}` with an `Authorization: Device <key>` header. The key is read
from `device.key` by `start.sh` and passed to `syncd` through the environment, never argv, because argv is
visible in `pidin`. Our receiver is the `edge` app in the private TraceRx backend:

```sh
echo '<device key>' > device.key && chmod 600 device.key
./start.sh http://<server>/edge/events/
```

In development we reach a server on the host through an SSH reverse tunnel
(`ssh -R 8000:127.0.0.1:8000 root@<vm-ip>`, then use `http://127.0.0.1:8000/edge/events/`).
Don't delete `outbox.jsonl` between runs. Sequence numbers are byte offsets, so a fresh file reuses
numbers the server has already stored.

## Hardware: Raspberry Pi 5

The demo runs on QEMU, which the hackathon allows. We didn't build the hardware version, but the code
is laid out so that moving to a Raspberry Pi 5 running QNX 8.0 means writing **one file**.

All hardware access goes through three functions in [`src/hal.h`](src/hal.h):

```c
int  hal_scan_line(char *buf, size_t n);   /* next scanned code */
int  hal_temp_c(double *t);                /* current temperature, -1 = sensor fault */
void hal_alarm(int on);                    /* LED + buzzer */
```

[`src/hal_sim.c`](src/hal_sim.c) implements them for QEMU: scans come from stdin, temperature comes from
a file, and the alarm is printed. A `hal_pi.c` would implement the same three for real parts:

| Function | Pi 5 part | How on QNX 8.0 |
|---|---|---|
| `hal_scan_line` | USB 2D barcode scanner (GS1 DataMatrix) | Most scanners show up as a USB keyboard or a USB serial port; read lines from that device |
| `hal_temp_c` | SHT31 or BME280 temperature sensor on I2C | Talk to the QNX I2C resource manager (`/dev/i2c*`) with `devctl()` |
| `hal_alarm` | LED + buzzer on GPIO | Set a pin through the Pi's GPIO resource manager |

Everything above that layer stays unchanged: the parser, verifier, alarm logic, outbox, sync and all
the QNX IPC. `make qnx-pi` already cross-compiles the whole tree for aarch64le.

Real hardware is where QNX's design pays off most:

- **Timing holds under load.** The sensor read is a few milliseconds of I2C inside a 1-second
  `SCHED_FIFO` period, and the absolute-time timer keeps the period exact while scans, sync and logging
  run at lower priority.
- **A failing driver doesn't take the device down.** On QNX the scanner, I2C and GPIO drivers are
  user-space resource managers. If one crashes it can be restarted while the rest of the system keeps
  verifying and logging. A sensor fault is already handled as a `sensor_fault` event, not a crash.
- **The status interface stays the same.** `/dev/tracerx` and `MsgSend()` behave identically on the Pi,
  so a local display, UI or watchdog can be added as more small processes.
- **The bill of materials is small:** a Pi 5, a USB 2D scanner, one temperature sensor, an LED and a buzzer.

## Repository layout

```
src/gs1.c        GS1 parser (AI 01/17/10/21, GTIN check digit)
src/verify.c     offline registry: serials, recalls, seen set, expiry
src/coldchain.c  debounced excursion alarm
src/hal.h        hardware boundary (hal_sim.c for QEMU)
src/scand.c      scan daemon
src/tempd.c      temperature daemon (SCHED_FIFO, 1 Hz)
src/notify.c     MsgSend() events to tracerxd
src/tracerxd.c   /dev/tracerx resource manager
src/outbox.c     upload batching + offset state
src/syncd.c      uploader (libcurl)
tests/test_all.c unit tests
data/            demo registry, recalls, scans
codelab/         standalone tutorial: your first QNX resource manager + MsgSend client
docs/gallery/    screenshots and architecture diagram
video/           scripts that recorded the demo video
start.sh         starts the daemons on the target
```

## Codelab

[codelab/](codelab/) is a 45-minute tutorial that builds a minimal QNX 8.0 resource manager
(`/dev/counter`) and a `MsgSend()` client, tested on QEMU.

## Screenshots

| | |
|---|---|
| ![Processes](docs/gallery/2-qnx-processes.png) | ![Verdicts](docs/gallery/3-scan-verdicts.png) |
| ![Cold chain](docs/gallery/4-coldchain-debounce.png) | ![Cloud sync](docs/gallery/5-cloud-sync.png) |

## License

Apache License 2.0. See [LICENSE](LICENSE).
