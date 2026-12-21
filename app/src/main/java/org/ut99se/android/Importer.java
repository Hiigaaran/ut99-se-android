package org.ut99se.android;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Copies a UE1 game (folder picked with the Storage Access Framework, or a ZIP)
 * into the app's game library. Files are copied as-is: the APK never ships or
 * modifies Epic data.
 */
final class Importer {

    interface Progress {
        void onProgress(String currentFile, long bytesCopied);
    }

    private final ContentResolver resolver;
    private final Progress progress;
    private long bytesCopied;

    Importer(ContentResolver resolver, Progress progress) {
        this.resolver = resolver;
        this.progress = progress;
    }

    /** Copies a SAF tree into target. Returns the game root inside target, or null. */
    File importTree(Uri treeUri, File target) throws IOException {
        String rootId = DocumentsContract.getTreeDocumentId(treeUri);
        copyTree(treeUri, rootId, target);
        return GameInstall.findGameRoot(target);
    }

    private void copyTree(Uri treeUri, String documentId, File targetDir) throws IOException {
        if (!targetDir.isDirectory() && !targetDir.mkdirs()) {
            throw new IOException("No se pudo crear " + targetDir);
        }
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, documentId);
        String[] projection = {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE
        };
        try (Cursor cursor = resolver.query(children, projection, null, null, null)) {
            if (cursor == null) return;
            while (cursor.moveToNext()) {
                String childId = cursor.getString(0);
                String name = sanitize(cursor.getString(1));
                String mime = cursor.getString(2);
                File out = new File(targetDir, name);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    copyTree(treeUri, childId, out);
                } else {
                    Uri fileUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, childId);
                    try (InputStream in = resolver.openInputStream(fileUri)) {
                        if (in == null) throw new IOException("No se pudo leer " + name);
                        copyStream(in, out, name);
                    }
                }
            }
        }
    }

    /** Extracts a ZIP into target. Returns the game root inside target, or null. */
    File importZip(Uri zipUri, File target) throws IOException {
        if (!target.isDirectory() && !target.mkdirs()) {
            throw new IOException("No se pudo crear " + target);
        }
        String canonicalTarget = target.getCanonicalPath() + File.separator;
        try (InputStream raw = resolver.openInputStream(zipUri)) {
            if (raw == null) throw new IOException("No se pudo abrir el ZIP");
            try (ZipInputStream zip = new ZipInputStream(new BufferedInputStream(raw, 1 << 16))) {
                ZipEntry entry;
                while ((entry = zip.getNextEntry()) != null) {
                    File out = new File(target, entry.getName());
                    // Reject entries that would escape the target folder ("zip slip").
                    if (!out.getCanonicalPath().startsWith(canonicalTarget)) {
                        throw new IOException("Entrada inválida en el ZIP: " + entry.getName());
                    }
                    if (entry.isDirectory()) {
                        out.mkdirs();
                    } else {
                        copyStream(zip, out, entry.getName());
                    }
                    zip.closeEntry();
                }
            }
        }
        return GameInstall.findGameRoot(target);
    }

    private void copyStream(InputStream in, File out, String label) throws IOException {
        File parent = out.getParentFile();
        if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
            throw new IOException("No se pudo crear " + parent);
        }
        byte[] buffer = new byte[1 << 16];
        try (OutputStream os = new FileOutputStream(out)) {
            int read;
            while ((read = in.read(buffer)) > 0) {
                os.write(buffer, 0, read);
                bytesCopied += read;
            }
        }
        progress.onProgress(label, bytesCopied);
    }

    static String displayName(ContentResolver resolver, Uri uri) {
        try (Cursor c = resolver.query(uri, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (RuntimeException ignored) {
        }
        String last = uri.getLastPathSegment();
        return last != null ? last : "juego";
    }

    /** A folder name that is safe on the app's filesystem. */
    static String sanitize(String name) {
        if (name == null || name.isEmpty()) return "_";
        String cleaned = name.replaceAll("[/\\\\:*?\"<>|]", "_");
        if (cleaned.equals(".") || cleaned.equals("..")) return "_";
        return cleaned;
    }

    static String folderNameFor(String displayName) {
        String base = displayName;
        int colon = base.lastIndexOf(':');
        if (colon >= 0) base = base.substring(colon + 1);
        int slash = base.lastIndexOf('/');
        if (slash >= 0) base = base.substring(slash + 1);
        if (base.toLowerCase(Locale.ROOT).endsWith(".zip")) base = base.substring(0, base.length() - 4);
        return sanitize(base);
    }

    static void deleteRecursively(File file) {
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) deleteRecursively(child);
        }
        //noinspection ResultOfMethodCallIgnored
        file.delete();
    }
}
