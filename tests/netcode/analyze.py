#!/usr/bin/env python3
"""Reads the logs of run.gd (server and client) and prints how well the client followed the server.

usage: analyze.py server.log client.log [delay]
"""

import math
import sys

server = [tuple(map(float, line.split())) for line in open(sys.argv[1]) if line.strip()]
client = [tuple(map(float, line.split())) for line in open(sys.argv[2]) if line.strip()]
delay = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
warm = 4.0  # seconds to skip: the clock is still settling
wall0 = client[0][0]
sw = [s[0] for s in server]
st = [s[1] for s in server]


def server_time_at(wall):
    # linear interpolation of the true server time at a wall clock time
    lo, hi = 0, len(sw) - 1
    if wall <= sw[0] or wall >= sw[-1]:
        return None
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if sw[mid] <= wall:
            lo = mid
        else:
            hi = mid
    w = (wall - sw[lo]) / (sw[hi] - sw[lo])
    return st[lo] + (st[hi] - st[lo]) * w


def path(t):
    return (300.0 * math.sin(t * 1.5), 100.0 * math.cos(t * 1.0))


clock_err = []
lag = []
step = []
still = 0
frames = 0
pos_err = []
prev = None
for row in client:
    wall, est, shown_t, x, y, ang, tick = row
    if wall - wall0 < warm:
        prev = (x, y)
        continue
    true_t = server_time_at(wall)
    if true_t is None:
        continue
    clock_err.append((est - true_t) * 1000.0)
    lag.append((true_t - shown_t) * 1000.0)
    ex, ey = path(true_t - delay)
    pos_err.append(math.hypot(x - ex, y - ey))
    if prev is not None:
        d = math.hypot(x - prev[0], y - prev[1])
        step.append(d)
        if d < 1e-6:
            still += 1
    frames += 1
    prev = (x, y)


def stat(v):
    v = sorted(v)
    n = len(v)
    return f"mean {sum(v) / n:.1f}  p50 {v[n // 2]:.1f}  p95 {v[int(n * 0.95)]:.1f}  max {v[-1]:.1f}"


print(f"frames measured: {frames}")
print("clock error (estimate - true server time), ms: " + stat([abs(c) for c in clock_err]))
print("shown state age (true time - shown t), ms:     " + stat(lag))
print(f"distance from where the object should be (shown {delay * 1000:.0f} ms behind), px: " + stat(pos_err))
print("step per frame, px: " + stat(step))
print(f"frames where the object did not move: {still} of {len(step)} ({100.0 * still / len(step):.0f}%)")
