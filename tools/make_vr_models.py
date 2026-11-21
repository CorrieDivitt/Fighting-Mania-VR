#!/usr/bin/env python3
"""Convert the punch pad STL files into the meshes port/fm_vr.c loads.

Source: "KONAMI FIGHTING MANIA ARCADE PUNCH PAD" by jencolr,
https://www.thingiverse.com/thing:6893886, licensed CC BY-SA. The meshes this
tool writes are derived from it and carry the same licence; keep the credit.
They are not committed: run this once on your own download.

    python tools/make_vr_models.py --src F:\\FightingMania\\work\\models --out data573

Writes:
    vr_pad_shell.fmm   the pad body (shell + back plate)
    vr_pad_led.fmm     the LED board holder behind the pad's window

Mesh file: "FMM1", uint32 vertex count, then per vertex six float32
(position, normal), three vertices per triangle. Units are metres in the pad's
own frame:
    x  from the hinge-side edge of the pad toward its far edge
    y  across the pad, centred
    z  thickness, 0 at the back plate, the domed face at +z
Normals are smoothed across edges flatter than 40 degrees. No dependencies.
"""
import argparse
import math
import os
import struct
import sys

SHELL = "PAD_-_PUNCH_PAD_SHELL.stl"
BACK = "PAD_-_BOTTOM_ENCLOSURE.stl"
LED = "PAD_-_LED_PCB_SUPPORT.stl"
SMOOTH_COS = math.cos(math.radians(40.0))


def read_stl(path):
    """Binary STL -> list of triangles, each three (x, y, z) tuples in mm."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 84:
        sys.exit(f"{path}: not a binary STL")
    (n,) = struct.unpack_from("<I", data, 80)
    if 84 + 50 * n != len(data):
        sys.exit(f"{path}: not a binary STL (ASCII STL is not supported)")
    tris = []
    for i in range(n):
        v = struct.unpack_from("<9f", data, 84 + 50 * i + 12)
        tris.append((v[0:3], v[3:6], v[6:9]))
    return tris


def to_pad_frame(tris, zmax, xc):
    """Model mm (x across, y thickness, z along) -> pad frame metres."""
    out = []
    for t in tris:
        out.append(tuple(((zmax - z) / 1000.0, -(x - xc) / 1000.0, y / 1000.0) for (x, y, z) in t))
    return out


def face_normal(t):
    (ax, ay, az), (bx, by, bz), (cx, cy, cz) = t
    ux, uy, uz = bx - ax, by - ay, bz - az
    vx, vy, vz = cx - ax, cy - ay, cz - az
    return (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)   # length = 2 x area


def smooth(tris):
    """Per-corner normals: area-weighted average of the faces around a vertex
    that lie within the smoothing angle of this face."""
    raw = [face_normal(t) for t in tris]
    unit = []
    for n in raw:
        l = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
        unit.append((n[0] / l, n[1] / l, n[2] / l))
    around = {}
    for fi, t in enumerate(tris):
        for p in t:
            key = (round(p[0] * 1e5), round(p[1] * 1e5), round(p[2] * 1e5))
            around.setdefault(key, []).append(fi)
    verts = []
    for fi, t in enumerate(tris):
        u = unit[fi]
        for p in t:
            key = (round(p[0] * 1e5), round(p[1] * 1e5), round(p[2] * 1e5))
            sx = sy = sz = 0.0
            for fj in around[key]:
                w = unit[fj]
                if u[0] * w[0] + u[1] * w[1] + u[2] * w[2] >= SMOOTH_COS:
                    r = raw[fj]
                    sx += r[0]; sy += r[1]; sz += r[2]
            l = math.sqrt(sx * sx + sy * sy + sz * sz)
            n = (sx / l, sy / l, sz / l) if l > 0 else u
            verts.append(p + n)
    return verts


def write_fmm(path, verts):
    with open(path, "wb") as f:
        f.write(b"FMM1")
        f.write(struct.pack("<I", len(verts)))
        for v in verts:
            f.write(struct.pack("<6f", *v))
    xs = [v[0] for v in verts]; ys = [v[1] for v in verts]; zs = [v[2] for v in verts]
    print(f"{os.path.basename(path)}: {len(verts) // 3} triangles, "
          f"{max(xs) - min(xs):.3f} x {max(ys) - min(ys):.3f} x {max(zs) - min(zs):.3f} m")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", required=True, help="folder with the Thingiverse STL files")
    ap.add_argument("--out", required=True, help="output folder (the game's data573 folder)")
    a = ap.parse_args()
    shell = read_stl(os.path.join(a.src, SHELL))
    pts = [p for t in shell for p in t]
    zmax = max(p[2] for p in pts)
    xc = (max(p[0] for p in pts) + min(p[0] for p in pts)) / 2.0
    body = shell
    back = os.path.join(a.src, BACK)
    if os.path.exists(back):
        body = shell + read_stl(back)
    os.makedirs(a.out, exist_ok=True)
    write_fmm(os.path.join(a.out, "vr_pad_shell.fmm"), smooth(to_pad_frame(body, zmax, xc)))
    led = os.path.join(a.src, LED)
    if os.path.exists(led):
        write_fmm(os.path.join(a.out, "vr_pad_led.fmm"), smooth(to_pad_frame(read_stl(led), zmax, xc)))


if __name__ == "__main__":
    main()
