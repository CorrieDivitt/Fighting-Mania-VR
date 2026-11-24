"""Minimal resources.arsc writer (2026-11-24): one package (id 0x7f) with one
type, "mipmap", and one entry, "ic_launcher", whose value is the path of the
icon PNG in the APK (res/mipmap/ic_launcher.png, default configuration). The
manifest refers to it as @mipmap/ic_launcher = 0x7f010000. Written without
aapt2, which is not available in the cloud build."""
import struct, sys

ICON_ID = 0x7f010000
ICON_PATH = "res/mipmap/ic_launcher.png"

def string_pool(strings):
    data = b""; offs = []
    for x in strings:
        offs.append(len(data))
        data += struct.pack("<H", len(x)) + x.encode("utf-16-le") + b"\0\0"
    while len(data) % 4: data += b"\0"
    hdr = 28
    size = hdr + 4 * len(strings) + len(data)
    return struct.pack("<HHIIIIII", 0x0001, hdr, size, len(strings), 0, 0, hdr + 4 * len(strings), 0) + \
        b"".join(struct.pack("<I", o) for o in offs) + data

def encode(pkg):
    values = string_pool([ICON_PATH])
    types = string_pool(["mipmap"])
    keys = string_pool(["ic_launcher"])
    spec = struct.pack("<HHIBBHI", 0x0202, 16, 16 + 4, 1, 0, 0, 1) + struct.pack("<I", 0)
    config = struct.pack("<I", 64) + b"\0" * 60
    hsize = 20 + len(config)
    entries = struct.pack("<HHI", 8, 0, 0) + struct.pack("<HBBI", 8, 0, 0x03, 0)   # key 0 -> string 0
    offsets = struct.pack("<I", 0)
    tsize = hsize + len(offsets) + len(entries)
    typ = struct.pack("<HHIBBHII", 0x0201, hsize, tsize, 1, 0, 0, 1, hsize + len(offsets)) + config + offsets + entries
    name = pkg.encode("utf-16-le")[:254].ljust(256, b"\0")
    phdr = 288
    body = types + keys + spec + typ
    package = struct.pack("<HHII", 0x0200, phdr, phdr + len(body), 0x7f) + name + \
        struct.pack("<IIIII", phdr, 1, phdr + len(types), 1, 0) + body
    total = 12 + len(values) + len(package)
    return struct.pack("<HHII", 0x0002, 12, total, 1) + values + package

if __name__ == "__main__":
    open(sys.argv[1], "wb").write(encode(sys.argv[2] if len(sys.argv) > 2 else "com.corriedivitt.fightingmaniavr"))
