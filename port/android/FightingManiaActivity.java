/* FightingManiaActivity - Fighting Mania VR on the Meta Quest (2026-11-24).
 * SDL's activity, with SDL linked into libmain.so (no separate libSDL3.so),
 * the game's folders under the app's own storage
 *   /data/data/com.corriedivitt.fightingmaniavr/files/ (private)
 *     data/   the player's game data (from setup on the PC) and 700b01.22g
 *     game/   game.toml and GQ918_EAA_main.exe
 *     psxrecomp/bios/700B01.toml
 *     assets/ our pad and hand models (.fmm, vr_hands.txt)
 *     user/   settings, the saved RTC; also the working directory
 *     logs/   console_last.txt, play logs
 *
 * Getting the player's files in (no run-as on a release build):
 *   /sdcard/Android/data/com.corriedivitt.fightingmaniavr/files/import/
 * The Quest install script (adb push) or SideQuest's file manager puts setup's
 * eight files there. On every start each known file found there is checked by
 * size and SHA-256 (the same pins setup checks, port/fm_dump_ids.h), copied
 * into private storage (.part, then rename) and removed from import/.
 * import/STATUS.txt says what is there, what was taken and what is still
 * missing or wrong. m48t58.bin (the RTC) is taken as it is; a missing one is
 * made all zeros (the game boots from a blank RTC, checked 2026-11-22).
 *
 * Our own files ship inside the APK under assets/fm/ and are copied into
 * private storage once per versionCode (files/.bundle_version).
 *
 * files/env.txt (optional, written by quest_vr.ps1): one NAME=VALUE per line,
 * set before the game starts (renderer, resolution, profiler...). */
package com.corriedivitt.fightingmaniavr;

import android.content.res.AssetManager;
import android.os.Bundle;
import android.system.Os;
import android.util.Log;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileWriter;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;
import org.libsdl.app.SDLActivity;

public class FightingManiaActivity extends SDLActivity {
    private static final String TAG = "FightingManiaVR";

    /* name, folder under files/, size, SHA-256 (null: any content of that size) */
    private static final Object[][] PLAYER_FILES = {
        { "main_flash.bin",     "data", 16777216L, "93eebd33bee69a3fda6a0ca41e9a9ff2d2268df9c64d3d3231d1fb01b01ca146" },
        { "card1.bin",          "data", 33554432L, "6c8e7278fd6cbd0b3e2bb0a3da3d0eb8f631c1000a59cb0248d280126db4f8d4" },
        { "cart_eeprom.bin",    "data", 548L,      "6a1273bbc2e71aab2efb9aafa23e0009ea78df397eecd39c49c1dcf8553de549" },
        { "cart_id.bin",        "data", 8L,        "2980fd1dcd6433ac65355886bd009221f60d43960b25863a1cd4232b9cca8f8b" },
        { "h8_response.bin",    "data", 64L,       "efe5b8c89a3aff8f9defdb6b51da22b0a25796de26bfb57003b42234c0a5e3ce" },
        { "700b01.22g",         "data", 524288L,   "cc8a6628a324ac57e4773b92614bf64eff9fef5109a4a038e3a63872955c3256" },
        { "GQ918_EAA_main.exe", "game", 1488896L,  "e1c9916e6da806108e7f75580c8fea9a88490bc04018137c0e3c997119b7210d" },
        { "m48t58.bin",         "data", 8192L,     null },
    };

    /* The app's private storage (/data/data/<package>/files). Folders that adb
     * makes under /sdcard/Android/data before the app does belong to the shell
     * and the app may not read them (2026-11-23); the import folder is made by
     * the app itself (getExternalFilesDir) so the player's files can go there. */
    private String base() {
        return getFilesDir().getAbsolutePath();
    }

    private static boolean copy(InputStream in, File to) {
        File part = new File(to.getPath() + ".part");
        try {
            OutputStream out = new FileOutputStream(part);
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            out.close();
            in.close();
            if (to.exists() && !to.delete()) return false;
            return part.renameTo(to);
        } catch (Exception e) {
            Log.e(TAG, "copy to " + to + " failed", e);
            part.delete();
            return false;
        }
    }

    private static String sha256(File f) {
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            InputStream in = new FileInputStream(f);
            byte[] buf = new byte[1 << 16];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
            in.close();
            StringBuilder sb = new StringBuilder();
            for (byte b : md.digest()) sb.append(String.format("%02x", b));
            return sb.toString();
        } catch (Exception e) {
            return "";
        }
    }

    /* Our shipped files: APK assets/fm/** -> files/**, once per versionCode. */
    private void unpackBundle(String d) {
        long ver = 0;
        try { ver = getPackageManager().getPackageInfo(getPackageName(), 0).getLongVersionCode(); } catch (Exception e) { }
        File stamp = new File(d + "/.bundle_version");
        try {
            if (stamp.exists()) {
                java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(stamp));
                String s = r.readLine();
                r.close();
                if (s != null && s.trim().equals(Long.toString(ver))) return;
            }
        } catch (Exception e) { }
        AssetManager am = getAssets();
        int n = unpackDir(am, "fm", d);
        Log.i(TAG, "unpacked " + n + " bundled files (version " + ver + ")");
        try { FileWriter w = new FileWriter(stamp); w.write(Long.toString(ver) + "\n"); w.close(); } catch (Exception e) { }
    }

    private int unpackDir(AssetManager am, String path, String d) {
        int n = 0;
        try {
            String[] list = am.list(path);
            if (list == null) return 0;
            for (String name : list) {
                String sub = path + "/" + name;
                String[] kids = am.list(sub);
                if (kids != null && kids.length > 0) { n += unpackDir(am, sub, d); continue; }
                File to = new File(d + "/" + sub.substring(3));   /* drop "fm/" */
                to.getParentFile().mkdirs();
                if (copy(am.open(sub), to)) n++;
            }
        } catch (Exception e) {
            Log.e(TAG, "unpack " + path + " failed", e);
        }
        return n;
    }

    /* The player's files from import/ (see the top). */
    private void importPlayerFiles(String d) {
        File imp = getExternalFilesDir("import");
        if (imp == null) { Log.e(TAG, "no import folder (shared storage not mounted?)"); return; }
        StringBuilder st = new StringBuilder();
        st.append("Fighting Mania VR - game files\n");
        st.append("Put the eight files that FightingManiaVR-setup made in this folder, then start the game.\n\n");
        int missing = 0;
        for (Object[] pf : PLAYER_FILES) {
            String name = (String) pf[0], dir = (String) pf[1], want = (String) pf[3];
            long size = (Long) pf[2];
            File src = new File(imp, name), dst = new File(d + "/" + dir + "/" + name);
            String line;
            if (src.isFile()) {
                String got = want != null ? sha256(src) : null;
                if (src.length() != size) line = "WRONG FILE (size " + src.length() + ", expected " + size + ") - left here";
                else if (want != null && !want.equals(got)) line = "WRONG FILE (not the expected content; run setup again) - left here";
                else {
                    boolean ok = false;
                    try { ok = copy(new FileInputStream(src), dst); } catch (Exception e) { }
                    if (ok) { src.delete(); line = "imported"; }
                    else line = "COULD NOT COPY - left here";
                }
                Log.i(TAG, "import " + name + ": " + line);
            } else if (dst.isFile()) {
                line = "ok (imported earlier)";
            } else if (name.equals("m48t58.bin")) {
                try { FileOutputStream o = new FileOutputStream(dst); o.write(new byte[8192]); o.close(); } catch (Exception e) { }
                line = "not given: a blank one was made";
            } else {
                line = "MISSING";
                missing++;
            }
            st.append(String.format("%-20s %s\n", name, line));
        }
        st.append(missing == 0 ? "\nAll game files are in place.\n" : "\n" + missing + " file(s) still missing: the game cannot start.\n");
        try { FileWriter w = new FileWriter(new File(imp, "STATUS.txt")); w.write(st.toString()); w.close(); } catch (Exception e) { }
        if (missing > 0) Log.w(TAG, missing + " game file(s) missing; see " + imp + "/STATUS.txt");
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        String d = base();
        for (String sub : new String[] { "data", "game", "psxrecomp/bios", "user", "logs", "assets" })
            new File(d + "/" + sub).mkdirs();
        unpackBundle(d);
        importPlayerFiles(d);
        try {
            Os.setenv("FM573_DATA", d + "/data", true);
            Os.setenv("FM573_ASSETS", d + "/assets", true);
            Os.setenv("FM573_USER", d + "/user", true);
            Os.setenv("FM573_LOG_DIR", d + "/logs", true);
            /* Fast boot (fm_board.c) stays on: the BIOS boot and the flash check
             * run fast-forwarded. FM573_FAST_BOOT=0 / FM573_BENCH=1 in env.txt
             * for the benchmark. */
            File env = new File(d + "/env.txt");
            if (env.exists()) {
                java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(env));
                String line;
                while ((line = r.readLine()) != null) {
                    line = line.trim();
                    int eq = line.indexOf('=');
                    if (line.isEmpty() || line.startsWith("#") || eq <= 0) continue;
                    Os.setenv(line.substring(0, eq).trim(), line.substring(eq + 1).trim(), true);
                    Log.i(TAG, "env " + line);
                }
                r.close();
            }
        } catch (Exception e) {
            Log.e(TAG, "setenv failed", e);
        }
        Log.i(TAG, "files in " + d);
        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "main" };
    }

    /* FM573_RENDERER (env.txt): opengl (GLES 3.2, the default) or software. */
    private static String renderer() {
        String r = System.getenv("FM573_RENDERER");
        return (r == null || r.isEmpty()) ? "opengl" : r;
    }

    @Override
    protected String[] getArguments() {
        String d = base();
        return new String[] {
            "--bios", d + "/data/700b01.22g",
            "--game", d + "/game/game.toml",
            "--renderer", renderer(),
            "--no-launcher"
        };
    }
}
