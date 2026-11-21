#!/usr/bin/env python3
"""make_vr_hands.py - turn downloaded hand and glove models into the hand
options the VR cabinet offers (the glove panel on the cabinet's right side
cycles through them).

    python tools/make_vr_hands.py --src F:\\FightingMania\\work\\models --out data573

Each model is a glTF folder (scene.gltf + scene.bin + textures) under --src.
Their colours (texture, vertex colours, material colour) are baked into the
vertices, so the game needs no textures. The models are other people's work:
they stay on your PC (data573 is git-ignored) and their credits are listed
below and in port/README.md.

  glovewarm  "Hand With Gloves" by JUST (teenjust500), CC BY 4.0
             https://sketchfab.com/3d-models/hand-with-gloves-a55a1444b87a4e23a9f43db29df8c51f
  hulkhands  "Hulk Hand" by German_Martian, CC BY 4.0
             https://sketchfab.com/3d-models/hulk-hand-f7c4cf22bbc14d438a1378a91e9e4ddd
  humandark  "Fist" by zlgorithmy, CC BY 4.0
             https://sketchfab.com/3d-models/fist-6ece92e3e413486fb46022885d20e13e
  realistic  "Challenger boxing glove" by alban, CC BY 4.0
             https://sketchfab.com/3d-models/challenger-boxing-glove-b9b8b6aebfd146b8a11f840b2f8d0cca

Writes vr_hand_<name>.fmm for each model found, and vr_hands.txt listing
them in panel order with their display names. The black and red boxing
gloves come first in the game, from vr_glove.fmm (make_vr_models.py).

Mesh file "FMM2": uint32 vertex count, then per vertex nine float32
(position, normal, colour 0..1 display-encoded), three vertices per
triangle, metres, in the glove frame of a LEFT hand (the game mirrors it for
the right):
    origin  in the palm, where the controller's grip point is
    -z      out through the knuckles (the punch direction)
    +y      the thumb side
    +x      the palm side
Needs Pillow for the textures (pip install pillow); without it, textured
models get their material colour only.
"""
import argparse
import json
import math
import os
import struct
import sys

try:
    from PIL import Image
except ImportError:   # pragma: no cover
    Image = None

AXES = {"+x": (1.0, 0.0, 0.0), "-x": (-1.0, 0.0, 0.0), "+y": (0.0, 1.0, 0.0),
        "-y": (0.0, -1.0, 0.0), "+z": (0.0, 0.0, 1.0), "-z": (0.0, 0.0, -1.0)}

# Panel order (after the two boxing gloves the game always has: black and
# red, from vr_glove.fmm, make_vr_models.py). forward: model axis (or
# vector) the knuckles point along; thumb: model axis the thumb is on;
# right: the model is a right hand (mirrored to make the left); length: how
# long the finished hand is, knuckles to the back of the cut, metres (or
# scale: a fixed scale for a model already in metres); palm:
# how far behind the knuckles the palm (grip point) is, as a share of the
# length; palm_side: metres toward the palm from the middle; cut: keep only
# this far back from the knuckles (model units); skip: material names to
# leave out. The orientations were found by rendering each model in the
# glove frame beside the black glove (2026-11-21).
MODELS = [
    dict(name="realistic", title="Leather boxing gloves", forward="-x", thumb="+y", right=True,   # a right glove (left and right were swapped on the headset, 2026-11-21)
         length=0.28, palm=0.33, palm_side=0.020),
    dict(name="glovewarm", title="Fingerless gloves", forward=(-0.71, 0.0, 0.70), thumb="+y", right=True,
         length=0.24, palm=0.42, cut=130.0, skip=("shape_pose", "crosshair")),   # the figure's left arm, cut at the forearm
    dict(name="humandark", title="Bare fist", forward="+z", thumb="+x", right=True, scale=1.1, palm=0.30),   # already life size, in metres
    dict(name="hulkhands", title="Big green fist", forward="+y", thumb="+x", right=False, length=0.30, palm=0.28),
]
SMOOTH_NONE = True


def mat_mul(a, b):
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


def srgb_to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lin_to_srgb(c):
    c = max(0.0, min(1.0, c))
    return c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


def read_model(path, skip=()):
    """scene.gltf -> list of triangles; each triangle is three vertices
    (x, y, z, nx, ny, nz, r, g, b) in the scene's coordinates."""
    doc = json.load(open(path, "rb"))
    base = os.path.dirname(os.path.abspath(path))
    buffers = []
    for b in doc.get("buffers", []):
        name = os.path.basename(b["uri"].replace("\\", "/"))
        buffers.append(open(os.path.join(base, name), "rb").read())

    def accessor(index):
        a = doc["accessors"][index]
        view = doc["bufferViews"][a["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        ct = a["componentType"]
        fmt = {5126: "f", 5125: "I", 5123: "H", 5121: "B", 5122: "h", 5120: "b"}[ct]
        size = struct.calcsize("<" + fmt * n)
        stride = view.get("byteStride") or size
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        raw = buffers[view["buffer"]]
        out = [struct.unpack_from("<" + fmt * n, raw, start + i * stride) for i in range(a["count"])]
        if a.get("normalized") and ct != 5126:
            d = {5121: 255.0, 5123: 65535.0, 5120: 127.0, 5122: 32767.0}[ct]
            out = [tuple(v / d for v in t) for t in out]
        return out

    images = {}

    def texture(tex_index):
        if Image is None or tex_index is None:
            return None
        src = doc["textures"][tex_index].get("source")
        if src is None:
            return None
        if src not in images:
            uri = doc["images"][src].get("uri")
            p = os.path.join(base, uri.replace("\\", "/")) if uri else None
            if not p or not os.path.exists(p):
                images[src] = None
            else:
                im = Image.open(p).convert("RGB")
                if max(im.size) > 1024:
                    im = im.resize((min(1024, im.width), min(1024, im.height)))
                images[src] = (im, im.load())
        return images[src]

    tris = []

    def walk(index, parent):
        node = doc["nodes"][index]
        m = mat_mul(parent, node_matrix(node))
        if "mesh" in node:
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                if prim.get("mode", 4) != 4:
                    continue
                mat = doc["materials"][prim["material"]] if "material" in prim else {}
                if any(s in mat.get("name", "") for s in skip):
                    continue
                pbr = mat.get("pbrMetallicRoughness", {})
                factor = pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])
                tex = texture(pbr.get("baseColorTexture", {}).get("index")) if "baseColorTexture" in pbr else None
                at = prim["attributes"]
                pos = accessor(at["POSITION"])
                nrm = accessor(at["NORMAL"]) if "NORMAL" in at else None
                uv = accessor(at["TEXCOORD_0"]) if "TEXCOORD_0" in at and tex else None
                col = accessor(at["COLOR_0"]) if "COLOR_0" in at else None
                verts = []
                for i, (x, y, z) in enumerate(pos):
                    px = m[0] * x + m[4] * y + m[8] * z + m[12]
                    py = m[1] * x + m[5] * y + m[9] * z + m[13]
                    pz = m[2] * x + m[6] * y + m[10] * z + m[14]
                    if nrm:
                        a, b2, c = nrm[i]
                        nx = m[0] * a + m[4] * b2 + m[8] * c
                        ny = m[1] * a + m[5] * b2 + m[9] * c
                        nz = m[2] * a + m[6] * b2 + m[10] * c
                    else:
                        nx = ny = nz = 0.0
                    # colour, in linear light while it is multiplied, then display-encoded
                    r, g, bl = factor[0], factor[1], factor[2]   # glTF factors are linear already
                    if tex and uv:
                        im, pix = tex
                        u, v = uv[i][0] % 1.0, uv[i][1] % 1.0
                        tr, tg, tb = pix[min(im.width - 1, int(u * im.width)), min(im.height - 1, int(v * im.height))]
                        r *= srgb_to_lin(tr / 255.0); g *= srgb_to_lin(tg / 255.0); bl *= srgb_to_lin(tb / 255.0)
                    if col:
                        r *= col[i][0]; g *= col[i][1]; bl *= col[i][2]
                    verts.append((px, py, pz, nx, ny, nz, lin_to_srgb(r), lin_to_srgb(g), lin_to_srgb(bl)))
                idx = [t[0] for t in accessor(prim["indices"])] if "indices" in prim else list(range(len(pos)))
                for k in range(0, len(idx) - 2, 3):
                    tris.append((verts[idx[k]], verts[idx[k + 1]], verts[idx[k + 2]]))
        for child in node.get("children", []):
            walk(child, m)

    identity = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
    scenes = doc.get("scenes") or [{"nodes": list(range(len(doc.get("nodes", []))))}]
    for root in scenes[doc.get("scene", 0)]["nodes"]:
        walk(root, identity)
    return tris


def face_normal(t):
    ax, ay, az = t[0][:3]; bx, by, bz = t[1][:3]; cx, cy, cz = t[2][:3]
    ux, uy, uz = bx - ax, by - ay, bz - az
    vx, vy, vz = cx - ax, cy - ay, cz - az
    n = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
    l = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
    return (n[0] / l, n[1] / l, n[2] / l)


def to_glove_frame(tris, spec):
    """Rotate into the glove frame (left hand), keep the part asked for, and
    scale and place it so the knuckles are at -z and the palm at the origin."""
    def vec(a):
        v = AXES[a] if isinstance(a, str) else a
        l = math.sqrt(sum(c * c for c in v))
        return tuple(c / l for c in v)
    f, t = vec(spec["forward"]), vec(spec["thumb"])
    zax = (-f[0], -f[1], -f[2])
    d = sum(t[k] * zax[k] for k in range(3))              # make the thumb axis square to the forward one
    yax = vec(tuple(t[k] - d * zax[k] for k in range(3)))
    xax = (yax[1] * zax[2] - yax[2] * zax[1], yax[2] * zax[0] - yax[0] * zax[2], yax[0] * zax[1] - yax[1] * zax[0])
    flip = -1.0 if spec["right"] else 1.0

    def tf(v):
        x, y, z = v[0], v[1], v[2]
        nx, ny, nz = v[3], v[4], v[5]
        return (flip * (x * xax[0] + y * xax[1] + z * xax[2]), x * yax[0] + y * yax[1] + z * yax[2],
                x * zax[0] + y * zax[1] + z * zax[2],
                flip * (nx * xax[0] + ny * xax[1] + nz * xax[2]), nx * yax[0] + ny * yax[1] + nz * yax[2],
                nx * zax[0] + ny * zax[1] + nz * zax[2]) + tuple(v[6:9])

    g = [tuple(tf(v) for v in tri) for tri in tris]
    if spec["right"]:   # mirroring turns the triangles inside out
        g = [(tri[0], tri[2], tri[1]) for tri in g]
    keep = spec.get("keep")
    if keep:
        g = [tri for tri in g if keep(tri)]
    pts = [v for tri in g for v in tri]
    front = min(p[2] for p in pts)
    back = spec.get("cut")
    if back is not None:   # cut off what lies further back than this (model units, glove frame)
        g = [tri for tri in g if max(v[2] for v in tri) <= front + back]
        pts = [v for tri in g for v in tri]
    back = max(p[2] for p in pts)
    scale = spec["scale"] if "scale" in spec else spec["length"] / (back - front)
    cx = (min(p[0] for p in pts) + max(p[0] for p in pts)) / 2.0 + spec.get("palm_side", 0.0) / scale
    cy = (min(p[1] for p in pts) + max(p[1] for p in pts)) / 2.0
    oz = front + spec["palm"] * (back - front)
    out = []
    for tri in g:
        fn = face_normal(tri)
        vs = []
        for v in tri:
            n = v[3:6]
            if n == (0.0, 0.0, 0.0) or SMOOTH_NONE is False:
                n = fn
            l = math.sqrt(n[0] ** 2 + n[1] ** 2 + n[2] ** 2) or 1.0
            vs.append(((v[0] - cx) * scale, (v[1] - cy) * scale, (v[2] - oz) * scale,
                       n[0] / l, n[1] / l, n[2] / l) + tuple(v[6:9]))
        out.append(vs)
    return out


def write_fmm2(path, tris, tint=None):
    with open(path, "wb") as f:
        f.write(b"FMM2")
        f.write(struct.pack("<I", len(tris) * 3))
        for tri in tris:
            for v in tri:
                c = tint if tint else v[6:9]
                f.write(struct.pack("<9f", *(v[:6] + tuple(c))))
    pts = [v for tri in tris for v in tri]
    size = [max(p[k] for p in pts) - min(p[k] for p in pts) for k in range(3)]
    print(f"{os.path.basename(path)}: {len(tris)} triangles, {size[0]:.3f} x {size[1]:.3f} x {size[2]:.3f} m")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", required=True, help="the models folder (one glTF folder per hand)")
    ap.add_argument("--out", required=True, help="data573")
    a = ap.parse_args()
    listing = []
    for spec in MODELS:
        folder = os.path.join(a.src, spec.get("src", spec["name"]))
        path = os.path.join(folder, "scene.gltf")
        if not os.path.exists(path):
            print(f"not found, skipped: {path}")
            continue
        tris = to_glove_frame(read_model(path, spec.get("skip", ())), spec)
        out = os.path.join(a.out, f"vr_hand_{spec['name']}.fmm")
        write_fmm2(out, tris, spec.get("tint"))
        listing.append(f"{spec['name']} {spec['title']}")
    with open(os.path.join(a.out, "vr_hands.txt"), "w") as f:
        f.write("\n".join(listing) + "\n")
    print(f"vr_hands.txt: {len(listing)} hands")
    return 0 if listing else 1


if __name__ == "__main__":
    sys.exit(main())
