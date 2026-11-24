# port/android: the native Meta Quest build (benchmark stage, 2026-11-23)

Phase 8 (t801). This stage runs the recompiled game natively on the Quest in a flat
window with the software renderer and measures its speed. No VR yet: the runtime's
GL renderer and our VR scene are desktop OpenGL, and the OpenXR backend is Win32 only.

## What is here
- `FightingManiaActivity.java`: SDL3's SDLActivity with SDL linked into libmain.so
  (getLibraries = main), the folders under the app's storage
  (`/sdcard/Android/data/com.corriedivitt.fightingmaniavr/files/{data,game,user,logs,assets}`,
  set as FM573_DATA / FM573_USER / FM573_LOG_DIR / FM573_ASSETS), the runtime's
  arguments (`--bios data/700b01.22g --game game/game.toml --renderer software
  --no-launcher`), FM573_FAST_BOOT=0 and FM573_BENCH=1.
- `axml.py`, `make_manifest.py`: write the binary AndroidManifest.xml (only literal
  values, so the APK needs no resources.arsc and no aapt2).
- `android-arm64.cmake`: the CMake toolchain (CMAKE_SYSTEM_NAME Android, API 29 headers,
  arm64-v8a, c++_static, lld, compiler-rt).

## Runtime changes it needs (all guarded, Windows build unchanged)
- psxrecomp573 `runtime/runtime.cmake`: on ANDROID the target is a SHARED library named
  `main` (SDL's activity loads libmain.so and calls SDL_main) and links GLESv3, EGL,
  android, log instead of desktop GL; `runtime/src/android_gl_stubs.c` stubs the two
  desktop-only GL calls (glGetTexImage, glClearDepth).
- `runtime/src/psx_fiber.c`: an AArch64 context switch for Android (bionic has no
  getcontext/makecontext/swapcontext).
- `runtime/src/main.cpp`: ovl_look_catalog_snapshot() only uses the launcher's mod
  provider when RECOMP_LAUNCHER is defined (a build without the launcher UI).
- `port/fm_board.c`: FM573_BENCH (fast-forward for FM573_BENCH_FF_S s, default 60, then
  normal speed; game fps every 2 s via SDL_Log = logcat tag SDL/APP); on Android stdout
  and stderr go to $FM573_LOG_DIR/console_last.txt and the working directory is $FM573_USER.

## How it was built (in the cloud, Linux)
Clang 18 with the NDK 27.3 sysroot copied from the user's SDK; SDL 3.4.10, zlib 1.3.1 and
libwebp 4fa21912 from source (FETCHCONTENT_SOURCE_DIR_*):

    cmake -S port -B qb -G Ninja -DCMAKE_TOOLCHAIN_FILE=port/android/android-arm64.cmake \
      -DCMAKE_BUILD_TYPE=Release -DPSX_OPENXR=OFF -DPSX_RECOMP_UI=OFF \
      -DFETCHCONTENT_SOURCE_DIR_SDL3=<SDL> -DFETCHCONTENT_SOURCE_DIR_PSX_ZLIB=<zlib> \
      -DFETCHCONTENT_SOURCE_DIR_PSX_LIBWEBP=<libwebp>
    ninja -C qb fm-runtime            # libmain.so, about 50 MB stripped (2 cores: ~5 min)
    javac --release 11 -cp android.jar  SDL's org/libsdl/app/*.java + FightingManiaActivity.java
    java -cp d8.jar com.android.tools.r8.D8 --min-api 32 --lib android.jar classes/**.class
    python make_manifest.py AndroidManifest.xml
    zip: AndroidManifest.xml, classes.dex, lib/arm64-v8a/libmain.so
    apksigner sign (debug key) --min-sdk-version 32

## Running it
`F:\FightingMania\work\quest\quest_bench.ps1` installs the APK, pushes the game data from
setup (work\setup_test), game.toml + the EXE and 700B01.toml, starts the app, waits
135 s and pulls logcat and console_last.txt into work\quest. Wear the headset while it runs.
