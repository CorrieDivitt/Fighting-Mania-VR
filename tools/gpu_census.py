#!/usr/bin/env python3
"""gpu_census.py - record what the game draws, for finding sprites to pop out
of the screen in VR (the GOOD! / MISS labels, the combo counter, the pad
icons...). Run it while the game is running (any play .bat); it talks to the
runtime's debug server on this PC (127.0.0.1:4370) and every few seconds saves

    logs/census/shot_NNN.json   every GPU command of one frame: the command
                                words, the address of its packet in the game's
                                memory, and the game code that built it
    logs/census/shot_NNN.png    the game's picture at that moment
    logs/census/vram_*.bin      the game's video memory (textures and
                                palettes), in 128 x 128 cells; a cell is only
                                written again when it has changed

    python tools\\gpu_census.py                 20 shots, one every 4 seconds
    python tools\\gpu_census.py --shots 40 --every 3
    python tools\\gpu_census.py --wait 90       wait up to 90 s for the game

Nothing here is game data to commit: logs/ is git-ignored. Needs only Python.
"""
import argparse
import hashlib
import json
import os
import socket
import sys
import time

CELL = 128
VRAM_W, VRAM_H = 1024, 1024


class Server:
    """The runtime's debug server takes ONE command per connection: connect,
    send a line, read the reply line(s) until it closes."""

    def __init__(self, host, port, timeout):
        self.host, self.port, self.timeout = host, port, timeout
        self.next_id = 1

    def ask(self, cmd, **args):
        req = {"id": self.next_id, "cmd": cmd}
        req.update(args)
        self.next_id += 1
        with socket.create_connection((self.host, self.port), timeout=self.timeout) as sock:
            sock.settimeout(self.timeout)
            sock.sendall((json.dumps(req, separators=(",", ":")) + "\n").encode("ascii"))
            buf = b""
            while True:
                try:
                    chunk = sock.recv(1 << 16)
                except socket.timeout:
                    if buf.endswith(b"\n"):
                        break                 # a whole reply came and the server kept the line open
                    raise
                if not chunk:
                    break
                buf += chunk
                if buf.endswith(b"\n"):
                    sock.settimeout(0.5)      # a whole line: only wait briefly for more
        reply = None
        for line in buf.split(b"\n"):
            if not line.strip():
                continue
            try:
                r = json.loads(line.decode("utf-8", "replace"))
            except ValueError:
                continue                      # not a reply (a log line)
            if isinstance(r, dict):
                reply = r                     # the last reply line counts
        if reply is None:
            raise ConnectionError(f"no reply to {cmd}")
        return reply


def connect(host, port, wait):
    end = time.time() + wait
    srv = Server(host, port, 40.0)
    while True:
        try:
            if srv.ask("ping").get("ok"):
                return srv
        except OSError:
            pass
        if time.time() >= end:
            return None
        time.sleep(1.0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--shots", type=int, default=20)
    ap.add_argument("--every", type=float, default=4.0, help="seconds between shots")
    ap.add_argument("--wait", type=float, default=30.0, help="seconds to wait for the game to answer")
    ap.add_argument("--out", default=os.path.join("logs", "census"))
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=4370)
    a = ap.parse_args()

    os.makedirs(a.out, exist_ok=True)
    srv = connect(a.host, a.port, a.wait)
    if not srv:
        sys.exit(f"The game did not answer on {a.host}:{a.port}. Is it running? "
                 "(PSX_DEBUG_SERVER=0 would turn its debug server off.)")
    stats = srv.ask("gpu_ring_stats")
    if not stats.get("ok") or not stats.get("capacity"):
        sys.exit("This build does not record GPU commands (debug tools compiled out; run "
                 "build_fm_census.bat and play_vr_census.bat): " + json.dumps(stats))
    print(f"Connected. Saving {a.shots} shots to {a.out}, one every {a.every:g} s. Play (or let autoplay play).")

    # Start numbering after any earlier shots, so runs add up.
    have = [int(n[5:8]) for n in os.listdir(a.out) if n.startswith("shot_") and n.endswith(".json") and n[5:8].isdigit()]
    first = max(have, default=0) + 1
    cells = {}                                   # (cx, cy) -> hash of what was last written
    for n in range(first, first + a.shots):
        t0 = time.time()
        png = os.path.join(a.out, f"shot_{n:03d}.png").replace("\\", "/")
        shot = srv.ask("screenshot_file", path=png)          # also brings the video memory up to date
        stats = srv.ask("gpu_ring_stats")
        frame = int(stats.get("newest_frame", 0)) - 1         # the newest finished frame
        dump = srv.ask("gpu_frame_dump", frame=frame, count=20000)
        vram = {}
        for cy in range(VRAM_H // CELL):
            for cx in range(VRAM_W // CELL):
                r = srv.ask("vram_peek", x=cx * CELL, y=cy * CELL, w=CELL, h=CELL)
                hexs = r.get("hex", "")
                if len(hexs) != CELL * CELL * 4:
                    continue
                words = bytes.fromhex(hexs)                   # big-endian 16-bit words, row by row
                h = hashlib.md5(words).hexdigest()[:12]
                name = f"vram_{cx}_{cy}_{h}.bin"
                if cells.get((cx, cy)) != h:
                    path = os.path.join(a.out, name)
                    if not os.path.exists(path):
                        with open(path, "wb") as f:
                            f.write(words)
                    cells[(cx, cy)] = h
                vram[f"{cx},{cy}"] = name
        with open(os.path.join(a.out, f"shot_{n:03d}.json"), "w") as f:
            json.dump({"shot": n, "time": time.strftime("%Y-%m-%d %H:%M:%S"), "frame": frame,
                       "screenshot": shot, "ring": stats, "dump": dump, "vram_cells": vram,
                       "cell": CELL, "vram_words": "big-endian"}, f)
        print(f"  shot {n:03d}: frame {frame}, {dump.get('count', 0)} GPU commands, "
              f"picture {'saved' if shot.get('ok') else 'NOT saved: ' + str(shot.get('error'))}")
        rest = a.every - (time.time() - t0)
        if rest > 0 and n + 1 < first + a.shots:
            time.sleep(rest)
    print(f"Done. {a.shots} shots in {a.out}")


if __name__ == "__main__":
    try:
        main()
    except SystemExit as e:
        if e.code not in (None, 0):
            try:
                os.makedirs(os.path.join("logs", "census"), exist_ok=True)
                with open(os.path.join("logs", "census", "census_error.txt"), "w") as f:
                    f.write(str(e.code) + "\n")
            except OSError:
                pass
        raise
    except Exception:
        import traceback
        try:
            os.makedirs(os.path.join("logs", "census"), exist_ok=True)
            with open(os.path.join("logs", "census", "census_error.txt"), "w") as f:
                traceback.print_exc(file=f)
        except OSError:
            pass
        raise
