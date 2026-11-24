/* FightingManiaActivity - the Quest benchmark build (2026-11-23).
 * SDL's activity, with SDL linked into libmain.so (no separate libSDL3.so),
 * the game's folders under the app's own storage
 *   /data/data/com.corriedivitt.fightingmaniavr/files/ (private; filled with run-as)
 *     data/   the game data from setup (adb push) and 700b01.22g
 *     game/   game.toml and GQ918_EAA_main.exe
 *     user/   settings, RTC; also the working directory
 *     logs/   console_last.txt
 * and the benchmark on: fast-forward for 60 s, then normal speed, logged to
 * logcat (tag SDL/APP) and logs/console_last.txt. Flat window, software
 * renderer (the GL renderer is desktop GL; GLES comes later). */
package com.corriedivitt.fightingmaniavr;

import android.os.Bundle;
import android.system.Os;
import android.util.Log;
import java.io.File;
import org.libsdl.app.SDLActivity;

public class FightingManiaActivity extends SDLActivity {
    /* The app's private storage (/data/data/<package>/files). Folders that adb
     * made under /sdcard/Android/data belong to the shell and the app may not
     * read them (Permission denied, 2026-11-23); quest_bench.ps1 copies the
     * files in with run-as instead (the benchmark APK is debuggable). */
    private String base() {
        return getFilesDir().getAbsolutePath();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        String d = base();
        for (String sub : new String[] { "data", "game", "psxrecomp/bios", "user", "logs", "assets" })
            new File(d + "/" + sub).mkdirs();
        try {
            Os.setenv("FM573_DATA", d + "/data", true);
            Os.setenv("FM573_ASSETS", d + "/assets", true);
            Os.setenv("FM573_USER", d + "/user", true);
            Os.setenv("FM573_LOG_DIR", d + "/logs", true);
            Os.setenv("FM573_FAST_BOOT", "0", true);
            if (System.getenv("FM573_BENCH") == null) Os.setenv("FM573_BENCH", "1", true);
        } catch (Exception e) {
            Log.e("FightingManiaVR", "setenv failed", e);
        }
        Log.i("FightingManiaVR", "files in " + d);
        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    @Override
    protected String[] getArguments() {
        String d = base();
        return new String[] {
            "--bios", d + "/data/700b01.22g",
            "--game", d + "/game/game.toml",
            "--renderer", "software",
            "--no-launcher"
        };
    }
}
