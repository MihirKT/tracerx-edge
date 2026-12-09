#!/usr/bin/env python3
"""
Record the TraceRx Edge demo video unattended.

  python3 video/make_demo.py <vm-ip>            # tts + record + assemble
  python3 video/make_demo.py <vm-ip> --assemble # re-run assembly only

1. Narration per segment with edge-tts (Microsoft online TTS).
2. A hidden X display (Xvfb :99) with xterm + tmux, 4 panes over SSH to the
   QNX VM; this script types the demo while ffmpeg records that display only.
3. Captions burned in, narration placed at each segment's real start time,
   title + end cards, -> ~/Videos/tracerx-demo.mp4

Tools (no sudo): tmux/xterm extracted to ~/.local/opt/demo-tools/root,
edge-tts in ~/.local/opt/demo-tools/tts.
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

VM = sys.argv[1] if len(sys.argv) > 1 else sys.exit("usage: make_demo.py <vm-ip> [--assemble]")
ASSEMBLE_ONLY = "--assemble" in sys.argv

HERE = Path(__file__).resolve().parent
OUT = HERE / "out"
TOOLS = Path.home() / ".local/opt/demo-tools"
ROOT = TOOLS / "root"
TMUX = str(ROOT / "usr/bin/tmux")
XTERM = str(ROOT / "usr/bin/xterm")
EDGE_TTS = str(TOOLS / "tts/bin/edge-tts")
BACKEND = Path.home() / "Desktop/TraceRx-Backend/pharm_serialization"
FINAL = Path.home() / "Videos/tracerx-demo.mp4"
VOICE = "en-US-AndrewNeural"
DISPLAY = ":99"
W, H, TERM_H = 1920, 1080, 970  # bottom 110 px left black for captions

ENV = dict(os.environ, DISPLAY=DISPLAY, LD_LIBRARY_PATH=str(ROOT / "usr/lib/x86_64-linux-gnu"),
           TERM="xterm-256color")
SSH = "ssh -t -o BatchMode=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR"
SCAND = "./qnx-x86_64/scand data/serials.txt data/recalls.txt outbox.jsonl"
GTIN = "09506000134352"

# (id, caption, narration). Actions live in run_segment().
SEGMENTS = [
    ("intro", "Offline pack verification + cold-chain monitoring, on QNX 8.0",
     "One in ten medicines in low and middle income countries is substandard or falsified. "
     "And cold rooms are where the internet is worst. "
     "TraceRx Edge checks every pack, and guards the cold chain, offline, on QNX."),
    ("procs", "3 QNX processes: resource manager + real-time monitor + uploader",
     "Three small QNX processes. tracerxd is a resource manager that owns slash dev slash tracerx. "
     "tempd is a real-time temperature monitor. And syncd forwards every event to the TraceRx cloud. "
     "They talk through QNX message passing."),
    ("valid", "VALID: GS1 code parsed, serial found in on-device registry",
     "A pharmacist scans a pack. The GS1 DataMatrix is parsed, and the serial is checked against the "
     "on-device registry. Valid."),
    ("dup", "DUPLICATE: same serial twice = counterfeit signal",
     "The same serial number again. That's a duplicate, a classic sign of a counterfeit pack, "
     "so the alarm goes off."),
    ("exp", "EXPIRED and RECALLED lot caught at the shelf",
     "Expired stock is caught. So is a pack from a recalled lot."),
    ("unk", "UNKNOWN serial + BADCODE check digit: decided on-device, no network",
     "A serial that was never commissioned, and a code with a bad check digit. "
     "Every verdict is made on the device, in microseconds, with no network."),
    ("status", "cat /dev/tracerx: live status from the resource manager",
     "Any process, or a person, can read the live status with cat slash dev slash tracerx."),
    ("heat", "Fridge warms to 9.5 C: SCHED_FIFO 1 Hz loop, alarm after 3 bad readings",
     "Now the fridge door is left open. tempd samples every second at real-time priority. "
     "Three readings out of range in a row, and the excursion alarm fires. One spike would not."),
    ("cool", "Back to 5.0 C: alarm clears, excursion logged",
     "Back in range, the alarm clears, and the excursion is logged."),
    ("cloud", "Every event already in TraceRx: store-and-forward, uploaded exactly once",
     "Meanwhile, every event is already in TraceRx. syncd uploads the outbox in the background. "
     "If the link drops, events wait on the device, and upload exactly once when it's back."),
    ("outro", "TraceRx Edge  -  QNX message passing, resource manager, real-time scheduling",
     "Message passing, a resource manager, and real-time scheduling. "
     "QNX, doing what it's built for. This is TraceRx Edge."),
]


def sh(cmd, **kw):
    return subprocess.run(cmd, shell=True, check=True, env=ENV, **kw)


def dur(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                        "-of", "csv=p=0", str(path)], capture_output=True, text=True, check=True)
    return float(r.stdout.strip())


def tts():
    for sid, _, text in SEGMENTS:
        mp3 = OUT / f"{sid}.mp3"
        if not mp3.exists():
            subprocess.run([EDGE_TTS, "--voice", VOICE, "--text", text, "--write-media", str(mp3)], check=True)
    return {sid: dur(OUT / f"{sid}.mp3") for sid, _, _ in SEGMENTS}


def tmux(*args, capture=False):
    r = subprocess.run([TMUX, "-L", "trxdemo", *args], env=ENV, check=True,
                       capture_output=capture, text=True)
    return r.stdout.strip() if capture else None


def type_(pane, text, cps=22):
    for ch in text:
        tmux("send-keys", "-t", pane, "-l", ch)
        time.sleep(1 / cps)
    time.sleep(0.25)
    tmux("send-keys", "-t", pane, "Enter")


def quiet(pane, text):
    tmux("send-keys", "-t", pane, "-l", text)
    tmux("send-keys", "-t", pane, "Enter")


def vm(cmd):
    sh(f"{SSH.replace('-t ', '')} root@{VM} '{cmd}'")


def record(durations):
    procs = []
    # Clean slate on the VM; keep outbox.jsonl (seq = byte offset, server dedupes on it).
    vm("slay -f tracerxd tempd syncd scand 2>/dev/null; cd /data/tracerx && rm -f *.log && echo 5.0 > sim_temp.txt; true")

    server = subprocess.Popen(
        f"cd {BACKEND} && ALLOWED_HOSTS=127.0.0.1,localhost exec ../env/bin/python manage.py runserver 127.0.0.1:8000 --noreload",
        shell=True, env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
    procs.append(server)
    xvfb = subprocess.Popen(["Xvfb", DISPLAY, "-screen", "0", f"{W}x{H}x24", "-br", "-nocursor", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(xvfb)
    time.sleep(2)

    conf = OUT / "tmux.conf"
    conf.write_text(
        "set -g status off\nset -g pane-border-status top\n"
        "set -g pane-border-format ' #[bold]#{pane_title} '\n"
        "set -g pane-border-style fg=colour240\nset -g pane-active-border-style fg=colour240\n"
        "set -g default-terminal xterm-256color\n")
    tmux("-f", str(conf), "new-session", "-d", "-s", "demo", "-x", "190", "-y", "42",
         f"{SSH} -R 8000:127.0.0.1:8000 root@{VM}")
    a = tmux("display", "-p", "-t", "demo", "#{pane_id}", capture=True)
    tmux("select-pane", "-t", a, "-T", "QNX 8.0  |  pack scanner  (scand)")
    time.sleep(3)
    quiet(a, "cd /data/tracerx; ./qnx-x86_64/tracerxd 2>/dev/null &")
    time.sleep(1)
    quiet(a, "TRACERX_DEVICE_KEY=$(cat device.key) ./qnx-x86_64/syncd "
             "http://127.0.0.1:8000/edge/events/ outbox.jsonl >syncd.log 2>&1 &")
    time.sleep(1)

    b = tmux("split-window", "-h", "-t", a, "-P", "-F", "#{pane_id}",
             f"{SSH} root@{VM} 'cd /data/tracerx; while true; do clear; cat /dev/tracerx; sleep 1; done'",
             capture=True)
    tmux("select-pane", "-t", b, "-T", "QNX 8.0  |  cat /dev/tracerx  (resource manager)")
    c = tmux("split-window", "-v", "-t", a, "-P", "-F", "#{pane_id}",
             f"{SSH} root@{VM} 'cd /data/tracerx; ./qnx-x86_64/tempd outbox.jsonl'", capture=True)
    tmux("select-pane", "-t", c, "-T", "QNX 8.0  |  cold chain  (tempd, SCHED_FIFO 1 Hz)")
    d = tmux("split-window", "-v", "-t", b, "-P", "-F", "#{pane_id}",
             f"cd {BACKEND} && ../env/bin/python manage.py shell -c \"exec(open('{HERE / 'watch_events.py'}').read())\"",
             capture=True)
    tmux("select-pane", "-t", d, "-T", "TraceRx cloud  |  edge events (Django backend)")

    xterm = subprocess.Popen([XTERM, "-fa", "DejaVu Sans Mono", "-fs", "13", "-bg", "#0d1117", "-fg", "#e6edf3",
                              "-b", "0", "+sb", "-geometry", "190x42+0+0",
                              "-e", TMUX, "-L", "trxdemo", "attach", "-t", "demo"],
                             env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    procs.append(xterm)
    time.sleep(2)
    sh(f"xdotool search --sync --class xterm windowmove 0 0 windowsize {W} {TERM_H}")
    time.sleep(2)
    quiet(a, "clear")
    time.sleep(3)  # let panes settle (tempd ticking, status, cloud view)

    raw = OUT / "raw.mp4"
    ff = subprocess.Popen(["ffmpeg", "-y", "-loglevel", "error", "-f", "x11grab", "-draw_mouse", "0", "-framerate", "30",
                           "-video_size", f"{W}x{H}", "-i", DISPLAY, "-c:v", "libx264", "-preset", "veryfast",
                           "-crf", "20", "-pix_fmt", "yuv420p", str(raw)],
                          stdin=subprocess.PIPE, env=ENV)
    t0 = time.monotonic()
    time.sleep(0.8)
    starts = {}

    def seg(sid, action=None, min_len=0.0):
        starts[sid] = time.monotonic() - t0
        if action:
            action()
        left = max(durations[sid], min_len) + 0.7 - (time.monotonic() - t0 - starts[sid])
        if left > 0:
            time.sleep(left)

    scan = lambda exp, lot, serial, gtin=GTIN: lambda: type_(a, f"(01){gtin}(17){exp}(10){lot}(21){serial}", cps=60)

    seg("intro")
    seg("procs", lambda: type_(a, "pidin ar | grep qnx-x86_64 | grep -v grep"))
    type_(a, "clear", cps=40)
    type_(a, SCAND)
    time.sleep(1)
    seg("valid", scan("271231", "LOT42", "SN0001"))
    seg("dup", scan("271231", "LOT42", "SN0001"))

    def exp_recalled():
        scan("250101", "LOT42", "SN0002")()
        time.sleep(2.5)
        scan("271231", "LOT13", "SN0003")()
    seg("exp", exp_recalled)

    def unk_bad():
        scan("271231", "LOT42", "FAKE999")()
        time.sleep(3)
        scan("271231", "LOT42", "SN0004", gtin="09506000134353")()
    seg("unk", unk_bad)
    seg("status")
    seg("heat", lambda: vm("echo 9.5 > /data/tracerx/sim_temp.txt"), min_len=7)
    seg("cool", lambda: vm("echo 5.0 > /data/tracerx/sim_temp.txt"), min_len=4)
    seg("cloud", min_len=6)
    seg("outro")
    time.sleep(1)

    total = time.monotonic() - t0
    ff.communicate(b"q")
    (OUT / "timeline.json").write_text(json.dumps({"starts": starts, "total": total}, indent=1))

    for p in procs[::-1]:
        try:
            os.killpg(p.pid, signal.SIGTERM) if p is server else p.terminate()
        except ProcessLookupError:
            pass
    subprocess.run([TMUX, "-L", "trxdemo", "kill-server"], env=ENV)
    vm("slay -f tempd syncd scand 2>/dev/null; echo 5.0 > /data/tracerx/sim_temp.txt; true")


def srt_time(t):
    ms = int(round(t * 1000))
    return f"{ms // 3600000:02}:{ms // 60000 % 60:02}:{ms // 1000 % 60:02},{ms % 1000:03}"


def assemble(durations):
    tl = json.loads((OUT / "timeline.json").read_text())
    starts, total = tl["starts"], tl["total"]
    ids = [s[0] for s in SEGMENTS]

    # Captions: each shown from its segment start until the next one.
    lines = []
    for i, (sid, cap, _) in enumerate(SEGMENTS):
        end = starts[ids[i + 1]] - 0.1 if i + 1 < len(ids) else total
        lines += [str(i + 1), f"{srt_time(starts[sid])} --> {srt_time(end)}", cap, ""]
    (OUT / "captions.srt").write_text("\n".join(lines))

    style = ("FontName=DejaVu Sans,FontSize=12,PrimaryColour=&H00FFFFFF,BorderStyle=3,"
             "OutlineColour=&H00000000,BackColour=&H00000000,Alignment=2,MarginV=12")
    inputs = ["-i", str(OUT / "raw.mp4")]
    for sid in ids:
        inputs += ["-i", str(OUT / f"{sid}.mp3")]
    delays = "".join(
        f"[{i + 1}:a]adelay=delays={int(starts[sid] * 1000)}:all=1[a{i}];" for i, sid in enumerate(ids))
    mix = "".join(f"[a{i}]" for i in range(len(ids))) + f"amix=inputs={len(ids)}:normalize=0,aformat=channel_layouts=stereo,aresample=48000[voice]"
    main = OUT / "main.mp4"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *inputs, "-filter_complex",
                    f"[0:v]subtitles={OUT / 'captions.srt'}:force_style='{style}'[v];{delays}{mix}",
                    "-map", "[v]", "-map", "[voice]", "-c:v", "libx264", "-preset", "medium", "-crf", "20",
                    "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k", "-ar", "48000", "-t", f"{total:.2f}",
                    str(main)], check=True)

    font = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    font2 = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"

    def card(name, title, sub, secs):
        path = OUT / f"{name}.mp4"
        vf = (f"drawtext=fontfile={font}:text='{title}':fontcolor=white:fontsize=96:x=(w-tw)/2:y=(h/2)-110,"
              f"drawtext=fontfile={font2}:text='{sub}':fontcolor=0x8b949e:fontsize=40:x=(w-tw)/2:y=(h/2)+30")
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i",
                        f"color=c=0x0d1117:s={W}x{H}:d={secs}:r=30", "-f", "lavfi", "-i",
                        f"anullsrc=r=48000:cl=stereo", "-t", str(secs), "-vf", vf, "-c:v", "libx264",
                        "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k", str(path)], check=True)
        return path

    title = card("title", "TraceRx Edge", "Offline pack verification and cold-chain monitoring on QNX 8.0", 3.5)
    end = card("end", "TraceRx Edge", "QNX Global Hackathon 2026", 3)
    FINAL.parent.mkdir(exist_ok=True)
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(title), "-i", str(main), "-i", str(end),
                    "-filter_complex", "[0:v][0:a][1:v][1:a][2:v][2:a]concat=n=3:v=1:a=1[v][a0];[a0]loudnorm=I=-16:TP=-1.5:LRA=11,aresample=48000[a]",
                    "-map", "[v]", "-map", "[a]", "-c:v", "libx264", "-preset", "medium", "-crf", "20",
                    "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "160k", str(FINAL)], check=True)
    print(f"{FINAL}  {dur(FINAL):.1f}s")


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    durations = tts()
    if not ASSEMBLE_ONLY:
        record(durations)
    assemble(durations)
