"""Minimal Android binary XML (AXML) writer for an AndroidManifest.xml that
uses only literal values (no resource references), so the APK needs no
resources.arsc. Attribute names with framework resource ids come first in the
string pool, in the same order as the resource map, and each element's
attributes are sorted by resource id, as aapt2 writes them."""
import struct

ANDROID_NS = "http://schemas.android.com/apk/res/android"
RES = {  # android:attr -> framework resource id
    "theme": 0x01010000, "label": 0x01010001, "name": 0x01010003, "hasCode": 0x0101000c,
    "debuggable": 0x0101000f, "exported": 0x01010010, "launchMode": 0x0101001d,
    "screenOrientation": 0x0101001e, "configChanges": 0x0101001f, "value": 0x01010024,
    "minSdkVersion": 0x0101020c, "versionCode": 0x0101021b, "versionName": 0x0101021c,
    "targetSdkVersion": 0x01010270, "glEsVersion": 0x01010281, "required": 0x0101028e,
    "hardwareAccelerated": 0x010102d3, "extractNativeLibs": 0x010104ea,
    "authorities": 0x01010018, "resizeableActivity": 0x010104f6, "icon": 0x01010002,
    "process": 0x01010011, "taskAffinity": 0x01010012, "excludeFromRecents": 0x01010017, "noHistory": 0x0101022d,
    "defaultWidth": 0x010104f4, "defaultHeight": 0x010104f5,   # <layout> (the window size of a 2D activity, in dp)
}
T_REF, T_STRING, T_DEC, T_HEX, T_BOOL = 0x01, 0x03, 0x10, 0x11, 0x12   # T_REF: a resource id (resources.arsc)
T_DIM = 0x05   # a dimension: value = (number << 8) | unit (dp = 1)
def dp(n): return (n << 8) | 1

class Elem:
    def __init__(self, tag, attrs=None, children=None):
        self.tag, self.attrs, self.children = tag, attrs or [], children or []
    # attrs: (ns_is_android, name, type, value)

def encode(root):
    mapped, other = [], []
    def collect(e):
        for a in e.attrs:
            if a[0]:
                if a[1] not in mapped: mapped.append(a[1])
        for c in e.children: collect(c)
    collect(root)
    mapped.sort(key=lambda n: RES[n])
    strings = list(mapped)
    def s(x):
        if x not in strings: strings.append(x)
        return strings.index(x)
    s("android"); s(ANDROID_NS)
    def collect2(e):
        s(e.tag)
        for a in e.attrs:
            s(a[1])
            if a[2] == T_STRING: s(a[3])
        for c in e.children: collect2(c)
    collect2(root)
    # string pool (UTF-16)
    data = b""; offs = []
    for x in strings:
        offs.append(len(data))
        u = x.encode("utf-16-le")
        data += struct.pack("<H", len(x)) + u + b"\0\0"
    while len(data) % 4: data += b"\0"
    hdr = 28
    sp_size = hdr + 4 * len(strings) + len(data)
    sp = struct.pack("<HHIIIIII", 0x0001, hdr, sp_size, len(strings), 0, 0, hdr + 4 * len(strings), 0)
    sp += b"".join(struct.pack("<I", o) for o in offs) + data
    rm = struct.pack("<HHI", 0x0180, 8, 8 + 4 * len(mapped)) + b"".join(struct.pack("<I", RES[n]) for n in mapped)
    body = b""
    line = [1]
    pfx, uri = s("android"), s(ANDROID_NS)
    body += struct.pack("<HHIIIII", 0x0100, 16, 24, 1, 0xFFFFFFFF, pfx, uri)
    def emit(e):
        nonlocal body
        attrs = sorted(e.attrs, key=lambda a: (RES[a[1]] if a[0] else 0xFFFFFFFF, a[1]))
        ab = b""
        for nsa, name, typ, val in attrs:
            ns = uri if nsa else 0xFFFFFFFF
            if typ == T_STRING:
                raw = s(val); data_ = s(val)
            else:
                raw = 0xFFFFFFFF
                data_ = (0xFFFFFFFF if val else 0) if typ == T_BOOL else (val & 0xFFFFFFFF)
            ab += struct.pack("<IIIHBBI", ns, s(name), raw, 8, 0, typ, data_)
        size = 16 + 20 + len(ab)
        line[0] += 1
        body += struct.pack("<HHIIIIIHHHHHH", 0x0102, 16, size, line[0], 0xFFFFFFFF, 0xFFFFFFFF, s(e.tag),
                            20, 20, len(attrs), 0, 0, 0) + ab
        for c in e.children: emit(c)
        line[0] += 1
        body += struct.pack("<HHIIIII", 0x0103, 16, 24, line[0], 0xFFFFFFFF, 0xFFFFFFFF, s(e.tag))
    emit(root)
    body += struct.pack("<HHIIIII", 0x0101, 16, 24, line[0] + 1, 0xFFFFFFFF, pfx, uri)
    total = 8 + len(sp) + len(rm) + len(body)
    return struct.pack("<HHI", 0x0003, 8, total) + sp + rm + body
