#!/usr/bin/env python3
"""analyse_play_log.py - summarise a VR play log (logs/play_*.txt, written by
port/fm_vr.c): frame rate and late frames, scene CPU/GPU time per hand, the
game's speed, emulation gaps, the glove benchmark, punches, hits, misses and
reaction times, markers, and the A/B test of the desktop-mirror vsync fix.

    python tools/analyse_play_log.py logs/play_20261121_175627.txt
    python tools/analyse_play_log.py            (the newest log in logs/)
    python tools/analyse_play_log.py --compare logs/play_A.txt=fix logs/play_B.txt=old
    python tools/analyse_play_log.py --skip 30  (ignore the first 30 s; default 20)

A/B (t712). A log with "AB" lines (FM573_VR_AB=<seconds>, play_vr_ab.bat, or
a glove on the performance monitor's screen) is split into "fix" (the desktop
mirror swaps without vsync) and "old" (the mirror waits for the monitor's
vsync), with the first second after each switch left out; the two are shown
side by side, with each block's late frames and how often the fix beat the
old behaviour in neighbouring blocks. --compare puts whole logs side by side
(a label after "=" names a log that has no AB lines, e.g. the first A/B's two
runs); a log that has AB lines gives one column per mode.

Logs from before 2026-11-21 18:45 counted the game's input reads as frames
and judged late frames against the shortest recent frame (many false late
frames); their numbers for those two are not comparable with newer logs.
"""
import argparse
import collections
import glob
import os
import re
import statistics as st

PERF = re.compile(r"\s*([\d.]+) f(\d+)\s+PERF xr ([\d.]+) fps ([\d.]+) ms late (\d+) worst ([\d.]+) ms "
                  r"cpu ([\d.]+) gpu ([-\d.]+) ms game ([\d.]+) fps emu_\w+ ([\d.]+) ms emu_stalls (\d+) "
                  r"tris (\d+)(?: draws \d+)? lamps (\d+)(?: hand (\d+))?(?: ab (\w+|-))?"
                  r"(?:.*? draws (\d+))?")   # draws: at the line's end (the first S10 builds had it after tris)
LINE = re.compile(r"\s*([\d.]+) f(\d+)\s+(\S+)")
AB = re.compile(r"\s*([\d.]+) f\d+\s+AB (fix|old) \(([^)]*)\)")
LATE = re.compile(r"\s*([\d.]+) f\d+\s+LATE frame ([\d.]+) ms \(display period ([\d.]+) ms\)")
SETTLE = 1.0   # seconds left out after each A/B switch


def mean(v):
    return st.mean(v) if v else float("nan")


class Log:
    def __init__(self, path, label=None):
        self.path, self.label = path, label
        self.lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
        self.titles = {}
        for l in self.lines[:8]:
            if l.startswith("Hands available"):
                self.titles = {int(a): b.strip() for a, b in re.findall(r"(\d+)=([^;]+);", l)}
        self.kinds = collections.Counter()
        self.perf, self.late, self.ab = [], [], []
        for l in self.lines:
            m = LINE.match(l)
            if m:
                self.kinds[m.group(3)] += 1
            m = PERF.match(l)
            if m:
                self.perf.append(m.groups())
                continue
            m = LATE.match(l)
            if m:
                self.late.append((float(m.group(1)), float(m.group(2)), float(m.group(3))))
                continue
            m = AB.match(l)
            if m:
                self.ab.append((float(m.group(1)), m.group(2), m.group(3)))

    def mode_at(self, t):
        """The A/B mode in force at time t, its block number, and whether t is
        within SETTLE seconds of a switch (None for a log with no AB lines)."""
        mode, block, since = None, 0, -1e9
        for i, (at, m, _) in enumerate(self.ab):
            if at <= t:
                mode, block, since = m, i + 1, at
        return mode, block, (t - since) < SETTLE and block > 1


def windows(log, skip):
    """PERF windows as dicts: start, end, mode, block, values. A window that
    began before a switch (or within the settle time) is left out."""
    out, prev_t = [], None
    for g in log.perf:
        t = float(g[0])
        start = prev_t if prev_t is not None else max(0.0, t - 0.5)
        prev_t = t
        if start < skip:
            continue
        m0, b0, s0 = log.mode_at(start)
        m1, b1, _ = log.mode_at(t)
        if b0 != b1 or s0:
            continue
        out.append(dict(start=start, end=t, mode=m1 or (g[14] if g[14] not in (None, "-") else None), block=b1,
                        fps=float(g[2]), late=int(g[4]), worst=float(g[5]), cpu=float(g[6]), gpu=float(g[7]),
                        speed=float(g[8]), gap=float(g[9]), hand=int(g[13]) if g[13] else -1,
                        draws=int(g[15]) if g[15] else None))
    return out


def stats(ws, late_lines):
    """Numbers for one group of windows (the late frames inside them)."""
    secs = sum(w["end"] - w["start"] for w in ws)
    inside = [x for x in late_lines if any(w["start"] < x[0] <= w["end"] for w in ws)]
    n = sum(w["late"] for w in ws)
    gpu = [w["gpu"] for w in ws if w["gpu"] >= 0]
    return collections.OrderedDict([
        ("seconds measured", f"{secs:.0f}"),
        ("late frames", f"{n}"),
        ("late frames / s", f"{n / secs:.2f}" if secs else "-"),
        ("  one repeat (1.5-2.5 periods)", f"{sum(1 for x in inside if x[1] <= 2.5 * x[2])}"),
        ("  longer (> 2.5 periods)", f"{sum(1 for x in inside if x[1] > 2.5 * x[2])}"),
        ("  longest (ms)", f"{max((x[1] for x in inside), default=0):.1f}"),
        ("half-seconds with any late", f"{100.0 * sum(1 for w in ws if w['late']) / len(ws):.0f}%" if ws else "-"),
        ("headset fps (mean)", f"{mean([w['fps'] for w in ws]):.1f}"),
        ("scene GPU ms (mean)", f"{mean(gpu):.2f}"),
        ("scene CPU ms (mean)", f"{mean([w['cpu'] for w in ws]):.2f}"),
        ("game speed (mean, 60 = full)", f"{mean([w['speed'] for w in ws]):.1f}"),
        ("emu waits > 50 ms (half-seconds)", f"{sum(1 for w in ws if w['gap'] > 50)}"),
        ("longest emu wait (ms)", f"{max((w['gap'] for w in ws), default=0):.0f}"),
    ])


def table(columns):
    """columns: [(title, OrderedDict)] printed side by side."""
    keys = list(columns[0][1].keys())
    kw = max(len(k) for k in keys) + 2
    cw = max(10, max(len(t) for t, _ in columns) + 2)
    print("  " + " " * kw + "".join(f"{t:>{cw}}" for t, _ in columns))
    for k in keys:
        print("  " + f"{k:<{kw}}" + "".join(f"{c.get(k, '-'):>{cw}}" for _, c in columns))


def ab_section(log, skip):
    ws = windows(log, skip)
    groups = collections.OrderedDict((m, [w for w in ws if w["mode"] == m]) for m in ("fix", "old"))
    if not all(groups.values()):
        print("\nA/B: only one mode measured after the skip; nothing to compare.")
        return
    print(f"\nA/B test of the desktop-mirror vsync fix (first {skip:.0f} s and {SETTLE:.0f} s after each switch left out)."
          "\n  fix = mirror swaps without vsync, old = mirror waits for the monitor's vsync")
    table([(m, stats(g, log.late)) for m, g in groups.items()])
    blocks = collections.OrderedDict()
    for w in ws:
        blocks.setdefault(w["block"], []).append(w)
    rates = []
    for b, bw in blocks.items():
        secs = sum(w["end"] - w["start"] for w in bw)
        if secs < 3:
            continue
        rates.append((b, bw[0]["mode"], sum(w["late"] for w in bw) / secs, secs, bw[0]["start"]))
    print("\n  Blocks (late frames per second):")
    print("   " + "  ".join(f"#{b} {m} {r:.2f}" for b, m, r, _, _ in rates))
    wins = total = 0
    for (b1, m1, r1, _, _), (b2, m2, r2, _, _) in zip(rates, rates[1:]):
        if m1 != m2:
            total += 1
            fix_r, old_r = (r1, r2) if m1 == "fix" else (r2, r1)
            wins += fix_r < old_r
    if total:
        print(f"  Neighbouring blocks: the fix had fewer late frames in {wins} of {total} pairs.")
        if total < 6:
            print("  (Under 6 pairs: play longer for a firmer answer.)")


def summary(log, skip):
    lines, perf, late_ms = log.lines, log.perf, [x[1] for x in log.late]
    print(f"{log.path}: {len(lines)} lines")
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
            print(f"  {log.titles.get(h, str(h)):28s} {len(rows):7d}  {mean(col(2)):6.1f}  {2 * mean(col(4)):6.2f}"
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
    k = log.kinds
    print(f"\nPunches {len(punches)}, HIT {k['HIT']}, NO HIT {k['NO']}, MISS {k['MISS']}, lamps lit {k['LIT']}")
    if reacts:
        print(f"Reaction (lamp on to glove on the pad): median {st.median(reacts):.0f} ms, "
              f"fastest {min(reacts):.0f}, slowest {max(reacts):.0f}")
    autos = [l for l in lines if " AUTO hit " in l]
    if autos or k["AUTOPLAY"]:
        print(f"Autoplay: {len(autos)} hits, {sum(1 for l in lines if ' AUTO start' in l)} Start presses, "
              f"turned on/off {k['AUTOPLAY']} times")
    marks = [l.strip() for l in lines if " MARK " in l]
    print(f"Markers: {len(marks)}")
    for l in marks:
        print("  " + l)
    for kk in ("RECENTRE", "HAND", "XR"):
        if k[kk]:
            print(f"{kk}: {k[kk]}")
    if log.ab:
        switches = [a for a in log.ab if a[2] != "start" and not a[2].startswith("start")]
    if log.ab and switches:
        print(f"\nA/B switches: {len(switches)} "
              f"({sum(1 for a in switches if a[2] == 'auto')} automatic, "
              f"{sum(1 for a in switches if a[2].startswith('touched'))} by hand)")
        ab_section(log, skip)


def compare(specs, skip):
    cols = []
    for spec in specs:
        path, _, label = spec.partition("=")
        log = Log(path, label or None)
        name = label or os.path.basename(path).replace("play_", "").replace(".txt", "")
        ws = windows(log, skip)
        modes = sorted({w["mode"] for w in ws if w["mode"]})
        if log.ab and not label and len(modes) > 1:
            for m in modes:
                cols.append((f"{name[-6:]} {m}", stats([w for w in ws if w["mode"] == m], log.late)))
        else:
            cols.append((name if label else name[-15:], stats(ws, log.late)))
    print(f"Side by side (first {skip:.0f} s of each log left out):")
    table(cols)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log", nargs="?", help="play log (default: the newest in logs/)")
    ap.add_argument("--compare", nargs="+", metavar="LOG[=LABEL]", help="put logs side by side")
    ap.add_argument("--skip", type=float, default=20.0, help="seconds left out at the start (default 20)")
    a = ap.parse_args()
    if a.compare:
        compare(a.compare, a.skip)
        return
    path = a.log
    if not path:
        logs = sorted(glob.glob(os.path.join("logs", "play_*.txt")))
        if not logs:
            raise SystemExit("no logs/play_*.txt here; give the log's path")
        path = logs[-1]
    summary(Log(path), a.skip)


if __name__ == "__main__":
    main()
