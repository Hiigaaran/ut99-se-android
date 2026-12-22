package org.ut99se.android;

import android.content.Context;
import android.content.res.AssetManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/** Where the launcher keeps games and where the engine finds its HOME. */
final class EnginePaths {

    /** $HOME for the engine: ~/.config/SurrealEngine/Settings.json and ~/.surrealengine/SurrealEngine.pk3. */
    final File home;
    /** Imported games, one folder each. App-specific external storage so adb/file managers can reach it. */
    final File library;
    /** Written by the engine when it stops on an unhandled exception (plus a .log next to it). */
    final File errorFile;
    /** Written by the engine when a server asks for a password: the fail code and the server address. */
    final File passwordFile;

    EnginePaths(Context context) {
        home = new File(context.getFilesDir(), "home");
        File external = context.getExternalFilesDir(null);
        library = new File(external != null ? external : context.getFilesDir(), "games");
        errorFile = new File(home, "last_error.txt");
        passwordFile = new File(home, "password_request.txt");
    }

    void prepare(Context context) throws IOException {
        mkdirs(home);
        mkdirs(library);
        copyAssetIfChanged(context.getAssets(), "SurrealEngine.pk3", new File(home, ".surrealengine/SurrealEngine.pk3"));
        File settings = new File(home, ".config/SurrealEngine/Settings.json");
        if (!settings.isFile()) {
            writeText(settings, DEFAULT_SETTINGS);
        }
    }

    /** Mobile defaults: Vulkan without MSAA, OpenAL audio at 48 kHz. */
    private static final String DEFAULT_SETTINGS = "{\n"
            + "  \"RenderDevice\": {\n"
            + "    \"Type\": \"Vulkan\",\n"
            + "    \"Antialias\": \"Off\",\n"
            + "    \"Light\": \"Normal\",\n"
            + "    \"Gamma\": \"D3D9\",\n"
            + "    \"GammaCorrectScreenshots\": false,\n"
            + "    \"UseVSync\": true,\n"
            + "    \"Hdr\": false,\n"
            + "    \"HdrScale\": 128,\n"
            + "    \"Bloom\": false,\n"
            + "    \"BloomAmount\": 128,\n"
            + "    \"UseDebugLayer\": false\n"
            + "  },\n"
            + "  \"AudioDevice\": {\n"
            + "    \"Driver\": \"OpenAL\",\n"
            + "    \"OutputRate\": \"48000Hz\",\n"
            + "    \"UseFilter\": true,\n"
            + "    \"UseSurround\": false,\n"
            + "    \"UseStereo\": true,\n"
            + "    \"UseSpatial\": false,\n"
            + "    \"UseReverb\": true,\n"
            + "    \"Use3DHardware\": false,\n"
            + "    \"ReverseStereo\": false\n"
            + "  },\n"
            + "  \"Games\": { \"SearchList\": [], \"LastSelected\": 0 }\n"
            + "}\n";

    private static void copyAssetIfChanged(AssetManager assets, String name, File target) throws IOException {
        long assetSize;
        try (InputStream in = assets.open(name)) {
            assetSize = 0;
            byte[] buffer = new byte[1 << 16];
            int read;
            while ((read = in.read(buffer)) > 0) assetSize += read;
        }
        if (target.isFile() && target.length() == assetSize) return;
        mkdirs(target.getParentFile());
        try (InputStream in = assets.open(name); OutputStream out = new FileOutputStream(target)) {
            byte[] buffer = new byte[1 << 16];
            int read;
            while ((read = in.read(buffer)) > 0) out.write(buffer, 0, read);
        }
    }

    static void writeText(File file, String text) throws IOException {
        mkdirs(file.getParentFile());
        try (OutputStream out = new FileOutputStream(file)) {
            out.write(text.getBytes(StandardCharsets.UTF_8));
        }
    }

    static void mkdirs(File dir) throws IOException {
        if (dir != null && !dir.isDirectory() && !dir.mkdirs()) {
            throw new IOException("No se pudo crear " + dir);
        }
    }
}
