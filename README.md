# TraceRx Edge

Offline pharma pack verifier + cold-chain monitor on **QNX 8.0**. Runs on a QNX 8.0 x86_64 QEMU target; a Raspberry Pi 5 hardware layer is planned.
Entry for the QNX Global Hackathon 2026 (deadline Dec 15 2026, 2:00 PM EST).

- `scand` — reads GS1 DataMatrix scans, checks each pack offline:
  `VALID` / `DUPLICATE` (possible counterfeit) / `EXPIRED` / `RECALLED` / `UNKNOWN` / `BADCODE`.
- `tempd` — 1 Hz fixed-rate temperature loop (`clock_nanosleep` absolute, `SCHED_FIFO`),
  2–8 °C range, alarm after 3 consecutive out-of-range samples.
- Both append events to `outbox.jsonl` (store-and-forward, sync to TraceRx later).
- `tracerxd` (QNX only, root) — resource manager owning `/dev/tracerx`. scand/tempd open it and
  `MsgSend()` typed messages (above `_IO_MAX`, routed by `message_attach`); `cat /dev/tracerx`
  gives a live snapshot. Without tracerxd the daemons run standalone.
- `syncd` (QNX only, libcurl) — uploads the outbox to TraceRx `POST /edge/events/`
  (`TraceRx-Backend` branch `feature/edge-ingest`, app `edge`). seq = byte offset of the line;
  offset committed to `outbox.jsonl.offset` only after HTTP 200; server dedupes on (device, seq).

## Layout

```
src/gs1.c        GS1 parser (AI 01/17/10/21, GTIN check digit)
src/verify.c     offline registry: serials, recalls, seen-set, expiry
src/coldchain.c  excursion alarm logic (debounced)
src/hal.h        hardware boundary
src/hal_sim.c    VM/host: scans from stdin, temp from sim_temp.txt
src/scand.c      scan daemon
src/notify.c     MsgSend events to tracerxd (no-op off QNX)
src/tracerxd.c   /dev/tracerx resource manager (QNX)
src/outbox.c     upload batching + offset state
src/syncd.c      uploader (QNX, libcurl)
start.sh         start daemons on target
src/tempd.c      temperature daemon
tests/test_all.c assert-based tests
data/            demo registry, recalls, scans
```

## Run (Linux host or QNX VM)

```sh
make && make test
make demo                                   # 6 scans, one of each status
echo 5.0 > sim_temp.txt && ./build/tempd outbox.jsonl &
echo 9.5 > sim_temp.txt                     # alarm fires after 3 s
```

`SCHED_FIFO` needs root on Linux; tempd falls back to best-effort and says so.

## Build for QNX

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx-x86     # QNX VM   -> build/qnx-x86_64/
make qnx-pi      # aarch64le (Pi 5) -> build/qnx-aarch64le/  (compiles; not yet run on hardware)
```

## QNX VM (host: ~/qnxvm, built with mkqnximage)

`qnxsdp-env.sh` is bash-only; from zsh wrap in `bash -c`.

```sh
cd ~/qnxvm && bash -c 'source ~/qnx800/qnxsdp-env.sh; mkqnximage --run=-h'   # boot headless
ip neigh show dev virbr0                                                     # VM IP (mkqnximage --getip may hang)
ssh root@<ip> mkdir -p /data/tracerx
scp -r build/qnx-x86_64 data root@<ip>:/data/tracerx/
```

Image built with `--ssh-ident=$HOME/.ssh/id_ed25519.pub` (key login as root). `/data` is writable.

## Todo

- [x] Verify build + run in QNX 8 x86_64 VM
- [ ] `hal_pi.c`: USB HID 2D scanner, I2C SHT31/BME280, GPIO LED + buzzer (`make HAL=pi`)
- [x] QNX message passing: scand/tempd `MsgSend()` events to tracerxd
- [x] `/dev/tracerx` resource manager (`tracerxd`): `cat /dev/tracerx` = live status
- [x] Outbox sync to TraceRx backend (`syncd` + `edge` app)
- [x] Demo script (DEMO.md), Devpost draft (SUBMISSION.md)
- [ ] Record video, submit

## Sync to TraceRx (dev)

```sh
# host
cd ~/Desktop/TraceRx-Backend/pharm_serialization
../env/bin/python manage.py create_edge_device --company <pharma_company_id> --name "Cold room 1"  # prints key once
ALLOWED_HOSTS=127.0.0.1,localhost ../env/bin/python manage.py runserver 127.0.0.1:8000
ssh -R 8000:127.0.0.1:8000 root@<vm-ip>     # host firewall blocks VM->host; tunnel avoids opening it
# VM (key in /data/tracerx/device.key, chmod 600)
./start.sh http://127.0.0.1:8000/edge/events/
```

## Screenshots

![Architecture](docs/gallery/1-architecture.png)

More in [docs/gallery/](docs/gallery/). Demo video: https://youtu.be/XnltZnCN9SE

## Codelab

[codelab/](codelab/): a 45-minute tutorial that builds a minimal QNX 8.0 resource manager (`/dev/counter`) and a `MsgSend()` client, tested on QEMU.

## License

Apache License 2.0. See [LICENSE](LICENSE).
