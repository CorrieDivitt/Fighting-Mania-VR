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
 * set before the game starts (renderer, resolution, profiler...).
 *
 * Two games (2026-11-24): Fighting Mania (libmain.so, data/, game/) and Punch
 * Mania 2 (libmain_pm2.so, data_pm2/, game_pm2/). files/user/game_choice.txt
 * ("fm" or "pm2", written by the pause menu's GAME switch) says which one this
 * start loads; Punch Mania 2's files come in through import/pm2/. If the chosen
 * game's library or files are missing, Fighting Mania starts. The two share
 * assets/ and user/ (settings; Punch Mania 2's RTC is user/m48t58_pm2.bin).
 * The switch itself: switchGame() below and RestartActivity. */
package com.corriedivitt.fightingmaniavr;

import android.content.Intent;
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
    private static final Object[][] PLAYER_FILES_FM = {
        { "main_flash.bin",     "data", 16777216L, "93eebd33bee69a3fda6a0ca41e9a9ff2d2268df9c64d3d3231d1fb01b01ca146" },
        { "card1.bin",          "data", 33554432L, "6c8e7278fd6cbd0b3e2bb0a3da3d0eb8f631c1000a59cb0248d280126db4f8d4" },
        { "cart_eeprom.bin",    "data", 548L,      "6a1273bbc2e71aab2efb9aafa23e0009ea78df397eecd39c49c1dcf8553de549" },
        { "cart_id.bin",        "data", 8L,        "2980fd1dcd6433ac65355886bd009221f60d43960b25863a1cd4232b9cca8f8b" },
        { "h8_response.bin",    "data", 64L,       "efe5b8c89a3aff8f9defdb6b51da22b0a25796de26bfb57003b42234c0a5e3ce" },
        { "700b01.22g",         "data", 524288L,   "cc8a6628a324ac57e4773b92614bf64eff9fef5109a4a038e3a63872955c3256" },
        { "GQ918_EAA_main.exe", "game", 1488896L,  "e1c9916e6da806108e7f75580c8fea9a88490bc04018137c0e3c997119b7210d" },
        { "m48t58.bin",         "data", 8192L,     null },
    };
    /* Punch Mania 2: setup --game pm2 makes these nine; they go in import/pm2/ */
    private static final Object[][] PLAYER_FILES_PM2 = {
        { "main_flash.bin",     "data_pm2", 16777216L, "43eaadc180245295214b78e72363dd2b8883bb0201626fa3c7a6b5d18980ac14" },
        { "card1.bin",          "data_pm2", 33554432L, "80e8c28bb2d7372f90a5b34352ff56852555b2e8277f589b2b5f755247ddd531" },
        { "card2.bin",          "data_pm2", 67108864L, "2f2e473779fe0099eb664840b8acad9406b80176a0dfc0a9e9635111df35cf60" },
        { "cart_eeprom.bin",    "data_pm2", 548L,      "d50ce22b5e585a8c7a130589b5f469deed2acd841fe06c2a34646da50bd7a498" },
        { "cart_id.bin",        "data_pm2", 8L,        "2980fd1dcd6433ac65355886bd009221f60d43960b25863a1cd4232b9cca8f8b" },
        { "h8_response.bin",    "data_pm2", 64L,       "efe5b8c89a3aff8f9defdb6b51da22b0a25796de26bfb57003b42234c0a5e3ce" },
        { "700b01.22g",         "data_pm2", 524288L,   "cc8a6628a324ac57e4773b92614bf64eff9fef5109a4a038e3a63872955c3256" },
        { "GQA09_JAA_main.exe", "game_pm2", 1249280L,  "be9bb52397abf441b8abbe76183d50c4baf2a9d7ba2940b82da81acef52a362e" },
        { "m48t58.bin",         "data_pm2", 8192L,     null },
    };
    private boolean mPm2;   /* this start runs Punch Mania 2 */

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

    /* The player's files from import/ (see the top). Returns how many of the
     * game's files are still missing; writes its part of STATUS.txt. */
    private int importPlayerFiles(String d, File imp, Object[][] files, StringBuilder st) {
        int missing = 0;
        for (Object[] pf : files) {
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
        return missing;
    }

    private void importAll(String d) {
        File imp = getExternalFilesDir("import");
        if (imp == null) { Log.e(TAG, "no import folder (shared storage not mounted?)"); return; }
        File imp2 = new File(imp, "pm2");
        imp2.mkdirs();
        StringBuilder st = new StringBuilder();
        st.append("Fighting Mania VR - game files\n\n");
        st.append("FIGHTING MANIA: put the eight files that FightingManiaVR-setup made in this folder, then start the game.\n\n");
        int m1 = importPlayerFiles(d, imp, PLAYER_FILES_FM, st);
        st.append(m1 == 0 ? "All Fighting Mania files are in place.\n" : m1 + " Fighting Mania file(s) still missing: it cannot start.\n");
        st.append("\nPUNCH MANIA 2 (optional): put the nine files that FightingManiaVR-setup --game pm2 made in the pm2 folder here.\n\n");
        int m2 = importPlayerFiles(d, imp2, PLAYER_FILES_PM2, st);
        st.append(m2 == 0 ? "All Punch Mania 2 files are in place.\n" : m2 + " Punch Mania 2 file(s) still missing: it cannot start.\n");
        try { FileWriter w = new FileWriter(new File(imp, "STATUS.txt")); w.write(st.toString()); w.close(); } catch (Exception e) { }
        if (m1 > 0) Log.w(TAG, m1 + " Fighting Mania file(s) missing; see " + imp + "/STATUS.txt");
        mPm2Ready = m2 == 0;
    }
    private boolean mPm2Ready;

    /* Which game this start runs: user/game_choice.txt, if that game can start. */
    private boolean choosePm2(String d) {
        String c = "fm";
        try {
            java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(d + "/user/game_choice.txt"));
            String s = r.readLine();
            r.close();
            if (s != null) c = s.trim();
        } catch (Exception e) { }
        if (!c.equals("pm2")) return false;
        boolean lib = new File(getApplicationInfo().nativeLibraryDir, "libmain_pm2.so").exists();
        if (!lib) { Log.w(TAG, "Punch Mania 2 chosen but this APK has no libmain_pm2.so: starting Fighting Mania"); return false; }
        if (!mPm2Ready) { Log.w(TAG, "Punch Mania 2 chosen but its files are missing (import/STATUS.txt): starting Fighting Mania"); return false; }
        return true;
    }

    /* The pause menu's GAME switch (fm_vr.c game_switch, from a native thread):
     * the choice is already written; start RestartActivity, which waits for
     * this process to end (the game quits right after this call) and then
     * starts the game again. */
    public void switchGame() {
        Log.i(TAG, "switch: restarting into the other game");
        Intent i = new Intent(this, RestartActivity.class);
        i.putExtra("pid", android.os.Process.myPid());
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
        startActivity(i);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        String d = base();
        for (String sub : new String[] { "data", "game", "data_pm2", "game_pm2", "psxrecomp/bios", "user", "logs", "assets" })
            new File(d + "/" + sub).mkdirs();
        unpackBundle(d);
        importAll(d);
        mPm2 = choosePm2(d);
        Log.i(TAG, "starting " + (mPm2 ? "Punch Mania 2" : "Fighting Mania"));
        {   /* keep the last run's console (a switch starts a new one) */
            File last = new File(d + "/logs/console_last.txt");
            if (last.exists()) { File prev = new File(d + "/logs/console_prev.txt"); prev.delete(); last.renameTo(prev); }
        }
        try {
            Os.setenv("FM573_DATA", d + (mPm2 ? "/data_pm2" : "/data"), true);
            Os.setenv("FM573_SWITCH_FILE", d + "/user/game_choice.txt", true);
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
        return new String[] { mPm2 ? "main_pm2" : "main" };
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
            "--bios", d + (mPm2 ? "/data_pm2/700b01.22g" : "/data/700b01.22g"),
            "--game", d + (mPm2 ? "/game_pm2/game.toml" : "/game/game.toml"),
            "--renderer", renderer(),
            "--no-launcher"
        };
    }
}
