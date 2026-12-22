/* MameFolderActivity - the folder window (v0.37, 2026-12-21).
 *
 * The player keeps their MAME files (fghtmn.zip, sys573.zip, 918xxb02.chd; for Punch Mania 2 pnchmn2.zip, sys573.zip,
 * a09jaa02.chd) in any folder and points the app at it with Android's own folder picker (ACTION_OPEN_DOCUMENT_TREE).
 * A plain 2D activity in a process of its own (":files", AndroidManifest.xml; no SDL, no OpenXR; <layout> gives the
 * panel 1024x640dp). Proven on a Quest 3 (spike v0.35): the picker returns its result to this activity at once, the
 * permission can be kept (takePersistableUriPermission) and a listing of the tree takes about 200 ms.
 *
 * What it does after a pick (or at once in mode "setup", with the saved folder): lists the tree (3 folders deep),
 * finds the five files (any case), and for each game whose set is complete copies its files to cache/mame/ (the setup
 * core wants real paths, and a CHD must end in .chd), runs the same setup as the PC (FightingManiaActivity.runSetup:
 * libfmsetup.so, the exe moved into files/game[_pm2]) and deletes the copies. The result of each game goes to
 * files/user/setup_<game>.txt (STATUS.txt shows it). The chosen folder (tree URI) is kept in files/user/mame_folder.txt;
 * a new pick releases the earlier permission.
 *
 * Intent extra "mode": "pick" = open the picker at once; "setup" = use the saved folder, no picker (if the saved
 * permission is gone: the picker); none = the buttons. This activity never starts the game by itself: only the
 * two start buttons do ("Start Fighting Mania" / "Start Punch Mania 2": each writes the game choice, user/game_choice.txt, the
 * same file the pause menu's GAME switch writes, then starts FightingManiaActivity, new task; this process then ends). Everything is logged under the
 * tag FMFolder with ms stamps, every button press too. */
package com.corriedivitt.fightingmaniavr;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.net.Uri;
import android.os.Bundle;
import android.os.Process;
import android.os.SystemClock;
import android.provider.DocumentsContract;
import android.util.Log;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.io.File;
import java.io.FileOutputStream;
import java.io.FileWriter;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

public class MameFolderActivity extends Activity {
    private static final String TAG = "FMFolder";
    private static final int REQ = 573;
    private static final String[] WANT = { "fghtmn.zip", "sys573.zip", "918xxb02.chd", "pnchmn2.zip", "a09jaa02.chd" };
    private static final String[][] SET = {
        { "fghtmn.zip", "sys573.zip", "918xxb02.chd" },     /* Fighting Mania */
        { "pnchmn2.zip", "sys573.zip", "a09jaa02.chd" },    /* Punch Mania 2 */
    };
    private static final String[] NAME = { "Fighting Mania", "Punch Mania 2" };

    private final long t0 = SystemClock.elapsedRealtime();
    private long tPicker = 0;
    private String files;                 /* getFilesDir() */
    private TextView title, statusLine, detail;
    private ScrollView scroll;
    private Button btnChoose, btnStart0, btnStart1, btnClose;
    private final StringBuilder text = new StringBuilder();
    private volatile boolean busy;

    private long now() { return SystemClock.elapsedRealtime() - t0; }
    private void log(String s) { Log.i(TAG, "[+" + now() + " ms] " + s); }
    private void ui(Runnable r) { runOnUiThread(r); }

    /* a line in the detail log */
    private void detailLine(final String s) {
        ui(new Runnable() { public void run() {
            text.append(s).append('\n');
            if (text.length() > 60000) text.delete(0, text.length() - 50000);
            detail.setText(text.toString());
            scroll.post(new Runnable() { public void run() { scroll.fullScroll(View.FOCUS_DOWN); } });
        } });
    }
    private void status(final String s) {
        ui(new Runnable() { public void run() { statusLine.setText(s); } });
    }
    private void both(String s) { log(s); detailLine(s); }

    private int dp(int n) { return (int) (n * getResources().getDisplayMetrics().density + 0.5f); }

    private Button button(String label) {
        Button b = new Button(this);
        b.setText(label);
        b.setTextSize(24);
        b.setAllCaps(false);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, dp(64), 1f);
        lp.setMargins(dp(6), dp(6), dp(6), dp(6));
        b.setLayoutParams(lp);
        return b;
    }

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        files = getFilesDir().getAbsolutePath();
        String mode = getIntent().getStringExtra("mode");
        log("MameFolderActivity created (pid " + Process.myPid() + ", mode=" + (mode == null ? "buttons" : mode) + ", version 0.39)");
        log("task id " + getTaskId() + ", isTaskRoot=" + isTaskRoot());
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.rgb(16, 16, 24));
        root.setPadding(dp(24), dp(16), dp(24), dp(16));
        title = new TextView(this);
        title.setText("Fighting Mania VR: MAME files");
        title.setTextSize(30);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setTextColor(Color.WHITE);
        root.addView(title);
        statusLine = new TextView(this);
        statusLine.setTextSize(24);
        statusLine.setTextColor(Color.rgb(255, 214, 90));
        statusLine.setPadding(0, dp(8), 0, dp(8));
        statusLine.setMinHeight(dp(110));
        root.addView(statusLine);
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        btnChoose = button("Choose MAME folder");
        btnClose = button("Close");
        row.addView(btnChoose);
        row.addView(btnClose);
        root.addView(row);
        LinearLayout row2 = new LinearLayout(this);
        row2.setOrientation(LinearLayout.HORIZONTAL);
        btnStart0 = button("Start Fighting Mania");
        btnStart1 = button("Start Punch Mania 2");
        row2.addView(btnStart0);
        row2.addView(btnStart1);
        root.addView(row2);
        detail = new TextView(this);
        detail.setTextSize(15);
        detail.setTypeface(Typeface.MONOSPACE);
        detail.setTextColor(Color.rgb(200, 210, 220));
        scroll = new ScrollView(this);
        scroll.addView(detail);
        root.addView(scroll, new LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f));
        setContentView(root);

        btnChoose.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            log("button: Choose MAME folder"); if (!busy) openPicker(); } });
        btnStart0.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            log("button: Start Fighting Mania"); startGame(0); } });
        btnStart1.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            log("button: Start Punch Mania 2"); startGame(1); } });
        btnClose.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            log("button: Close"); closeWindow(); } });

        refreshStart();
        if (b != null) return;   /* re-created: no automatic action again */
        if ("pick".equals(mode)) {
            status("Choose the folder with your MAME files.");
            openPicker();
        } else if ("setup".equals(mode)) {
            final Uri saved = savedTree();
            if (saved != null && hasPermission(saved)) {
                log("mode setup: using the saved folder " + saved);
                startSetup(saved);
            } else {
                both("mode setup: no saved folder or its permission is gone: opening the picker");
                status("Choose the folder with your MAME files.");
                openPicker();
            }
        } else {
            status(readyText(""));
        }
    }

    private boolean startable(int g) { return FightingManiaActivity.filesInPlace(files, g); }
    private boolean startable() { return startable(0) || startable(1); }

    /* the status text from what is in place now: which games are ready, and for a game not set up its missing files */
    private String readyText(String prefix) {
        StringBuilder b = new StringBuilder(prefix);
        boolean r0 = startable(0), r1 = startable(1);
        if (r0 || r1) {
            b.append("Ready: press a start button (");
            if (r0) b.append(NAME[0]);
            if (r0 && r1) b.append(" and ");
            if (r1) b.append(NAME[1]);
            b.append(" ").append(r0 && r1 ? "are" : "is").append(" ready).");
        } else b.append("Choose the folder with your MAME files.");
        for (int g = 0; g < 2; g++) if (!startable(g)) {
            StringBuilder m = new StringBuilder();
            for (String n : SET[g]) m.append(m.length() > 0 ? ", " : "").append(n);
            b.append("\n").append(NAME[g]).append(" is not set up (needs ").append(m).append(").");
        }
        return b.toString();
    }

    private void refreshStart() {
        final boolean ok0 = startable(0), ok1 = startable(1);
        ui(new Runnable() { public void run() { btnStart0.setEnabled(ok0 && !busy); btnStart1.setEnabled(ok1 && !busy); btnChoose.setEnabled(!busy); } });
    }

    private void setBusy(boolean v) { busy = v; refreshStart(); }

    /* ---- the saved folder ---- */

    private File savedFile() { return new File(files + "/user/mame_folder.txt"); }

    private Uri savedTree() {
        try {
            java.io.BufferedReader r = new java.io.BufferedReader(new java.io.FileReader(savedFile()));
            String s = r.readLine();
            r.close();
            return s == null || s.trim().isEmpty() ? null : Uri.parse(s.trim());
        } catch (Exception e) { return null; }
    }

    private boolean hasPermission(Uri tree) {
        try {
            for (android.content.UriPermission p : getContentResolver().getPersistedUriPermissions())
                if (p.getUri().equals(tree) && p.isReadPermission()) return true;
        } catch (Throwable t) { log("getPersistedUriPermissions failed: " + t); }
        return false;
    }

    /* ---- the picker ---- */

    private void openPicker() {
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        i.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            i.putExtra(DocumentsContract.EXTRA_INITIAL_URI,
                DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:MAME"));
        } catch (Throwable t) { log("initial uri failed: " + t); }
        tPicker = SystemClock.elapsedRealtime();
        log("picker opened");
        detailLine("Choose the folder with your MAME files, then tap 'Use this folder' and 'Allow'.");
        try { startActivityForResult(i, REQ); }
        catch (Throwable t) { both("the folder picker could not start: " + t); status("The folder picker could not start."); }
    }

    @Override
    protected void onActivityResult(int req, int res, final Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ) return;
        long after = SystemClock.elapsedRealtime() - tPicker;
        if (res != RESULT_OK || data == null || data.getData() == null) {
            both("picker cancelled after " + after + " ms (resultCode " + res + ")");
            status(readyText("No folder chosen. "));
            refreshStart();
            return;
        }
        final Uri tree = data.getData();
        both("picked " + tree + " after " + after + " ms");
        ContentResolver cr = getContentResolver();
        try {   /* only one folder at a time is kept */
            for (android.content.UriPermission p : cr.getPersistedUriPermissions()) {
                if (p.getUri().equals(tree)) continue;
                int fl = (p.isReadPermission() ? Intent.FLAG_GRANT_READ_URI_PERMISSION : 0) | (p.isWritePermission() ? Intent.FLAG_GRANT_WRITE_URI_PERMISSION : 0);
                cr.releasePersistableUriPermission(p.getUri(), fl);
                log("released the earlier permission " + p.getUri());
            }
        } catch (Throwable t) { log("releasing earlier permissions failed: " + t); }
        try { cr.takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION); log("persistable permission taken"); }
        catch (Throwable t) { both("takePersistableUriPermission failed (the folder is used this time only): " + t); }
        try {
            new File(files + "/user").mkdirs();
            FileWriter w = new FileWriter(savedFile());
            w.write(tree.toString() + "\n");
            w.close();
            log("saved the folder in user/mame_folder.txt");
        } catch (Exception e) { both("could not save the folder: " + e); }
        startSetup(tree);
    }

    /* ---- list, copy, set up ---- */

    private static class Doc { String id; long size; }

    private void walk(Uri tree, String parentId, String path, int depth, Map<String, Doc> found, int[] count) {
        if (found.size() == WANT.length || count[0] > 20000) return;
        Uri kids = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentId);
        Cursor c = null;
        List<String[]> dirs = new ArrayList<String[]>();
        try {
            c = getContentResolver().query(kids, new String[] { DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE,
                DocumentsContract.Document.COLUMN_SIZE }, null, null, null);
            while (c != null && c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                long size = c.isNull(3) ? -1 : c.getLong(3);
                boolean dir = DocumentsContract.Document.MIME_TYPE_DIR.equals(mime);
                count[0]++;
                if (count[0] <= 100) log("  " + path + name + (dir ? "/" : "") + "  " + size);
                if (dir) dirs.add(new String[] { id, name });
                else for (String w : WANT) if (w.equalsIgnoreCase(name) && !found.containsKey(w)) { Doc d = new Doc(); d.id = id; d.size = size; found.put(w, d); }
            }
        } catch (Throwable t) { log("list failed at " + path + ": " + t);
        } finally { if (c != null) c.close(); }
        if (depth < 3) for (String[] d : dirs) walk(tree, d[0], path + d[1] + "/", depth + 1, found, count);
    }

    private static void deleteTree(File f) {
        File[] k = f.listFiles();
        if (k != null) for (File x : k) deleteTree(x);
        f.delete();
    }

    private void startSetup(final Uri tree) {
        if (busy) return;
        setBusy(true);
        status("Looking in your folder...");
        new Thread(new Runnable() { public void run() {
            try { setupFrom(tree); }
            catch (Throwable t) { both("setup crashed: " + t); status("Something went wrong: " + t); }
            finally { setBusy(false); }
        } }, "fmfolder-setup").start();
    }

    private void setupFrom(Uri tree) {
        long ts = SystemClock.elapsedRealtime();
        String rootId = DocumentsContract.getTreeDocumentId(tree);
        Map<String, Doc> found = new LinkedHashMap<String, Doc>();
        int[] count = new int[1];
        log("listing tree (root id " + rootId + ")");
        walk(tree, rootId, "", 0, found, count);
        both("Looked at " + count[0] + " entries in " + (SystemClock.elapsedRealtime() - ts) + " ms.");
        if (count[0] == 0) {
            status("The folder could not be read (moved or deleted?). Choose the MAME folder again.");
            return;
        }
        for (String w : WANT) {
            Doc d = found.get(w);
            both(String.format("  %-14s %s", w, d != null ? "found (" + d.size + " bytes)" : "not found"));
        }
        File cache = new File(getCacheDir(), "mame");
        StringBuilder summary = new StringBuilder();
        for (int g = 0; g < 2; g++) {
            String line = NAME[g] + ": ";
            List<String> missing = new ArrayList<String>();
            for (String n : SET[g]) if (!found.containsKey(n)) missing.add(n);
            if (!missing.isEmpty()) {
                StringBuilder m = new StringBuilder();
                for (String n : missing) m.append(m.length() > 0 ? ", " : "").append(n);
                line += "missing: " + m;
                both(line);
                if (!FightingManiaActivity.filesInPlace(files, g))
                    FightingManiaActivity.saveSetupText(files, g, "Folder window: no setup run, missing: " + m + "\n");
                summary.append(line).append('\n');
                status(summary.toString());
                continue;
            }
            deleteTree(cache);
            cache.mkdirs();
            try {
                long total = 0;
                for (String n : SET[g]) total += Math.max(0, found.get(n).size);
                long done = 0, tc = SystemClock.elapsedRealtime();
                boolean copied = true;
                for (String n : SET[g]) {
                    Doc d = found.get(n);
                    long tf = SystemClock.elapsedRealtime(), got = 0, lastUi = 0;
                    InputStream in = null;
                    OutputStream os = null;
                    try {
                        in = getContentResolver().openInputStream(DocumentsContract.buildDocumentUriUsingTree(tree, d.id));
                        os = new FileOutputStream(new File(cache, n));
                        byte[] buf = new byte[1 << 20];
                        int r;
                        while ((r = in.read(buf)) > 0) {
                            os.write(buf, 0, r);
                            got += r;
                            long t = SystemClock.elapsedRealtime();
                            if (t - lastUi > 300) {
                                lastUi = t;
                                double mb = (done + got) / 1048576.0, s = (t - tc) / 1000.0;
                                status(summary + NAME[g] + ": copying " + n + "\n" + String.format("%.0f of %.0f MB, %.0f MB/s", mb, total / 1048576.0, s > 0 ? mb / s : 0));
                            }
                        }
                    } catch (Throwable t) {
                        copied = false;
                        both("could not copy " + n + ": " + t);
                    } finally {
                        try { if (os != null) os.close(); } catch (Throwable t) { }
                        try { if (in != null) in.close(); } catch (Throwable t) { }
                    }
                    if (!copied) break;
                    long ms = SystemClock.elapsedRealtime() - tf;
                    done += got;
                    log("copied " + n + " " + got + " bytes in " + ms + " ms (" + (ms > 0 ? String.format("%.1f", got / 1048.576 / ms) : "?") + " MB/s)");
                }
                if (!copied) {
                    line += "could not read your files (see the log below)";
                    FightingManiaActivity.saveSetupText(files, g, "Folder window: could not copy the MAME files from the folder.\n");
                } else {
                    long ms = SystemClock.elapsedRealtime() - tc;
                    detailLine(String.format("  copied %.0f MB in %.1f s (%.0f MB/s)", done / 1048576.0, ms / 1000.0, ms > 0 ? done / 1048.576 / ms : 0));
                    status(summary + NAME[g] + ": setting up...");
                    FightingManiaActivity.SetupResult r = FightingManiaActivity.runSetup(files, g, cache);
                    log(NAME[g] + ": setup rc=" + r.rc + " in " + r.ms + " ms");
                    if (r.rc == 0) line += "set up (" + String.format("%.1f", r.ms / 1000.0) + " s)";
                    else { line += "setup problem:"; }
                    detailLine(r.text);
                    if (r.rc != 0) line += "\n" + firstLines(r.text, 3);
                }
            } finally {
                deleteTree(cache);   /* the copies go, also after a failure */
                log("cache copies deleted");
            }
            both(line);
            summary.append(line).append('\n');
            status(summary.toString());
        }
        refreshStart();
        both(readyText(""));
        status(summary + readyText(""));
    }

    private static String firstLines(String s, int n) {
        StringBuilder b = new StringBuilder();
        String[] l = s.split("\n");
        int k = 0;
        for (int i = 1; i < l.length && k < n; i++) if (!l[i].trim().isEmpty()) { b.append(k > 0 ? "\n" : "").append(l[i]); k++; }
        return b.toString();
    }

    /* ---- the buttons ---- */

    private void endProcessSoon() {
        new Thread(new Runnable() { public void run() {
            try { Thread.sleep(600); } catch (InterruptedException e) { }
            Process.killProcess(Process.myPid());
        } }, "fmfolder-exit").start();
    }

    /* The game choice: user/game_choice.txt holds "fm" or "pm2", the file the pause menu's GAME switch writes
     * (fm_vr.c game_switch) and FightingManiaActivity.choosePm2 reads. */
    private boolean writeChoice(int g) {
        String id = g == 0 ? "fm" : "pm2";
        try {
            new File(files + "/user").mkdirs();
            FileWriter w = new FileWriter(files + "/user/game_choice.txt");
            w.write(id + "\n");
            w.close();
            log("game choice written: " + id + " (user/game_choice.txt)");
            return true;
        } catch (Exception e) { both("could not write the game choice: " + e); return false; }
    }

    private void startGame(int g) {
        if (busy) { log("Start ignored: setup is running"); return; }
        if (!startable(g)) { log("Start ignored: " + NAME[g] + " is not set up"); return; }
        if (!writeChoice(g)) { status("Could not save the game choice."); return; }
        Intent i = new Intent(this, FightingManiaActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(i);
        log("the game was started (" + NAME[g] + "); this window ends");
        finish();
        endProcessSoon();
    }

    private void closeWindow() {
        if (busy) { log("Close ignored: the setup is running"); return; }
        finish();
        endProcessSoon();
    }

    @Override protected void onResume() { super.onResume(); log("onResume"); }
    @Override protected void onPause() { super.onPause(); log("onPause"); }
    @Override protected void onStop() { super.onStop(); log("onStop"); }
    @Override protected void onDestroy() { super.onDestroy(); log("onDestroy"); }
    @Override public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); log("onWindowFocusChanged hasFocus=" + f); }
}
