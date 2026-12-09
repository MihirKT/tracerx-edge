"""Live view of TraceRx edge events received since this script started (demo pane D).
Run inside the backend: ../env/bin/python manage.py shell < this file is awkward, so:
  cd TraceRx-Backend/pharm_serialization && ../env/bin/python manage.py shell -c "exec(open('<path>').read())"
"""
import time

from django.utils import timezone
from edge.models import EdgeEvent

start = timezone.now()
while True:
    qs = EdgeEvent.objects.filter(received_at__gte=start).select_related("device")
    rows = list(qs.order_by("-received_at", "-seq")[:12])
    out = ["\033[H\033[J\033[1;36m TraceRx cloud  -  edge events received\033[0m", ""]
    out.append(f" {'RECEIVED':<10}{'DEVICE':<22}{'EVENT':<17}{'STATUS':<11}{'SERIAL':<10}{'TEMP':>6}")
    for e in rows:
        temp = f"{e.temp_c:.1f}" if e.temp_c is not None else ""
        color = "32" if e.status == "VALID" or e.type == "excursion_end" else "31"
        out.append(f" {timezone.localtime(e.received_at):%H:%M:%S}  {e.device.name[:20]:<22}"
                   f"\033[{color}m{e.type:<17}{e.status:<11}\033[0m{e.serial:<10}{temp:>6}")
    out += ["", f" total received: {qs.count()}"]
    print("\n".join(out), flush=True)
    time.sleep(1)
