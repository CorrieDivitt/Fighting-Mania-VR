#!/usr/bin/env python3
"""analyse_play_log.py - summarise a VR play log (logs/play_*.txt, written by
port/fm_vr.c): frame rate and late frames, scene CPU/GPU time per hand, the
game's speed, emulation gaps, the glove benchmark, punches, hits, misses and
reaction times, markers.

    python tools/analyse_play_log.py logs/play_20261121_175627.txt
    python tools/analyse_play_log.py            (the newest log in logs/)

Logs from before 2026-11-21 18:45 counted the game's input reads as frames
and judged late frames against the shortest recent frame (many false late
frames); their numbers for those two are not comparable with newer logs.
"""
import collections
import glob
import os
import re
import statistics as st
import sys

PERF = re.compile(r"\s*([\d.]+) f(\d+)\s+PERF xr ([\d.]+) fps ([\d.]+) ms late (\d+) worst ([\d.]+) ms "
                  r"cpu ([\d.]+) gpu ([-\d.]+) ms game ([\d.]+) fps emu_\w+ ([\d.]+) ms emu_stalls (\d+) "
                  r"tris (\d+) lamps (\d+)(?: hand (\d+))?")


def mean(v):
    return st.mean(v) if v else float("nan")


def main():
    if len(sys.argv) > 1:
        path = sys.argv[1]
    else:
        logs = sorted(glob.glob(os.path.join("logs", "play_*.txt")))
        if not logs:
            sys.exit("no logs/play_*.txt here; give the log's path")
        path = logs[-1]
    lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
    print(f"{path}: {len(lines)} lines")
    titles = {}
    for l in lines[:6]:
        if l.startswith("Hands available"):
            titles = {int(a): b for a, b in re.findall(r"(\d+)=([^;]+);", l)}
    kinds = collections.Counter()
    perf = []
    late_ms = []
    for l in lines:
        m = re.match(r"\s*([\d.]+) f(\d+)\s+(\S+)", l)
        if m:
            kinds[m.group(3)] += 1
        m = PERF.match(l)
        if m:
            perf.append(m.groups())
        m = re.search(r"LATE frame ([\d.]+) ms", l)
        if m:
            late_ms.append(float(m.group(1)))
    if perf:
        dur = float(perf[-1][0])
        print(f"\nSession {dur:.0f} s. Late frames: {len(late_ms)} "
              f"({sum(1 for x in late_ms if x > 13)} over 13 ms; longest {max(late_ms, default=0):.0f} ms)")
        hist = collections.Counter(int(round(x / 4.0) * 4) for x in late_ms)
        print("  late frame lengths (ms, rounded to 4: count):", sorted(hist.items()))
        by_hand = collections.defaultdict(list)
        for g in perf:
            by_hand[int(g[13]) if g[13] else -1].append(g)
        print("\nPer hand in use (from the PERF lines; conditions differ between them):")
        print("  hand                         samples  xr fps  late/s  cpu ms  gpu ms  tris/eye  lamps")
        for h, rows in sorted(by_hand.items()):
            col = lambda i: [float(r[i]) for r in rows]
            gpu = [x for x in col(7) if x >= 0]
            print(f"  {titles.get(h, str(h)):28s} {len(rows):7d}  {mean(col(2)):6.1f}  {2 * mean(col(4)):6.2f}"
                  f"  {mean(col(6)):6.2f}  {mean(gpu):6.2f}  {mean(col(11)) / 1000:7.0f}k  {max(col(12)):5.0f}")
        speeds = [float(g[8]) for g in perf if float(g[0]) > 30]
        if speeds:
            print(f"\nGame speed after 30 s (60 = full): mean {mean(speeds):.1f}, min {min(speeds):.1f}, max {max(speeds):.1f}")
        gaps = [float(g[9]) for g in perf if float(g[0]) > 30]
        if gaps:
            print(f"Longest wait between the game's input reads after 30 s: {max(gaps):.1f} ms "
                  f"(over 50 ms: {sum(1 for x in gaps if x > 50)} times)")
    bench = [l for l in lines if " BENCH " in l]
    if bench:
        print("\nGlove benchmark:")
        for l in bench:
            print("  " + l.split("BENCH", 1)[1].strip())
    punches = [l for l in lines if " PUNCH " in l]
    reacts = [float(x) for x in re.findall(r"had been lit (\d+) ms", "\n".join(lines))]
    print(f"\nPunches {len(punches)}, HIT {kinds['HIT']}, NO HIT {kinds['NO']}, MISS {kinds['MISS']}, lamps lit {kinds['LIT']}")
    if reacts:
        print(f"Reaction (lamp on to glove on the pad): median {st.median(reacts):.0f} ms, "
              f"fastest {min(reacts):.0f}, slowest {max(reacts):.0f}")
    marks = [l.strip() for l in lines if " MARK " in l]
    print(f"Markers: {len(marks)}")
    for l in marks:
        print("  " + l)
    for k in ("RECENTRE", "HAND", "XR"):
        if kinds[k]:
            print(f"{k}: {kinds[k]}")


if __name__ == "__main__":
    main()
