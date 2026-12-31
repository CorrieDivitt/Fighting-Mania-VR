#!/usr/bin/env python3
"""Make low-detail punch pad meshes from the full ones, for slower headsets.

    python tools/make_vr_pads_low.py --data data573 --out data573

Reads vr_pad_shell.fmm and vr_pad_led.fmm (tools/make_vr_models.py) from --data
and writes vr_pad_shell_low.fmm and vr_pad_led_low.fmm to --out. The inputs are
not changed. The outputs are derived from the same model and carry its licence
(CC BY-SA, see make_vr_models.py); they are not committed.

The decimation is Blender's edge collapse, so Blender is needed: this script
starts it itself (--blender, or the newest one in Program Files). Normals are
smoothed again across edges flatter than 32 degrees, weighted toward the big
faces. Same file format as the full meshes.
"""
import argparse
import glob
import math
import os
import shutil
import struct
import subprocess
import sys

try:
    import bpy
    import bmesh
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
except ImportError:
    bpy = None

MESHES = (("vr_pad_shell", "shell_tris", 4000), ("vr_pad_led", "led_tris", 430))
CREASE_COS = math.cos(math.radians(32.0))   # tighter than make_vr_models.py: fewer, wider faces
MAX_BOUNDS_ERROR = 0.001                    # metres


def read_fmm(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"FMM1":
        sys.exit(f"{path}: not an FMM1 mesh")
    (n,) = struct.unpack_from("<I", data, 4)
    return [struct.unpack_from("<6f", data, 8 + 24 * i) for i in range(n)]


def write_fmm(path, verts):
    with open(path, "wb") as f:
        f.write(b"FMM1" + struct.pack("<I", len(verts)))
        for v in verts:
            f.write(struct.pack("<6f", *v))


def bounds(verts):
    return [(min(v[i] for v in verts), max(v[i] for v in verts)) for i in range(3)]


def decimate(full, target):
    """full: FMM corners -> (positions, faces) of about `target` triangles."""
    index, pos, faces = {}, [], []
    for i in range(0, len(full), 3):
        f = []
        for v in full[i:i + 3]:
            key = tuple(round(c * 1e5) for c in v[:3])
            if key not in index:
                index[key] = len(pos)
                pos.append(v[:3])
            f.append(index[key])
        if len(set(f)) == 3:
            faces.append(f)
    me = bpy.data.meshes.new("pad")
    me.from_pydata(pos, [], faces)
    me.validate()
    ob = bpy.data.objects.new("pad", me)
    bpy.context.scene.collection.objects.link(ob)
    mod = ob.modifiers.new("d", "DECIMATE")
    mod.decimate_type = "COLLAPSE"
    mod.ratio = min(1.0, target / len(faces))
    mod.use_collapse_triangulate = True
    out = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    bm = bmesh.new()
    bm.from_mesh(out)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    tris = [[v.co.copy() for v in f.verts] for f in bm.faces]
    bm.free()
    bpy.data.objects.remove(ob)
    return tris


def surface(corners):
    """BVH of a triangle soup, for nearest-point queries."""
    pts = [Vector(c[:3]) for c in corners]
    return BVHTree.FromPolygons(pts, [(i, i + 1, i + 2) for i in range(0, len(pts), 3)], all_triangles=True)


def weighted_normals(tris):
    """Per-corner normals: the faces round a vertex within the crease angle,
    weighted by area squared, so that the big triangles of the pad's face set
    the shading and the small ones of its rounded rim blend into them."""
    raw = [(t[1] - t[0]).cross(t[2] - t[0]) for t in tris]
    unit = [r.normalized() for r in raw]
    key = lambda p: (round(p.x * 1e5), round(p.y * 1e5), round(p.z * 1e5))
    around = {}
    for i, t in enumerate(tris):
        for p in t:
            around.setdefault(key(p), []).append(i)
    out = []
    for i, t in enumerate(tris):
        for p in t:
            n = Vector()
            for j in around[key(p)]:
                if unit[i].dot(unit[j]) >= CREASE_COS:
                    n += raw[j] * raw[j].length
            n = n.normalized() if n.length > 0 else unit[i]
            out.append((p.x, p.y, p.z, n.x, n.y, n.z))
    return out


def deviation(a, b):
    """Largest and mean distance from a's corners and face centres to b."""
    bvh = surface(b)
    d = []
    for i in range(0, len(a), 3):
        t = [Vector(v[:3]) for v in a[i:i + 3]]
        for p in t + [(t[0] + t[1] + t[2]) / 3.0]:
            d.append(bvh.find_nearest(p)[3])
    return max(d), sum(d) / len(d)


def in_blender(a):
    os.makedirs(a.out, exist_ok=True)
    for name, opt, _ in MESHES:
        full = read_fmm(os.path.join(a.data, name + ".fmm"))
        low = weighted_normals(decimate(full, getattr(a, opt)))
        err = max(abs(x - y) for p, q in zip(bounds(full), bounds(low)) for x, y in zip(p, q))
        if err > MAX_BOUNDS_ERROR:
            sys.exit(f"{name}: bounds moved {err * 1000:.2f} mm; raise --{opt.replace('_', '-')}")
        write_fmm(os.path.join(a.out, name + "_low.fmm"), low)
        lost, added = deviation(full, low), deviation(low, full)
        print(f"{name}_low.fmm: {len(full) // 3} -> {len(low) // 3} triangles, bounds within {err * 1000:.2f} mm, "
              f"surface off by at most {max(lost[0], added[0]) * 1000:.2f} mm (mean {lost[1] * 1000:.3f} mm)")
        print("  bounds (m): " + ", ".join(f"{axis} {lo:.4f}..{hi:.4f}" for axis, (lo, hi) in zip("xyz", bounds(low))))


def find_blender():
    found = sorted(glob.glob(r"C:\Program Files\Blender Foundation\*\blender.exe"))
    return found[-1] if found else shutil.which("blender")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True, help="folder with vr_pad_shell.fmm and vr_pad_led.fmm")
    ap.add_argument("--out", required=True, help="output folder")
    ap.add_argument("--shell-tris", type=int, default=4000)
    ap.add_argument("--led-tris", type=int, default=430)
    ap.add_argument("--blender", help="blender.exe (default: the newest installed)")
    argv = sys.argv[sys.argv.index("--") + 1:] if bpy and "--" in sys.argv else sys.argv[1:]
    a = ap.parse_args(argv)
    if bpy:
        in_blender(a)
        return
    blender = a.blender or find_blender()
    if not blender:
        sys.exit("Blender not found; pass --blender")
    cmd = [blender, "-b", "--factory-startup", "--python-exit-code", "1", "-P", os.path.abspath(__file__), "--"]
    cmd += ["--data", os.path.abspath(a.data), "--out", os.path.abspath(a.out),
            "--shell-tris", str(a.shell_tris), "--led-tris", str(a.led_tris)]
    sys.exit(subprocess.run(cmd).returncode)


if __name__ == "__main__":
    main()
