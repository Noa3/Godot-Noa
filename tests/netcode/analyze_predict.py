#!/usr/bin/env python3
"""Compares the guesses of the client with what the server did, tick by tick.

usage: analyze_predict.py server.log client.log [missed_inputs late_inputs]

missed_inputs and late_inputs are the counters of the server (from its statistics): every input that did not arrive in time
makes the server repeat the last one, which is a small, expected correction at that place.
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
# A connection is allowed to drop an input now and then (the test runs with packet loss): the server then repeats the last
# input, which is a small, expected correction. So many small stretches are accepted as the server reports lost inputs
# (one per missed or late input) and none of them is larger than one tick of full speed (about 5). A stretch beyond that
# (the wrong labels of a stall were 3 to 20 and came with no missed input) is a mistake.
missed = int(sys.argv[3]) if len(sys.argv) > 3 else 0
late = int(sys.argv[4]) if len(sys.argv) > 4 else 0
allowance = missed + late
small = [e for e in unexpected if e[2] <= 6.0]
explained = small[:allowance] if len(small) == len(unexpected) else []
unexplained = [e for e in unexpected if e not in explained]
if explained:
    print(f"  {len(explained)} small stretch(es) explained by {missed} missed and {late} late input(s) of the server")
if unexplained:
    print(f"RESULT: FAIL, {len(unexplained)} stretch(es) of wrong ticks that no push, start or lost input explains")
    sys.exit(1)
print("RESULT: PASS (wrong ticks only at the start, after the two pushes and at lost inputs)")
