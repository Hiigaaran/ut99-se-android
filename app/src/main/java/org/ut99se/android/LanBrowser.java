package org.ut99se.android;

import android.os.Build;

import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.SocketTimeoutException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Finds Unreal Tournament servers on the local network the way the game's own LAN browser does
 * (see docs/multiplayer.md): "REPORTQUERY" broadcast to the beacon ports 8777-8786, each server
 * answers "ut <query port>", then "\info\" on that port gives its name, map and players.
 * Blocking: call it from a worker thread.
 */
final class LanBrowser {

    static final class Server {
        String host;
        int port;
        int queryPort;
        String name = "";
        String map = "";
        String gameType = "";
        String version = "";
        int players;
        int maxPlayers;
        long pingMs;

        String address() {
            return host + ":" + port;
        }

        /**
         * Versions this client has been tested with: 432 to 436, 451 (same base packages as 436) and 469. A UT 400 install has
         * UT 400 packages, which only a 400 server shares.
         */
        boolean compatible(boolean ut400) {
            int v = 0;
            for (int i = 0; i < version.length() && Character.isDigit(version.charAt(i)); i++) v = v * 10 + (version.charAt(i) - '0');
            if (ut400) return v == 400;
            return (v >= 432 && v <= 436) || v == 451 || v == 469;
        }
    }

    /** A server from its "\info\" answer; queryPort is where the answer came from. */
    static Server fromInfo(String host, int queryPort, Map<String, String> values) {
        Server server = new Server();
        server.host = host;
        server.queryPort = queryPort;
        server.port = queryPort - 1;
        fill(server, values);
        return server;
    }

    private static void fill(Server server, Map<String, String> values) {
        server.name = values.getOrDefault("hostname", "");
        server.map = values.containsKey("maptitle") ? values.get("maptitle") : values.getOrDefault("mapname", "");
        server.gameType = values.getOrDefault("gametype", "");
        server.version = values.getOrDefault("gamever", "");
        server.players = parseInt(values.get("numplayers"));
        server.maxPlayers = parseInt(values.get("maxplayers"));
        int hostPort = parseInt(values.get("hostport"));
        if (hostPort > 0) server.port = hostPort;
    }

    private static final int BEACON_PORT = 8777;
    private static final int BEACON_PORTS = 10;

    static List<Server> scan(int waitMs) throws java.io.IOException {
        Map<String, Server> found = new LinkedHashMap<>();
        try (DatagramSocket socket = new DatagramSocket()) {
            socket.setBroadcast(true);
            byte[] query = "REPORTQUERY".getBytes(StandardCharsets.US_ASCII);
            for (InetAddress target : targets()) {
                for (int i = 0; i < BEACON_PORTS; i++) {
                    try {
                        socket.send(new DatagramPacket(query, query.length, target, BEACON_PORT + i));
                    } catch (java.io.IOException ignored) {
                        // a broadcast address this network does not allow
                    }
                }
            }

            long end = System.currentTimeMillis() + waitMs;
            byte[] buffer = new byte[2048];
            while (true) {
                int left = (int) (end - System.currentTimeMillis());
                if (left <= 0) break;
                socket.setSoTimeout(left);
                DatagramPacket packet = new DatagramPacket(buffer, buffer.length);
                try {
                    socket.receive(packet);
                } catch (SocketTimeoutException e) {
                    break;
                }
                String text = new String(packet.getData(), 0, packet.getLength(), StandardCharsets.ISO_8859_1).trim();
                String[] parts = text.split(" ");
                if (parts.length < 2 || !parts[0].equalsIgnoreCase("ut")) continue;
                Server server = new Server();
                server.host = packet.getAddress().getHostAddress();
                try {
                    server.queryPort = Integer.parseInt(parts[1].trim());
                } catch (NumberFormatException e) {
                    continue;
                }
                server.port = server.queryPort - 1;
                found.put(server.host + ":" + server.queryPort, server);
            }

            for (Server server : found.values()) queryInfo(socket, server);
        }
        List<Server> list = new ArrayList<>(found.values());
        Collections.sort(list, (a, b) -> Long.compare(a.pingMs, b.pingMs));
        return list;
    }

    private static void queryInfo(DatagramSocket socket, Server server) {
        try {
            byte[] query = "\\info\\".getBytes(StandardCharsets.US_ASCII);
            InetAddress address = InetAddress.getByName(server.host);
            long start = System.currentTimeMillis();
            socket.send(new DatagramPacket(query, query.length, address, server.queryPort));
            byte[] buffer = new byte[4096];
            socket.setSoTimeout(700);
            while (true) {
                DatagramPacket packet = new DatagramPacket(buffer, buffer.length);
                socket.receive(packet);
                if (!packet.getAddress().equals(address) || packet.getPort() != server.queryPort) continue;
                server.pingMs = System.currentTimeMillis() - start;
                fill(server, parse(new String(packet.getData(), 0, packet.getLength(), StandardCharsets.ISO_8859_1)));
                return;
            }
        } catch (java.io.IOException e) {
            server.pingMs = Long.MAX_VALUE; // listed with what the beacon said
        }
    }

    /** "\key\value\key\value..." */
    static Map<String, String> parse(String text) {
        Map<String, String> values = new HashMap<>();
        String[] parts = text.split("\\\\", -1);
        for (int i = 1; i + 1 < parts.length; i += 2) values.put(parts[i].toLowerCase(java.util.Locale.ROOT), parts[i + 1]);
        return values;
    }

    private static int parseInt(String value) {
        try {
            return value == null ? 0 : Integer.parseInt(value.trim());
        } catch (NumberFormatException e) {
            return 0;
        }
    }

    private static Set<InetAddress> targets() throws java.io.IOException {
        Set<InetAddress> targets = new LinkedHashSet<>();
        targets.add(InetAddress.getByName("255.255.255.255"));
        for (NetworkInterface nif : Collections.list(NetworkInterface.getNetworkInterfaces())) {
            if (!nif.isUp() || nif.isLoopback()) continue;
            for (InterfaceAddress address : nif.getInterfaceAddresses()) {
                if (address.getBroadcast() != null) targets.add(address.getBroadcast());
            }
        }
        // The Android emulator does not pass broadcasts to the computer it runs on, which it
        // reaches as 10.0.2.2: ask it directly so servers on that computer show up too.
        if (isEmulator()) targets.add(InetAddress.getByName("10.0.2.2"));
        return targets;
    }

    private static boolean isEmulator() {
        return Build.HARDWARE.contains("ranchu") || Build.HARDWARE.contains("goldfish") || Build.FINGERPRINT.contains("generic");
    }
}
