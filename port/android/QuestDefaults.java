/* QuestDefaults - on a Quest 2 the first start of v0.42 or later sets the pause menu's GRAPHICS preset LOWEST, once
 * (owner 2026-12-31). No Android classes here, so the logic can be tested on a PC. */
package com.corriedivitt.fightingmaniavr;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

final class QuestDefaults {
    /* The marker line; fm_vr.c reads it and writes it back on every save, so LOWEST is set only once. */
    static final String MARK = "gfx_default";
    /* Preset LOWEST as fm_vr.c's k_preset has it, in vr_settings.txt's names. window_px and game_res are read by the
     * activity, so this has to run before them. */
    private static final String[][] LOWEST = {
        { "render_scale", "80" }, { "scale_floor", "50" }, { "pad_detail", "1" }, { "lighting", "1" },
        { "speed_fixes", "1" }, { "window_px", "960" }, { "game_res", "240" }, { "crt", "0" }, { "glow", "0" },
        { "xlight_marquee", "0" }, { "xlight_topper", "0" }, { "xlight_buttons", "0" }, { "xlight_hand", "0" }, { "xlight_tv", "0" } };

    static boolean isQuest2(String model, String device, String test) {
        if (test != null && !test.trim().isEmpty()) { model = device = test.trim(); }
        return "Quest 2".equalsIgnoreCase(model) || "hollywood".equalsIgnoreCase(device);
    }

    private static boolean ours(String name) {
        for (String[] kv : LOWEST) if (kv[0].equals(name)) return true;
        return false;
    }

    /* settings = user/vr_settings.txt. test = FM573_TEST_MODEL or null. Returns the one line for the log. */
    static String apply(File settings, String model, String device, String test) {
        String who = "headset " + model + " (" + device + ")" + (test != null && !test.trim().isEmpty() ? ", FM573_TEST_MODEL=" + test.trim() : "") + ": ";
        if (!isQuest2(model, device, test)) return who + "not a Quest 2, graphics settings untouched";
        StringBuilder kept = new StringBuilder();
        try {
            if (settings.exists()) {
                BufferedReader r = new BufferedReader(new InputStreamReader(new FileInputStream(settings), StandardCharsets.ISO_8859_1));
                try {
                    String line;
                    while ((line = r.readLine()) != null) {
                        String[] t = line.trim().split("\\s+");
                        boolean changed = false;
                        StringBuilder rest = new StringBuilder();
                        for (int i = 0; i < t.length; i += 2) {   /* "name value" pairs, as fm_vr.c reads them */
                            if (t[i].equals(MARK)) return who + "Quest 2, LOWEST was set on an earlier start, the player's settings stay";
                            if (ours(t[i])) { changed = true; continue; }
                            if (rest.length() > 0) rest.append(' ');
                            rest.append(t[i]);
                            if (i + 1 < t.length) rest.append(' ').append(t[i + 1]);
                        }
                        if (!changed) kept.append(line).append('\n');
                        else if (rest.length() > 0) kept.append(rest).append('\n');
                    }
                } finally { r.close(); }
            }
            /* Ours first: a line fm_vr.c cannot read ends its reading of the file. */
            StringBuilder out = new StringBuilder(MARK + " 1\n");
            for (String[] kv : LOWEST) out.append(kv[0]).append(' ').append(kv[1]).append('\n');
            out.append(kept);
            File dir = settings.getParentFile(), tmp = new File(dir, settings.getName() + ".tmp");
            if (dir != null) dir.mkdirs();
            Writer w = new OutputStreamWriter(new FileOutputStream(tmp), StandardCharsets.ISO_8859_1);
            try { w.write(out.toString()); } finally { w.close(); }
            Files.move(tmp.toPath(), settings.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
        } catch (Exception e) {
            return who + "Quest 2, but vr_settings.txt could not be read or written, left as it is (" + e.getClass().getSimpleName() + ")";
        }
        return who + "Quest 2, first start: graphics preset LOWEST applied";
    }
}
