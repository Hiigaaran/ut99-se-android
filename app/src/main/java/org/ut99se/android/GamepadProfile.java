package org.ut99se.android;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Modern gamepad bindings in the game's User.ini ([Engine.Input]), for UT and Unreal alike.
 *
 * The engine turns gamepad buttons into the joystick keys Joy1..Joy16 and the left stick into the
 * JoyX/JoyY axes (sdl3_display_window.cpp), so what they do is up to User.ini, like any key.
 * This writes the layout below, but only over a binding that still has the game's stock value
 * (or is empty): a binding the player changed stays as it is. The file as it was is kept as
 * User.ini.antes-del-gamepad.
 *
 * SurrealEngine reads SE-User.ini instead of User.ini once it exists (PackageManager), so both
 * files get the profile.
 *
 *   RT Joy1 Fire           A  Joy2 Jump            LT Joy3 AltFire        B  Joy4 Duck
 *   RB Joy5 NextWeapon     LB Joy6 PrevWeapon      X  Joy7 InventoryActivate
 *   Y  Joy8 Talk           Select Joy9 ShowScores  D-pad Joy11/12/13 inventory (stock)
 *   left stick JoyX/JoyY = Axis aStrafe / aBaseY (stock); right stick = mouse look; Start = Escape
 */
final class GamepadProfile {

    /** Binding to write, and the stock values (UT 400-469, Unreal 224-227) it may replace. */
    private static final String[][] PROFILE = {
            { "Joy1", "Fire", "fire" },
            { "Joy2", "Jump", "jump" },
            { "Joy3", "AltFire", "altfire" },
            { "Joy4", "Duck", "duck" },
            { "Joy5", "NextWeapon", "nextweapon" },
            { "Joy6", "PrevWeapon", "switchweapon 2" },
            { "Joy7", "InventoryActivate", "switchweapon 3" },
            { "Joy8", "Talk", "switchweapon 4" },
            { "Joy9", "ShowScores", "switchweapon 9" },
            { "Joy11", "InventoryPrevious", "inventoryprevious" },
            { "Joy12", "InventoryActivate", "inventoryactivate" },
            { "Joy13", "InventoryNext", "inventorynext" },
            { "JoyX", "Axis aStrafe Speed=2", "axis astrafe speed=2" },
            { "JoyY", "Axis aBaseY Speed=2", "axis abasey speed=2" },
    };

    private GamepadProfile() {}

    /**
     * Applies the profile to root/System/SE-User.ini and User.ini. Returns the number of bindings
     * written, or -1 if there is neither file yet (the engine makes one on the first start: try
     * again next time).
     */
    static int apply(File gameRoot) throws IOException {
        File system = new File(gameRoot, "System");
        int total = -1;
        for (String name : new String[] { "SE-User.ini", "User.ini" }) {
            File ini = new File(system, name);
            if (!ini.isFile()) continue;
            total = Math.max(total, 0) + applyTo(ini);
        }
        return total;
    }

    private static int applyTo(File ini) throws IOException {
        // ISO-8859-1 keeps every byte as it is (UE1 ini files are ANSI)
        String text = new String(Files.readAllBytes(ini.toPath()), StandardCharsets.ISO_8859_1);
        String nl = text.contains("\r\n") ? "\r\n" : "\n";
        String[] lines = text.split("\r?\n", -1);

        Map<String, String[]> wanted = new HashMap<>();
        for (String[] entry : PROFILE) wanted.put(entry[0].toLowerCase(Locale.ROOT), entry);

        StringBuilder out = new StringBuilder(text.length() + 256);
        boolean inInput = false;
        int changed = 0;
        Map<String, Boolean> seen = new HashMap<>();
        for (int i = 0; i < lines.length; i++) {
            String line = lines[i];
            String trimmed = line.trim();
            if (trimmed.startsWith("[")) {
                if (inInput) changed += appendMissing(out, wanted, seen, nl);
                inInput = trimmed.equalsIgnoreCase("[Engine.Input]");
            } else if (inInput) {
                int eq = line.indexOf('=');
                if (eq > 0) {
                    String key = line.substring(0, eq).trim().toLowerCase(Locale.ROOT);
                    String[] entry = wanted.get(key);
                    if (entry != null) {
                        seen.put(key, true);
                        String value = normalize(line.substring(eq + 1));
                        if (!value.equals(normalize(entry[1])) && (value.isEmpty() || value.equals(entry[2]))) {
                            line = entry[0] + "=" + entry[1];
                            changed++;
                        }
                    }
                }
            }
            out.append(line);
            if (i < lines.length - 1) out.append(nl);
        }
        if (inInput) changed += appendMissing(out, wanted, seen, nl);

        if (changed > 0) {
            // A copy of the file as it was, once, to undo this by hand
            File backup = new File(ini.getPath() + ".antes-del-gamepad");
            if (!backup.exists()) Files.copy(ini.toPath(), backup.toPath());
            File tmp = new File(ini.getPath() + ".tmp");
            Files.write(tmp.toPath(), out.toString().getBytes(StandardCharsets.ISO_8859_1));
            if (!tmp.renameTo(ini)) {
                //noinspection ResultOfMethodCallIgnored
                tmp.delete();
                throw new IOException("Could not replace " + ini);
            }
        }
        return changed;
    }

    /** Keys of the profile that [Engine.Input] did not list at all. */
    private static int appendMissing(StringBuilder out, Map<String, String[]> wanted, Map<String, Boolean> seen, String nl) {
        // Insert before the blank lines that end the section
        int end = out.length();
        while (end > 0 && (out.charAt(end - 1) == '\n' || out.charAt(end - 1) == '\r')) end--;
        String tail = out.substring(end);
        out.setLength(end);
        int added = 0;
        for (String[] entry : PROFILE) {
            if (!seen.containsKey(entry[0].toLowerCase(Locale.ROOT))) {
                out.append(nl).append(entry[0]).append('=').append(entry[1]);
                seen.put(entry[0].toLowerCase(Locale.ROOT), true);
                added++;
            }
        }
        out.append(tail);
        return added;
    }

    private static String normalize(String value) {
        return value.trim().replaceAll("\\s+", " ").toLowerCase(Locale.ROOT);
    }
}
