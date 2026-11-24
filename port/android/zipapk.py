"""zipapk.py <out.apk> <root dir>: zip a staged APK folder the way Android wants
it without zipalign (2026-11-24): AndroidManifest.xml first, resources.arsc and
PNGs stored uncompressed with their data 4-byte aligned (required from
targetSdk 30), everything else deflated."""
import os, sys, zipfile

def main(out, root):
    names = []
    for d, _, files in os.walk(root):
        for f in files:
            names.append(os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/"))
    names.sort(key=lambda n: (n != "AndroidManifest.xml", n))
    with zipfile.ZipFile(out, "w") as z:
        for n in names:
            data = open(os.path.join(root, n), "rb").read()
            zi = zipfile.ZipInfo(n, date_time=(2026, 11, 24, 0, 0, 0))
            stored = n == "resources.arsc" or n.endswith(".png")
            zi.compress_type = zipfile.ZIP_STORED if stored else zipfile.ZIP_DEFLATED
            if stored:
                start = z.fp.tell() + 30 + len(n.encode("utf-8"))
                pad = (-(start + 4)) % 4          # an extra field of 4 bytes header + pad
                zi.extra = b"\x35\xd9" + pad.to_bytes(2, "little") + b"\0" * pad
            z.writestr(zi, data)
    with zipfile.ZipFile(out) as z:
        for zi in z.infolist():
            if zi.compress_type == zipfile.ZIP_STORED:
                off = zi.header_offset + 30 + len(zi.filename.encode("utf-8")) + len(zi.extra)
                assert off % 4 == 0, (zi.filename, off)

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
