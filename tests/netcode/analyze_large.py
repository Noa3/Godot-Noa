#!/usr/bin/env python3
"""Checks the large world test: do the prediction, the interpolation and the shots agree between the computers?

usage: analyze_large.py LOG_DIR
"""

import math
import os
import sys

d = sys.argv[1]


def read_ticks(path):
    out = {}
    for line in open(path):
        p = line.split()
        if len(p) == 4:
            out[int(p[0])] = (float(p[1]), float(p[2]), float(p[3]))
    return out


def dist(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


ok = True
server_b = read_ticks(os.path.join(d, "server_b.log"))
client_b = read_ticks(os.path.join(d, "client_b.log"))
server_a = read_ticks(os.path.join(d, "server_a.log"))
teleport = int(open(os.path.join(d, "teleport.txt")).read()) if os.path.exists(os.path.join(d, "teleport.txt")) else -1

# 1. Prediction of B: the client's guess against the server, tick by tick (both are exact positions, 100 km from zero).
ticks = sorted(set(server_b) & set(client_b))
errors = [(t, dist(server_b[t], client_b[t])) for t in ticks]
big = [(t, e) for t, e in errors if e > 0.05]
print(f"prediction of B: {len(errors)} ticks compared, {len(big)} wrong by more than 5 cm")
events: list[list[float]] = []
for t, e in big:
    if events and t - events[-1][1] <= 30:
        events[-1][1] = t
        events[-1][2] = max(events[-1][2], e)
    else:
        events.append([t, t, e])
# The guess may be wrong only at the start of the connection and right after the server put B next to A.
first = ticks[0] if ticks else 0
allowed = [(first, first + 180), (teleport - 5, teleport + 200)]
for lo, hi, worst in events:
    print(f"  wrong from tick {int(lo)} to {int(hi)}, largest error {worst:.2f}")
bad = [e for e in events if not any(a <= e[0] <= b for a, b in allowed)]
if bad:
    print(f"  FAIL: {len(bad)} stretch(es) of wrong ticks that nothing explains")
    ok = False
# Steady state: after the correction, how exact is the guess?
late = [e for t, e in errors if teleport > 0 and t > teleport + 240]
if late:
    print(f"  after the meeting: largest error {max(late) * 1000:.2f} mm over {len(late)} ticks")
    if max(late) > 0.05:
        print("  FAIL: the guess is not exact after the meeting")
        ok = False

# 2. Interpolation: A as B sees it (smoothed, 0.1 s in the past) against A on the server, at the same server time.
view = []
vp = os.path.join(d, "client_view_a.log")
if os.path.exists(vp):
    for line in open(vp):
        p = line.split()
        if len(p) == 4:
            view.append((float(p[0]), (float(p[1]), float(p[2]), float(p[3]))))


def errors_with_offset(offset):
    out = []
    for tf, pos in view:
        if teleport > 0 and tf < teleport + 60:
            continue  # before the meeting A is 200 km away and not sent to B at all (interest radius)
        tf += offset
        t0 = math.floor(tf)
        if t0 in server_a and t0 + 1 in server_a:
            w = tf - t0
            ref = tuple(a + (b - a) * w for a, b in zip(server_a[t0], server_a[t0 + 1]))
            out.append(dist(ref, pos))
    return sorted(out)


# The tick that a snapshot of the replicator is labeled with can differ by one from the one of the log (it is read before
# or after the character moved); the best constant offset is searched and shown.
best = None
for off in [x / 4.0 for x in range(-12, 13)]:
    e = errors_with_offset(off)
    if e and (best is None or e[int(len(e) * 0.95)] < best[1][int(len(best[1]) * 0.95)]):
        best = (off, e)
if best:
    off, e = best
    p95 = e[int(len(e) * 0.95)]
    print(
        f"interpolation of A on B (after the meeting): {len(e)} frames, label offset {off:+.2f} ticks, median {e[len(e) // 2] * 100:.1f} cm, "
        f"95 % under {p95 * 100:.1f} cm, largest {e[-1] * 100:.1f} cm"
    )
    if p95 > 0.5:  # a wrong frame would be off by meters or kilometers; a bad connection by some centimeters
        print("  FAIL: B sees A in another place than the server has it")
        ok = False
else:
    print("interpolation: no frames could be compared")
    ok = False
print("RESULT: PASS" if ok else "RESULT: FAIL")
sys.exit(0 if ok else 1)
