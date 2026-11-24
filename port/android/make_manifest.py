import sys
sys.path.insert(0, sys.path[0])
from axml import Elem, encode, T_STRING, T_DEC, T_HEX, T_BOOL
PKG = "com.corriedivitt.fightingmaniavr"
A = True
cfg = 0x80 | 0x20 | 0x10 | 0x400 | 0x800 | 0x100 | 0x200 | 0x40 | 0x4 | 0x2000 | 0x40000000
root = Elem("manifest", [(False, "package", T_STRING, PKG), (A, "versionCode", T_DEC, 3), (A, "versionName", T_STRING, "0.3-bench")], [
    Elem("uses-sdk", [(A, "minSdkVersion", T_DEC, 32), (A, "targetSdkVersion", T_DEC, 32)]),
    Elem("uses-feature", [(A, "glEsVersion", T_HEX, 0x00030000), (A, "required", T_BOOL, True)]),
    Elem("application", [(A, "label", T_STRING, "Fighting Mania VR (benchmark)"), (A, "hasCode", T_BOOL, True),
                         (A, "debuggable", T_BOOL, True), (A, "extractNativeLibs", T_BOOL, True),
                         (A, "hardwareAccelerated", T_BOOL, True)], [
        Elem("activity", [(A, "name", T_STRING, PKG + ".FightingManiaActivity"), (A, "exported", T_BOOL, True),
                          (A, "label", T_STRING, "Fighting Mania VR (benchmark)"), (A, "launchMode", T_DEC, 2),
                          (A, "screenOrientation", T_DEC, 0), (A, "configChanges", T_HEX, cfg)], [
            Elem("intent-filter", [], [
                Elem("action", [(A, "name", T_STRING, "android.intent.action.MAIN")]),
                Elem("category", [(A, "name", T_STRING, "android.intent.category.LAUNCHER")]),
            ]),
        ]),
    ]),
])
open(sys.argv[1], "wb").write(encode(root))
