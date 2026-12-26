#!/usr/bin/env python3
"""Compares the guesses of the client with what the server did, tick by tick.

usage: analyze_predict.py server.log client.log
"""

import math
import sys


def read(path):
    out = {}
    for line in open(path):
        parts = line.split()
        if len(parts) == 3:
            out[int(parts[0])] = (float(parts[1]), float(parts[2]))
    return out


server = read(sys.argv[1])
client = read(sys.argv[2])
ticks = sorted(set(server) & set(client))
errors = [(t, math.hypot(client[t][0] - server[t][0], client[t][1] - server[t][1])) for t in ticks]
if not errors:
    print("no ticks could be compared (the log is empty)")
    sys.exit(1)
print(f"ticks compared: {len(errors)} (client simulated up to tick {max(client)}, server up to tick {max(server)})")
big = [(t, e) for t, e in errors if e > 0.05]
print(f"ticks where the guess was wrong by more than 0.05: {len(big)} ({100.0 * len(big) / len(errors):.1f}%)")
events: list[list[float]] = []
if big:
    # group into events (a gap of more than 30 ticks starts a new one)

    for t, e in big:
        if events and t - events[-1][1] <= 30:
            events[-1][1] = t
            events[-1][2] = max(events[-1][2], e)
        else:
            events.append([t, t, e])
    for first, last, worst in events:
        note = ""
        if last >= ticks[-1] - 2:
            # The end of a run is not the middle of a game: the client stops sending and the connection closes while the
            # last ticks are compared. Said here so that a real error is not mistaken for it (and the other way round).
            note = "  <- reaches the last compared tick (end of the run)"
        print(
            f"  wrong from tick {int(first)} to {int(last)} ({int(last - first) + 1} ticks), largest error {worst:.1f}{note}"
        )

# Verdict: the guess may only be wrong at the start of the connection (before tick 150) and after the two pushes of the
# server that the test makes (around tick 300 and 480). Anything else, e.g. one wrong tick after every stall of the
# server, is a mistake of the code or of the log labels.
expected = [(0, 150), (260, 340), (440, 520)]
unexpected = [e for e in events if not any(lo <= e[0] <= hi for lo, hi in expected)] if big else []
if unexpected:
    print(f"RESULT: FAIL, {len(unexpected)} stretch(es) of wrong ticks that no push or start explains")
    sys.exit(1)
print("RESULT: PASS (wrong ticks only at the start and after the two pushes)")
