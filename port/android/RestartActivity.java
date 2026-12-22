/* RestartActivity - the game switch on the Quest (2026-11-24).
 *
 * Fighting Mania and Punch Mania 2 are two native libraries (libmain.so and
 * libmain_pm2.so) that cannot share a process: both recompiled programs are
 * static code for the same addresses. GAME > PLAY <the other game> in the
 * pause menu writes the choice (files/user/game_choice.txt), asks the game's
 * activity to start this one (FightingManiaActivity.switchGame), and quits.
 * This activity has no window and runs in a process of its own (":restart",
 * AndroidManifest.xml). It waits until the game's process has ended (up to
 * 4 s, then ends it), starts the game's activity again in a new task (which
 * reads the choice and loads the other library), and ends its own process. */
package com.corriedivitt.fightingmaniavr;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;
import java.io.File;

public class RestartActivity extends Activity {
    private static final String TAG = "FightingManiaVR";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        int pid = getIntent().getIntExtra("pid", -1);
        long t0 = System.currentTimeMillis();
        if (pid > 0) {
            while (new File("/proc/" + pid).exists() && System.currentTimeMillis() - t0 < 4000) {
                try { Thread.sleep(50); } catch (InterruptedException e) { break; }
            }
            if (new File("/proc/" + pid).exists()) {
                Log.w(TAG, "switch: the game's process " + pid + " is still running after 4 s; ending it");
                Process.killProcess(pid);
                try { Thread.sleep(300); } catch (InterruptedException e) { }
            }
        }
        /* target "folder" (pause menu, CHOOSE MAME FOLDER): the folder window instead of the game */
        boolean folder = "folder".equals(getIntent().getStringExtra("target"));
        Log.i(TAG, "switch: game process ended after " + (System.currentTimeMillis() - t0) + " ms; starting " + (folder ? "the folder window" : "the game again"));
        Intent i = new Intent(this, folder ? MameFolderActivity.class : FightingManiaActivity.class);
        i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        startActivity(i);
        finish();
        Runtime.getRuntime().exit(0);
    }
}
