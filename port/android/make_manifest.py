import sys
sys.path.insert(0, sys.path[0])
from axml import Elem, encode, T_REF, T_STRING, T_DEC, T_HEX, T_BOOL, T_DIM, dp
# make_manifest.py <out> [--release]: --release = not debuggable (a player build; no run-as).
RELEASE = "--release" in sys.argv[2:]
ICON = 0x7f010000   # @mipmap/ic_launcher (arsc.py)
THEME_NODISPLAY = 0x01030055   # @android:style/Theme.NoDisplay (a framework resource, no arsc entry needed)
PKG = "com.corriedivitt.fightingmaniavr"
A = True
cfg = 0x80 | 0x20 | 0x10 | 0x400 | 0x800 | 0x100 | 0x200 | 0x40 | 0x4 | 0x2000 | 0x40000000
root = Elem("manifest", [(False, "package", T_STRING, PKG), (A, "versionCode", T_DEC, 38), (A, "versionName", T_STRING, "0.38")], [
    Elem("uses-sdk", [(A, "minSdkVersion", T_DEC, 32), (A, "targetSdkVersion", T_DEC, 32)]),
    Elem("uses-feature", [(A, "glEsVersion", T_HEX, 0x00030002), (A, "required", T_BOOL, True)]),
    # Meta Quest VR app (2026-11-23): head tracking, and the Khronos OpenXR loader's
    # runtime broker (Android 11+ package visibility) and permissions.
    Elem("uses-feature", [(A, "name", T_STRING, "android.hardware.vr.headtracking"), (A, "required", T_BOOL, True)]),
    # Hand tracking (2026-11-24): optional, so the app still runs with it off in the headset.
    Elem("uses-feature", [(A, "name", T_STRING, "oculus.software.handtracking"), (A, "required", T_BOOL, False)]),
    Elem("uses-permission", [(A, "name", T_STRING, "com.oculus.permission.HAND_TRACKING")]),
    Elem("uses-permission", [(A, "name", T_STRING, "org.khronos.openxr.permission.OPENXR")]),
    Elem("uses-permission", [(A, "name", T_STRING, "org.khronos.openxr.permission.OPENXR_SYSTEM")]),
    Elem("queries", [], [
        Elem("provider", [(A, "authorities", T_STRING, "org.khronos.openxr.runtime_broker;org.khronos.openxr.system_runtime_broker")]),
        Elem("intent", [], [Elem("action", [(A, "name", T_STRING, "org.khronos.openxr.OpenXRRuntimeService")])]),
        Elem("intent", [], [Elem("action", [(A, "name", T_STRING, "org.khronos.openxr.OpenXRApiLayerService")])]),
    ]),
    Elem("application", [(A, "label", T_STRING, "Fighting Mania VR"), (A, "hasCode", T_BOOL, True),
                         (A, "debuggable", T_BOOL, not RELEASE), (A, "extractNativeLibs", T_BOOL, True),
                         (A, "icon", T_REF, ICON),
                         (A, "hardwareAccelerated", T_BOOL, True)], [
        Elem("meta-data", [(A, "name", T_STRING, "com.oculus.supportedDevices"), (A, "value", T_STRING, "quest2|questpro|quest3|quest3s")]),
        Elem("meta-data", [(A, "name", T_STRING, "com.oculus.handtracking.frequency"), (A, "value", T_STRING, "HIGH")]),
        Elem("meta-data", [(A, "name", T_STRING, "com.oculus.handtracking.version"), (A, "value", T_STRING, "V2.0")]),
        Elem("activity", [(A, "name", T_STRING, PKG + ".FightingManiaActivity"), (A, "exported", T_BOOL, True),
                          (A, "label", T_STRING, "Fighting Mania VR"), (A, "launchMode", T_DEC, 2),
                          (A, "screenOrientation", T_DEC, 0), (A, "configChanges", T_HEX, cfg),
                          (A, "resizeableActivity", T_BOOL, False)], [
            Elem("intent-filter", [], [
                Elem("action", [(A, "name", T_STRING, "android.intent.action.MAIN")]),
                Elem("category", [(A, "name", T_STRING, "com.oculus.intent.category.VR")]),
                Elem("category", [(A, "name", T_STRING, "android.intent.category.LAUNCHER")]),
            ]),
        ]),
        # The game switch (2026-11-24): a window-less activity in a process of its own that waits for the
        # game's process to end, then starts the game again (it loads the other game's library).
        Elem("activity", [(A, "theme", T_REF, THEME_NODISPLAY), (A, "name", T_STRING, PKG + ".RestartActivity"),
                          (A, "exported", T_BOOL, False), (A, "process", T_STRING, ":restart"),
                          (A, "excludeFromRecents", T_BOOL, True), (A, "noHistory", T_BOOL, True)]),
        # The folder window (v0.36): a plain 2D activity in a process of its own where the player picks the folder
        # with their MAME files (Android's folder picker), set up from there, and starts the game. Exported so that
        # `adb shell am start` can start it (the shell is not the app's uid). <layout>: the panel size on the Quest
        # (without it Horizon opens a 400x640dp portrait panel). taskAffinity (v0.38): its own task, so a start from
        # RestartActivity's task (pause menu path) does not inherit that task's default panel size.
        Elem("activity", [(A, "name", T_STRING, PKG + ".MameFolderActivity"), (A, "exported", T_BOOL, True),
                          (A, "label", T_STRING, "MAME folder"), (A, "process", T_STRING, ":files"),
                          (A, "taskAffinity", T_STRING, PKG + ".files"),
                          (A, "configChanges", T_HEX, cfg)], [
            Elem("layout", [(A, "defaultWidth", T_DIM, dp(1024)), (A, "defaultHeight", T_DIM, dp(640))]),
        ]),
    ]),
])
open(sys.argv[1], "wb").write(encode(root))
