# Codelab: Your first QNX 8.0 resource manager and MsgSend client (on QEMU)

**Time:** about 45 minutes · **Level:** you know C; you've never written QNX code · **Cost:** free (QNX Everywhere)

On Linux, making your own `/dev/something` means writing a kernel module. On QNX it's an ordinary
user-space program called a **resource manager**. In this codelab you'll build one called `/dev/counter`:

- `cat /dev/counter` prints the current count (normal POSIX `read()`).
- `counter_add 5` sends a custom message with **`MsgSend()`** and gets the new total back in the reply.

Along the way you'll see the single idea that makes QNX different: **a file descriptor *is* a
message-passing connection.** `open()` gives you an fd, and you can call `read()` or `MsgSend()` on it.

What you'll learn:
1. Build a QNX 8.0 x86_64 image and run it in QEMU
2. Cross-compile with `qcc`
3. Register a path with `resmgr_attach()` and answer `read()` with a custom `io_read` handler
4. Receive custom messages with `message_attach()` and answer with `MsgReply()`
5. Send them from a client with `open()` + `MsgSend()`

All code is in this folder: [`counter_msg.h`](counter_msg.h), [`counterd.c`](counterd.c),
[`counter_add.c`](counter_add.c), [`Makefile`](Makefile).

---

## 1. Set up QNX SDP 8.0 and a QEMU target

You need a Linux host (tested on Ubuntu 24.04 / Linux Mint 22) with KVM.

1. Get a free non-commercial licence at [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere)
   and install **QNX SDP 8.0** with the QNX Software Center (the default path is `~/qnx800`).
2. Install the QEMU tools:
   ```sh
   sudo apt install qemu-system-x86 bridge-utils libvirt-daemon-system
   ```
3. Make an image that lets you SSH in with your key:
   ```sh
   mkdir ~/qnxvm && cd ~/qnxvm
   bash -c 'source ~/qnx800/qnxsdp-env.sh && \
     mkqnximage --type=qemu --arch=x86_64 --ssh-ident=$HOME/.ssh/id_ed25519.pub --build'
   bash -c 'source ~/qnx800/qnxsdp-env.sh && mkqnximage --run=-h'   # headless boot
   ```
4. Find its IP and log in:
   ```sh
   ip neigh show dev virbr0          # e.g. 192.168.122.33
   ssh root@192.168.122.33
   uname -a                          # QNX ... 8.0.0 ... x86_64
   ```

> **Gotchas we hit.**
> `qnxsdp-env.sh` is a *bash* script, so from zsh wrap commands in `bash -c '...'`.
> If QEMU complains about `qemu-bridge-helper`, run `mkqnximage --run` once with `sudo`.
> `/data` on the target is writable; use it for your binaries.

## 2. Define the message (`counter_msg.h`)

```c
#define COUNTER_ADD (_IO_MAX + 1)

typedef struct { uint16_t type; int32_t amount; } counter_add_t;
typedef struct { int64_t total; } counter_add_reply_t;
```

Every QNX message starts with a 16-bit **type**. Types up to `_IO_MAX` are reserved for the POSIX
messages that `open/read/write/stat` turn into. Anything **above `_IO_MAX`** is yours, and the resource
manager library hands it to whatever you registered with `message_attach()`.

The reply has its own struct. With `MsgSend()` the client sends a request and is **blocked until the
server replies**, so request and response are one synchronous call. No queues, no polling, no callbacks.

## 3. The resource manager (`counterd.c`)

### 3a. Attach a path

```c
dispatch_t *dpp = dispatch_create();
iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
io_funcs.read = io_read;                              // override just read()
iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);
resmgr_attach(dpp, &rattr, "/dev/counter", _FTYPE_ANY, 0,
              &connect_funcs, &io_funcs, &attr);
```

`iofunc_func_init()` fills in sensible POSIX defaults for every operation (open, close, stat, ...),
so you only override what you care about. `resmgr_attach()` asks the process manager to send anything
opened under `/dev/counter` to *this* process. It needs root.

### 3b. Answer `read()`

```c
static char text[64];   // static on purpose, see below

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *vocb)
{
    iofunc_ocb_t *ocb = vocb;
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);   // permissions, open mode
    if (rc != EOK) return rc;
    ...
    if (ocb->offset == 0)
        snprintf(text, sizeof text, "count: %lld\n", (long long)count);
    ...
    _IO_SET_READ_NBYTES(ctp, n);
    SETIOV(ctp->iov, text + ocb->offset, n);   // reply data
    ocb->offset += n;
    return _RESMGR_NPARTS(n ? 1 : 0);
}
```

- The **OCB** (open control block) is per-`open()` state. Its `offset` is how `cat` reaches end-of-file:
  the second read returns 0 bytes.
- `SETIOV` doesn't copy anything. It points the reply at your buffer, and the library sends it **after
  `io_read` returns**. That's why `text` is `static`; a local array would be gone by then. (We learned this
  one the hard way.)
- We take a fresh snapshot only when `offset == 0`, so a reader never sees two different values glued together.

### 3c. Receive the custom message

```c
static int on_add(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    if ((size_t)ctp->info.msglen < sizeof(counter_add_t)) {
        MsgError(ctp->rcvid, EBADMSG);     // never trust the size a client sent
        return 0;
    }
    counter_add_t *m = (counter_add_t *)ctp->msg;
    count += m->amount;
    counter_add_reply_t r = { .total = count };
    MsgReply(ctp->rcvid, EOK, &r, sizeof r);   // unblocks the client
    return 0;
}

message_attach(dpp, NULL, COUNTER_ADD, COUNTER_ADD, on_add, NULL);
```

`rcvid` identifies the blocked client. `MsgReply()` copies `r` straight into the client's reply buffer
and wakes it; `MsgError()` wakes it with an `errno` instead. Every message you receive must get exactly
one of the two, or the client stays blocked.

### 3d. The loop

```c
dispatch_context_t *ctp = dispatch_context_alloc(dpp);
for (;;) {
    ctp = dispatch_block(ctp);   // wait for any message
    dispatch_handler(ctp);       // route it: io_read, on_add, or a default
}
```

One thread, one loop, and both the POSIX `read()` and your custom message arrive through it.

## 4. The client (`counter_add.c`)

```c
int coid = open("/dev/counter", O_RDWR);           // this fd IS a connection id
counter_add_t msg = { .type = COUNTER_ADD, .amount = atoi(argv[1]) };
counter_add_reply_t reply;
MsgSend(coid, &msg, sizeof msg, &reply, sizeof reply);
printf("total: %lld\n", (long long)reply.total);
```

That's the whole client: no socket, no serialization library, no named pipe. `open()` resolves the path
to the server's channel, and `MsgSend()` uses the fd directly.

## 5. Build, copy, run

On the host:

```sh
cd codelab
bash -c 'source ~/qnx800/qnxsdp-env.sh && make'    # qcc -Vgcc_ntox86_64
scp counterd counter_add root@192.168.122.33:/data/
```

On the target:

```console
# cd /data
# ./counterd &
counterd: serving /dev/counter
# cat /dev/counter
count: 0
# ./counter_add 5
total: 5
# ./counter_add -2
total: 3
# cat /dev/counter
count: 3
# ls -l /dev/counter
nrw-rw-rw-  1 root root 0 2026-12-09 07:24 /dev/counter
```

That output is copied from a real run on QNX 8.0.0 x86_64 in QEMU. The `n` in `nrw-rw-rw-` means
a named special file: a path served by a process, not stored on disk.

## 6. Why this matters

- **Drivers are just processes.** If `counterd` crashes, the kernel keeps running; restart it and
  `/dev/counter` comes back. That's the microkernel promise in one example.
- **Priority inheritance for free.** While a high-priority client is blocked in `MsgSend()`, the server
  runs at the client's priority. That avoids priority inversion without any extra code.
- **One API for everything.** Your own services, the filesystem and the network stack all speak
  the same messages, so `cat`, `ls` and your C code all work with your device.

## Next steps

- Add `io_write` so `echo 10 > /dev/counter` sets the count.
- Give the server a thread pool (`thread_pool_create`) so many clients can be served at once.
- See a bigger version in this repo: [`src/tracerxd.c`](../src/tracerxd.c) serves `/dev/tracerx`, and
  [`src/notify.c`](../src/notify.c) pushes scan and temperature events to it with `MsgSend()`.
- QNX docs: *Writing a Resource Manager* and *Programmer's Guide: Interprocess Communication*.
