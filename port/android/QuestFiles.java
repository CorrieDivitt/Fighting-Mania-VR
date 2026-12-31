/* QuestFiles - what goes from the app's private storage to the import folder, the one a player (and adb) can reach on a
 * release build. No Android classes here, so it can be tested on a PC. */
package com.corriedivitt.fightingmaniavr;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.nio.file.attribute.PosixFilePermission;
import java.util.ArrayList;
import java.util.Collections;

final class QuestFiles {
    static final long LOG_BUDGET = 20L * 1024 * 1024;

    /* A new file written from Java is readable by adb and USB (0660); a copy that keeps the source's mode, or a
     * file native code made under the app's umask, is 0600 and is not. */
    private static boolean writeNew(File from, File to) {
        File part = new File(to.getPath() + ".part");
        try {
            InputStream in = new FileInputStream(from);
            try {
                part.delete();
                OutputStream o = new FileOutputStream(part);
                try {
                    byte[] buf = new byte[1 << 16];
                    int got;
                    while ((got = in.read(buf)) > 0) o.write(buf, 0, got);
                } finally { o.close(); }
            } finally { in.close(); }
            Files.move(part.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE);
            return true;
        } catch (Exception e) { }
        part.delete();
        return false;
    }

    private static boolean groupReadable(File f) {
        try { return Files.getPosixFilePermissions(f.toPath()).contains(PosixFilePermission.GROUP_READ); }
        catch (Exception e) { return false; }   /* cannot tell: write it again */
    }

    /* v0.41 wrote its speed reports to the private files/import by mistake: move those two to the real folder, once
     * (the source is gone afterwards); nothing else there is touched. Then any speed report in the real folder that
     * only the app can read is written again. */
    static String recoverReports(File privImport, File imp) {
        String[][] names = { { "SPEED_REPORT.txt", "SPEED_REPORT_OLD.txt" },
                             { "SPEED_REPORT_PREVIOUS.txt", "SPEED_REPORT_OLD_PREVIOUS.txt" } };
        StringBuilder moved = new StringBuilder(), again = new StringBuilder();
        for (String[] n : names) {
            File from = new File(privImport, n[0]), to = new File(imp, n[1]);
            if (from.isFile() && !to.exists() && writeNew(from, to) && from.delete()) moved.append(' ').append(n[1]);
        }
        for (String[] n : names)
            for (String name : n) {
                File f = new File(imp, name);
                if (f.isFile() && !groupReadable(f) && writeNew(f, f)) again.append(' ').append(name);
            }
        if (moved.length() == 0 && again.length() == 0) return null;
        return "speed reports:" + (moved.length() > 0 ? " moved from v0.41's folder:" + moved : "")
                + (again.length() > 0 ? " rewritten to be readable:" + again : "");
    }

    /* import/SEND_LOGS.txt asks for the logs: the console files and the newest 4 play logs are copied to import/logs,
     * 20 MB at most (a file over what is left gives its end), then the marker is deleted. */
    static String sendLogs(File logs, File imp) {
        File marker = new File(imp, "SEND_LOGS.txt");
        if (!marker.isFile()) return null;
        File out = new File(imp, "logs");
        out.mkdirs();
        File[] old = out.listFiles();   /* our own copies from an earlier request */
        if (old != null) for (File f : old) if (isLog(f.getName())) f.delete();
        ArrayList<File> take = new ArrayList<File>();
        for (String n : new String[] { "console_last.txt", "console_prev.txt" }) {
            File f = new File(logs, n);
            if (f.isFile()) take.add(f);
        }
        File[] all = logs.listFiles();
        if (all != null) {
            ArrayList<String> play = new ArrayList<String>();
            for (File f : all) if (f.isFile() && f.getName().startsWith("play_") && f.getName().endsWith(".txt")) play.add(f.getName());
            Collections.sort(play, Collections.<String>reverseOrder());   /* play_YYYYMMDD_HHMMSS: newest first */
            for (int i = 0; i < play.size() && i < 4; i++) take.add(new File(logs, play.get(i)));
        }
        long left = LOG_BUDGET;
        int n = 0, failed = 0;
        for (File f : take) {
            if (left <= 0) break;
            try {
                RandomAccessFile in = new RandomAccessFile(f, "r");
                try {
                    long len = in.length(), want = Math.min(len, left);
                    in.seek(len - want);
                    OutputStream o = new FileOutputStream(new File(out, f.getName()));
                    try {
                        byte[] buf = new byte[1 << 16];
                        for (long to = want; to > 0; ) {
                            int got = in.read(buf, 0, (int) Math.min(buf.length, to));
                            if (got <= 0) break;
                            o.write(buf, 0, got);
                            to -= got;
                        }
                    } finally { o.close(); }
                    left -= want;
                    n++;
                } finally { in.close(); }
            } catch (Exception e) { failed++; }
        }
        boolean gone = marker.delete();
        return "SEND_LOGS.txt: " + n + " log files (" + (LOG_BUDGET - left) + " bytes) copied to the import folder's logs/"
                + (failed > 0 ? ", " + failed + " failed" : "") + (gone ? "" : ", marker NOT deleted");
    }

    /* A one-run switch: a file of this name in the import folder asks, and is gone at once, so it asks only once. */
    static boolean takeMarker(File imp, String name) {
        if (imp == null) return false;
        File m = new File(imp, name);
        return m.isFile() && m.delete();
    }

    private static boolean isLog(String n) {
        return n.endsWith(".txt") && (n.startsWith("play_") || n.startsWith("console_"));
    }
}
