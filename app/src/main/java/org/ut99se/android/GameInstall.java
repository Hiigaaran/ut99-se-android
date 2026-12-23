package org.ut99se.android;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.security.MessageDigest;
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

    /**
     * SHA1 of the UT executables SurrealEngine knows (copied from engine/SurrealEngine/UE1GameDatabase.h),
     * so the launcher can name the exact version. Builds that share the package version (436, 451 and
     * 469 all use v69) are told apart only this way.
     */
    static final String[][] KNOWN_UT_HASHES = {
            {"38e7c23e17b4acbc745d955f234726bad730d3e2", "UT 436"},
            {"4325ca919d7fc807848aa8338d8d32ea43734c89", "UT 436"},
            {"9e1aa180faaa0a92f0bd33462e05cbcb2101f6a6", "UT 436"},
            {"27d2d9c7ab6baa843222804ad78892646edb9983", "UT 436"},
            {"f3c6253b1f7458789a2653ca8bfa50938d6f53a6", "UT 451"},
            {"04ac234a7e4d01a44e476a50ea8cd73d838e5137", "UT 451"},
            {"6deb44e2902a29ab58d0fe4db8d3cc49e50cd68f", "UT 469a"},
            {"3e12742cd5338b9cd58ab97fc0d541b119364e33", "UT 469a"},
            {"88e714db07b26717fc53fd88db3b9145e0f2c4c5", "UT 469b"},
            {"32e208c38d9a5b4a505f4d7a608f90c9b36954b8", "UT 469b"},
            {"d32bd20c2b2160633e758882a36d113bf2280632", "UT 469c"},
            {"59a6382fbc32c4bad0df70c7b5b4aebde2c2776c", "UT 469c"},
            {"994da56d669b7956b289ea2f0221adf9814a894c", "UT 469c"},
            {"78c65e9434b442b15820d863136bb5a44700ad26", "UT 469d"},
            {"412cb72ae6deac8073e49ccad78904a415b90cf8", "UT 469d"},
            {"e117d883e3d0c480e9c56b01932b161c6c6f1315", "UT 469d"},
            {"0bf87fa4530ec9ecb0a144c95fb435ff3464ce15", "UT 469e"},
            {"a8043c1372c8f369d11e091a83e8951bc53514e7", "UT 469e"},
            {"eba30e88bcbff2d778f68865c047c238814dfd9c", "UT 469e"},
    };

    static final String[] REQUIRED_FOLDERS = { "System", "Maps", "Textures", "Sounds", "Music" };

    public final File root;
    public final String title;
    public final String executable;
    public final int packageVersion;
    /** Exact version from the executable's SHA1 ("UT 451"), or null when it is not a known build. */
    public final String exactVersion;
    public final List<String> missing;

    private GameInstall(File root, String title, String executable, int packageVersion, String exactVersion, List<String> missing) {
        this.root = root;
        this.title = title;
        this.executable = executable;
        this.packageVersion = packageVersion;
        this.exactVersion = exactVersion;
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
            String hint = exactVersion != null ? exactVersion : versionHint(title, packageVersion);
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
        File exeFile = null;
        for (String name : KNOWN_EXECUTABLES) {
            File f = new File(system, name);
            if (!f.isFile()) f = new File(new File(root, "System64"), name);
            if (f.isFile()) {
                exe = name;
                exeFile = f;
                break;
            }
        }
        String exact = exeFile != null ? lookupVersion(sha1(exeFile)) : null;

        List<String> missing = new ArrayList<>();
        for (String folder : REQUIRED_FOLDERS) {
            if (!new File(root, folder).isDirectory()) missing.add(folder);
        }

        return new GameInstall(root, title, exe, readPackageVersion(new File(system, "Core.u")), exact, missing);
    }

    static String lookupVersion(String sha1) {
        if (sha1 == null) return null;
        for (String[] row : KNOWN_UT_HASHES) {
            if (row[0].equals(sha1)) return row[1];
        }
        return null;
    }

    /** Lowercase hex SHA1 of a file, or null if it cannot be read. */
    static String sha1(File file) {
        try (FileInputStream in = new FileInputStream(file)) {
            MessageDigest md = MessageDigest.getInstance("SHA-1");
            byte[] buf = new byte[65536];
            int n;
            while ((n = in.read(buf)) > 0) md.update(buf, 0, n);
            StringBuilder sb = new StringBuilder();
            for (byte b : md.digest()) sb.append(String.format("%02x", b & 0xff));
            return sb.toString();
        } catch (Exception e) {
            return null;
        }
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
