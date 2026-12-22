package org.ut99se.android;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/**
 * One imported UE1 game folder (Unreal Tournament, Unreal / Unreal Gold, ...).
 *
 * The engine (SurrealEngine) does the authoritative version detection from the
 * SHA1 of the game executable. This class only gathers what the launcher shows
 * and checks that the folder looks like a complete UE1 install.
 */
public final class GameInstall {

    /** Executables SurrealEngine hashes to identify the exact game version. */
    static final String[] KNOWN_EXECUTABLES = {
            "UnrealTournament.exe", "ut-bin", "ut-bin-x86", "ut-bin-amd64", "ut-bin-x64",
            "Unreal.exe", "UnrealLinux.bin", "DeusEx.exe"
    };

    static final String[] REQUIRED_FOLDERS = { "System", "Maps", "Textures", "Sounds", "Music" };

    public final File root;
    public final String title;
    public final String executable;
    public final int packageVersion;
    public final List<String> missing;

    private GameInstall(File root, String title, String executable, int packageVersion, List<String> missing) {
        this.root = root;
        this.title = title;
        this.executable = executable;
        this.packageVersion = packageVersion;
        this.missing = missing;
    }

    public boolean isPlayable() {
        return missing.isEmpty() && executable != null;
    }

    /** Joining servers is implemented for Unreal Tournament only (see docs/multiplayer.md). */
    public boolean canJoinServers() {
        return isPlayable() && title.startsWith("Unreal Tournament");
    }

    /**
     * UT 400 (the 1999 CD release): the only UT whose packages are version 68. SurrealEngine
     * recognizes it from that too, since no SHA1 of its executable is known.
     */
    public boolean isUT400() {
        return title.startsWith("Unreal Tournament") && packageVersion == 68;
    }

    public String describe() {
        StringBuilder sb = new StringBuilder();
        sb.append(title);
        if (packageVersion > 0) {
            sb.append(" · paquetes v").append(packageVersion);
            String hint = versionHint(title, packageVersion);
            if (hint != null) sb.append(" (").append(hint).append(")");
        }
        if (executable == null) {
            sb.append("\nFalta el ejecutable del juego en System (se usa para detectar la versión exacta)");
        }
        if (!missing.isEmpty()) {
            sb.append("\nFaltan carpetas: ").append(String.join(", ", missing));
        }
        return sb.toString();
    }

    /** Rough family hint from the Core.u package file version, for display only. */
    static String versionHint(String title, int version) {
        if (title.startsWith("Unreal Tournament")) {
            if (version == 68) return "UT 400";
            if (version < 68) return "anterior a UT 400";
            return "UT 432 o superior";
        }
        if (title.startsWith("Unreal")) {
            if (version <= 61) return "Unreal 200–209";
            if (version <= 63) return "Unreal 220–224";
            return "Unreal 225–227";
        }
        return null;
    }

    /** Finds the folder that actually contains System/, Maps/... inside a chosen root. */
    static File findGameRoot(File dir) {
        if (new File(dir, "System").isDirectory()) return dir;
        File[] children = dir.listFiles(File::isDirectory);
        if (children != null) {
            for (File child : children) {
                if (new File(child, "System").isDirectory()) return child;
            }
        }
        return null;
    }

    static GameInstall examine(File root) {
        File system = new File(root, "System");
        String title;
        if (new File(system, "Botpack.u").isFile()) {
            title = "Unreal Tournament";
        } else if (new File(system, "DeusEx.u").isFile()) {
            title = "Deus Ex";
        } else if (new File(system, "UnrealShare.u").isFile()) {
            title = new File(system, "UPak.u").isFile() ? "Unreal Gold" : "Unreal";
        } else {
            title = "Juego UE1 desconocido";
        }

        String exe = null;
        for (String name : KNOWN_EXECUTABLES) {
            if (new File(system, name).isFile() || new File(new File(root, "System64"), name).isFile()) {
                exe = name;
                break;
            }
        }

        List<String> missing = new ArrayList<>();
        for (String folder : REQUIRED_FOLDERS) {
            if (!new File(root, folder).isDirectory()) missing.add(folder);
        }

        return new GameInstall(root, title, exe, readPackageVersion(new File(system, "Core.u")), missing);
    }

    /** UE1 package header: uint32 tag 0x9E2A83C1, uint16 file version, uint16 licensee. */
    static int readPackageVersion(File file) {
        byte[] header = new byte[8];
        try (FileInputStream in = new FileInputStream(file)) {
            if (in.read(header) != header.length) return -1;
        } catch (IOException e) {
            return -1;
        }
        int tag = (header[0] & 0xff) | (header[1] & 0xff) << 8 | (header[2] & 0xff) << 16 | (header[3] & 0xff) << 24;
        if (tag != 0x9E2A83C1) return -1;
        return (header[4] & 0xff) | (header[5] & 0xff) << 8;
    }

    /** All game folders under the library directory, sorted by name. */
    static List<GameInstall> scan(File libraryDir) {
        List<GameInstall> result = new ArrayList<>();
        File[] dirs = libraryDir.listFiles(File::isDirectory);
        if (dirs == null) return result;
        Arrays.sort(dirs);
        for (File dir : dirs) {
            File root = findGameRoot(dir);
            if (root != null) result.add(examine(root));
        }
        return result;
    }
}
