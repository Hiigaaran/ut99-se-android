package org.ut99se.android;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.SocketException;
import java.net.SocketTimeoutException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Base64;
import java.util.Collections;
import java.util.HashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.Future;
import java.util.concurrent.TimeUnit;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Internet server list, the way the game's own browser gets it (see docs/multiplayer.md):
 * each master server gives the list of query addresses over TCP after a "validate" answer to its
 * "secure" challenge, then every server is asked for "\info\" over UDP. Read-only queries.
 * Blocking: call it from a worker thread.
 */
final class InternetBrowser {

    /** The master servers the community runs today (the list UT 469 ships with). */
    static final String[] MASTERS = {
            "master.333networks.com", "master.oldunreal.com", "master.openspy.net",
            "master.hypercoop.tk", "master.newbiesplayground.net", "master-uk.unrealarchive.org",
            "master-de.unrealarchive.org", "master.frag-net.com",
    };
    private static final int MASTER_PORT = 28900;
    private static final String GAME_NAME = "ut";
    private static final byte[] GAME_KEY = "Z5Nfb0".getBytes(StandardCharsets.US_ASCII);

    interface Progress {
        void update(String message);
    }

    static final class Result {
        final List<LanBrowser.Server> servers = new ArrayList<>();
        int listed;
        int mastersAnswered;
    }

    static Result scan(Progress progress) throws InterruptedException {
        progress.update("Pidiendo la lista a los servidores maestros…");
        Set<InetSocketAddress> addresses = Collections.synchronizedSet(new LinkedHashSet<>());
        ExecutorService pool = Executors.newFixedThreadPool(MASTERS.length);
        List<Future<Boolean>> answers = new ArrayList<>();
        for (String master : MASTERS) {
            answers.add(pool.submit(() -> {
                try {
                    addresses.addAll(list(master));
                    return true;
                } catch (IOException e) {
                    return false; // an old master that no longer answers
                }
            }));
        }
        pool.shutdown();
        pool.awaitTermination(15, TimeUnit.SECONDS);
        pool.shutdownNow();
        Result result = new Result();
        for (Future<Boolean> answer : answers) {
            try {
                if (answer.isDone() && answer.get()) result.mastersAnswered++;
            } catch (Exception ignored) {
                // counted as not answered
            }
        }
        result.listed = addresses.size();
        progress.update("Consultando " + addresses.size() + " servidores…");
        result.servers.addAll(queryAll(new ArrayList<>(addresses), 2500));
        Collections.sort(result.servers, (a, b) -> Long.compare(a.pingMs, b.pingMs));
        return result;
    }

    /** One master: "\basic\\secure\XXXXXX", our validate, then "\list\" gives "\ip\a.b.c.d:port" entries. */
    static List<InetSocketAddress> list(String master) throws IOException {
        List<InetSocketAddress> result = new ArrayList<>();
        try (Socket socket = new Socket()) {
            socket.connect(new InetSocketAddress(master, MASTER_PORT), 5000);
            socket.setSoTimeout(8000);
            InputStream in = socket.getInputStream();
            OutputStream out = socket.getOutputStream();
            String greeting = readUntil(in, s -> {
                int i = s.indexOf("\\secure\\");
                return i >= 0 && s.length() >= i + 8 + 6;
            });
            int i = greeting.indexOf("\\secure\\");
            String secure = greeting.substring(i + 8, i + 14);
            String request = "\\gamename\\" + GAME_NAME + "\\location\\0\\validate\\" + validate(secure.getBytes(StandardCharsets.ISO_8859_1), GAME_KEY)
                    + "\\final\\" + "\\list\\\\gamename\\" + GAME_NAME + "\\final\\";
            out.write(request.getBytes(StandardCharsets.ISO_8859_1));
            out.flush();
            String list = readUntil(in, s -> s.endsWith("\\final\\"));
            Matcher m = Pattern.compile("\\\\ip\\\\([0-9.]+):([0-9]+)").matcher(list);
            while (m.find()) {
                int port = Integer.parseInt(m.group(2));
                if (port > 0 && port < 65536) result.add(new InetSocketAddress(InetAddress.getByName(m.group(1)), port));
            }
        }
        return result;
    }

    private interface Done {
        boolean test(String text);
    }

    private static String readUntil(InputStream in, Done done) throws IOException {
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        while (true) {
            String text = data.toString("ISO-8859-1");
            if (done.test(text)) return text;
            if (data.size() > 4 * 1024 * 1024) throw new IOException("answer too long");
            int n = in.read(buffer);
            if (n < 0) {
                if (data.size() > 0) return text;
                throw new IOException("closed");
            }
            data.write(buffer, 0, n);
        }
    }

    /**
     * Answer to the master's challenge: the secret is mixed with an RC4-like stream keyed by the
     * game key, then written in base64. Checked against the original client (docs/multiplayer.md).
     */
    static String validate(byte[] secret, byte[] key) {
        int[] s = new int[256];
        for (int i = 0; i < 256; i++) s[i] = i;
        int a = 0;
        for (int i = 0; i < 256; i++) {
            a = (a + s[i] + (key[i % key.length] & 0xff)) & 0xff;
            int t = s[a]; s[a] = s[i]; s[i] = t;
        }
        a = 0;
        int b = 0;
        byte[] out = new byte[secret.length];
        for (int i = 0; i < secret.length; i++) {
            int c = secret[i] & 0xff;
            a = (a + c + 1) & 0xff;
            int x = s[a];
            b = (b + x) & 0xff;
            int y = s[b];
            s[b] = x;
            s[a] = y;
            out[i] = (byte) (c ^ s[(x + y) & 0xff]);
        }
        return Base64.getEncoder().encodeToString(out);
    }

    /** "\info\" to every query address; a separate thread receives so each ping is measured on its own. */
    static List<LanBrowser.Server> queryAll(List<InetSocketAddress> addresses, int waitAfterMs) {
        Map<InetSocketAddress, Long> sent = new HashMap<>();
        Map<InetSocketAddress, LanBrowser.Server> found = new HashMap<>();
        byte[] query = "\\info\\".getBytes(StandardCharsets.US_ASCII);
        try (DatagramSocket socket = new DatagramSocket()) {
            socket.setSoTimeout(100);
            Thread receiver = new Thread(() -> {
                byte[] buffer = new byte[4096];
                while (!Thread.currentThread().isInterrupted()) {
                    DatagramPacket packet = new DatagramPacket(buffer, buffer.length);
                    try {
                        socket.receive(packet);
                    } catch (SocketTimeoutException e) {
                        continue;
                    } catch (IOException e) {
                        return;
                    }
                    long now = System.nanoTime();
                    InetSocketAddress from = new InetSocketAddress(packet.getAddress(), packet.getPort());
                    synchronized (found) {
                        Long start = sent.get(from);
                        if (start == null || found.containsKey(from)) continue;
                        Map<String, String> values = LanBrowser.parse(new String(packet.getData(), 0, packet.getLength(), StandardCharsets.ISO_8859_1));
                        if (!values.containsKey("hostname")) continue;
                        LanBrowser.Server server = LanBrowser.fromInfo(from.getAddress().getHostAddress(), from.getPort(), values);
                        server.pingMs = (now - start) / 1_000_000;
                        found.put(from, server);
                    }
                }
            });
            receiver.start();
            for (InetSocketAddress address : addresses) {
                synchronized (found) {
                    sent.put(address, System.nanoTime());
                }
                try {
                    socket.send(new DatagramPacket(query, query.length, address));
                } catch (IOException ignored) {
                    // unreachable address
                }
                Thread.sleep(2);
            }
            Thread.sleep(waitAfterMs);
            receiver.interrupt();
            receiver.join(500);
        } catch (SocketException | InterruptedException e) {
            // return what arrived
        }
        synchronized (found) {
            return new ArrayList<>(found.values());
        }
    }
}
