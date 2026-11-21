#!/usr/bin/env python3
"""Convert downloaded 3D models into the meshes port/fm_vr.c loads.

    python tools/make_vr_models.py --src F:\\FightingMania\\work\\models --out data573

Punch pad: "KONAMI FIGHTING MANIA ARCADE PUNCH PAD" by jencolr,
https://www.thingiverse.com/thing:6893886, licensed CC BY-SA. Put the STL
files in the --src folder.

Boxing glove: "boxing gloves" by ayumi ikeda (rxf10240),
https://sketchfab.com/3d-models/boxing-gloves-9d244a5bfaf84ea398cff99154e99eab,
licensed CC BY 4.0. Download the glTF version and unzip it into a "gloves" (or
"glove") folder inside --src, so that scene.gltf and scene.bin are in it. Or
point --glove at any scene.gltf / .glb. It is a left-hand glove; the game
mirrors it for the right hand.

The meshes this tool writes are derived from those models and carry the same
licences; keep the credits. They are not committed: run this once on your own
downloads.

Writes:
    vr_pad_shell.fmm   the pad body (shell + back plate)
    vr_pad_led.fmm     the LED board holder behind the pad's window
    vr_glove.fmm       the left-hand boxing glove

Mesh file: "FMM1", uint32 vertex count, then per vertex six float32
(position, normal), three vertices per triangle. Units are metres.

Pad frame:
    x  from the hinge-side edge of the pad toward its far edge
    y  across the pad, centred
    z  thickness, 0 at the back plate, the domed face at +z
Glove frame (left hand; what fm_vr.c puts on the controller):
    origin  in the palm, where the controller's grip point is
    -z      out through the knuckles (the punch direction)
    +y      the thumb side
    +x      the palm side
Normals are smoothed across edges flatter than 40 degrees (pad) or 70 degrees
(glove). No dependencies.
"""
import argparse
import json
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


def smooth(tris, smooth_cos=SMOOTH_COS):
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
                if u[0] * w[0] + u[1] * w[1] + u[2] * w[2] >= smooth_cos:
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


# ------------------------------------------------------------------ glove
GLOVE_SMOOTH_COS = math.cos(math.radians(70.0))
GLOVE_PALM_BACK = 0.085    # front of the glove back to the palm (the grip point)
GLOVE_PALM_SIDE = 0.025    # palm side of the wrist's centre line
GLOVE_THUMB_SIDE = 0.010   # thumb side of the wrist's centre line
AXES = {"+x": (1.0, 0.0, 0.0), "-x": (-1.0, 0.0, 0.0), "+y": (0.0, 1.0, 0.0),
        "-y": (0.0, -1.0, 0.0), "+z": (0.0, 0.0, 1.0), "-z": (0.0, 0.0, -1.0)}


def mat_mul(a, b):
    """4x4 matrices as 16 floats, column-major (glTF order)."""
    return [sum(a[k * 4 + r] * b[c * 4 + k] for k in range(4)) for c in range(4) for r in range(4)]


def node_matrix(node):
    if "matrix" in node:
        return [float(v) for v in node["matrix"]]
    tx, ty, tz = node.get("translation", (0.0, 0.0, 0.0))
    x, y, z, w = node.get("rotation", (0.0, 0.0, 0.0, 1.0))
    sx, sy, sz = node.get("scale", (1.0, 1.0, 1.0))
    return [(1 - 2 * (y * y + z * z)) * sx, 2 * (x * y + z * w) * sx, 2 * (x * z - y * w) * sx, 0.0,
            2 * (x * y - z * w) * sy, (1 - 2 * (x * x + z * z)) * sy, 2 * (y * z + x * w) * sy, 0.0,
            2 * (x * z + y * w) * sz, 2 * (y * z - x * w) * sz, (1 - 2 * (x * x + y * y)) * sz, 0.0,
            tx, ty, tz, 1.0]


def read_gltf(path):
    """scene.gltf (+ .bin) or .glb -> list of triangles in the scene's own
    coordinates (node transforms applied), each three (x, y, z) tuples."""
    with open(path, "rb") as f:
        data = f.read()
    glb_bin = None
    if data[:4] == b"glTF":
        _, _, total = struct.unpack_from("<III", data, 0)
        off, doc = 12, None
        while off + 8 <= min(total, len(data)):
            size, kind = struct.unpack_from("<II", data, off)
            chunk = data[off + 8:off + 8 + size]
            if kind == 0x4E4F534A:
                doc = json.loads(chunk.decode("utf-8"))
            elif kind == 0x004E4942 and glb_bin is None:
                glb_bin = chunk
            off += 8 + size
        if doc is None:
            sys.exit(f"{path}: no JSON chunk in the .glb")
    else:
        doc = json.loads(data.decode("utf-8"))
    base = os.path.dirname(os.path.abspath(path))
    buffers = []
    for b in doc.get("buffers", []):
        uri = b.get("uri")
        if uri is None:
            buffers.append(glb_bin or b"")
        elif uri.startswith("data:"):
            sys.exit(f"{path}: embedded data: buffers are not supported; download the glTF with a .bin file")
        else:
            name = os.path.basename(uri.replace("\\", "/"))     # stay inside the model's folder
            with open(os.path.join(base, name), "rb") as f:
                buffers.append(f.read())

    def accessor(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        fmt = {5126: "f", 5125: "I", 5123: "H", 5121: "B"}[a["componentType"]]
        size = struct.calcsize("<" + fmt * n)
        stride = view.get("byteStride") or size
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        raw = buffers[view["buffer"]]
        return [struct.unpack_from("<" + fmt * n, raw, start + i * stride) for i in range(a["count"])]

    tris = []

    def walk(index, parent):
        node = doc["nodes"][index]
        m = mat_mul(parent, node_matrix(node))
        if "mesh" in node:
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                if prim.get("mode", 4) != 4:
                    continue
                pos = [(m[0] * x + m[4] * y + m[8] * z + m[12],
                        m[1] * x + m[5] * y + m[9] * z + m[13],
                        m[2] * x + m[6] * y + m[10] * z + m[14]) for (x, y, z) in accessor(prim["attributes"]["POSITION"])]
                idx = [i[0] for i in accessor(prim["indices"])] if "indices" in prim else list(range(len(pos)))
                for k in range(0, len(idx) - 2, 3):
                    tris.append((pos[idx[k]], pos[idx[k + 1]], pos[idx[k + 2]]))
        for child in node.get("children", []):
            walk(child, m)

    identity = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
    scenes = doc.get("scenes") or [{"nodes": list(range(len(doc.get("nodes", []))))}]
    for root in scenes[doc.get("scene", 0)]["nodes"]:
        walk(root, identity)
    if not tris:
        sys.exit(f"{path}: no triangles found")
    return tris


def to_glove_frame(tris, forward, thumb, right_hand):
    """Model coordinates -> the glove frame (see the top of this file).
    forward: the model axis the knuckles point along; thumb: the axis the
    thumb is on."""
    f, t = AXES[forward], AXES[thumb]
    zax = (-f[0], -f[1], -f[2])
    yax = t
    xax = (yax[1] * zax[2] - yax[2] * zax[1], yax[2] * zax[0] - yax[0] * zax[2], yax[0] * zax[1] - yax[1] * zax[0])
    if xax == (0.0, 0.0, 0.0):
        sys.exit("--glove-forward and --glove-thumb must be different axes")
    flip = -1.0 if right_hand else 1.0       # a right-hand model becomes the left hand
    g = [tuple((flip * (p[0] * xax[0] + p[1] * xax[1] + p[2] * xax[2]),
                p[0] * yax[0] + p[1] * yax[1] + p[2] * yax[2],
                p[0] * zax[0] + p[1] * zax[1] + p[2] * zax[2]) for p in tri) for tri in tris]
    pts = [p for tri in g for p in tri]
    front, back = min(p[2] for p in pts), max(p[2] for p in pts)
    length = back - front
    scale = 1.0
    if not 0.15 <= length <= 0.40:           # not in metres: make it a 26 cm glove
        scale = 0.26 / length
    cuff = [p for p in pts if p[2] > back - 0.19 * length]     # the wrist end
    cx = (min(p[0] for p in cuff) + max(p[0] for p in cuff)) / 2.0
    cy = (min(p[1] for p in cuff) + max(p[1] for p in cuff)) / 2.0
    ox = cx + GLOVE_PALM_SIDE / scale
    oy = cy + GLOVE_THUMB_SIDE / scale
    oz = front + GLOVE_PALM_BACK / scale
    return [tuple(((p[0] - ox) * scale, (p[1] - oy) * scale, (p[2] - oz) * scale) for p in tri) for tri in g]


def find_glove(src):
    for folder in ("gloves", "glove"):
        d = os.path.join(src, folder)
        if not os.path.isdir(d):
            continue
        names = sorted(os.listdir(d))
        for name in ["scene.gltf"] + [n for n in names if n.lower().endswith((".gltf", ".glb"))]:
            if os.path.exists(os.path.join(d, name)):
                return os.path.join(d, name)
    return None



def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", required=True, help="folder with the downloads (pad STL files; gloves/scene.gltf)")
    ap.add_argument("--out", required=True, help="output folder (the game's data573 folder)")
    ap.add_argument("--glove", help="glove model (scene.gltf or .glb); default: <src>/gloves or <src>/glove")
    ap.add_argument("--glove-forward", default="+x", choices=sorted(AXES),
                    help="model axis the knuckles point along (default +x)")
    ap.add_argument("--glove-thumb", default="+z", choices=sorted(AXES),
                    help="model axis the thumb is on (default +z)")
    ap.add_argument("--glove-right", action="store_true", help="the model is a right-hand glove")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    shell_path = os.path.join(a.src, SHELL)
    if os.path.exists(shell_path):
        shell = read_stl(shell_path)
        pts = [p for t in shell for p in t]
        zmax = max(p[2] for p in pts)
        xc = (max(p[0] for p in pts) + min(p[0] for p in pts)) / 2.0
        body = shell
        back = os.path.join(a.src, BACK)
        if os.path.exists(back):
            body = shell + read_stl(back)
        write_fmm(os.path.join(a.out, "vr_pad_shell.fmm"), smooth(to_pad_frame(body, zmax, xc)))
        led = os.path.join(a.src, LED)
        if os.path.exists(led):
            write_fmm(os.path.join(a.out, "vr_pad_led.fmm"), smooth(to_pad_frame(read_stl(led), zmax, xc)))
    else:
        print(f"no {SHELL} in {a.src}: pad meshes not written")
    glove = a.glove or find_glove(a.src)
    if glove:
        tris = to_glove_frame(read_gltf(glove), a.glove_forward, a.glove_thumb, a.glove_right)
        write_fmm(os.path.join(a.out, "vr_glove.fmm"), smooth(tris, GLOVE_SMOOTH_COS))
    else:
        print(f"no gloves/scene.gltf in {a.src}: glove mesh not written (the game draws a plain glove)")


if __name__ == "__main__":
    main()
