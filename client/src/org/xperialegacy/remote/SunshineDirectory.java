package org.xperialegacy.remote;

import android.util.Xml;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.security.SecureRandom;
import java.util.LinkedHashSet;
import java.util.Set;
import org.xmlpull.v1.XmlPullParser;

final class SunshineDirectory {
    private static final SecureRandom RANDOM = new SecureRandom();
    private static final byte[] QUERY = {
        0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
        9, '_', 'n', 'v', 's', 't', 'r', 'e', 'a', 'm',
        4, '_', 't', 'c', 'p', 5, 'l', 'o', 'c', 'a', 'l', 0, 0, 12, 0, 1
    };

    static final class Server {
        final String ip;
        final String name;
        Server(String ip, String name) { this.ip = ip; this.name = name; }
    }

    static String privateAddress(String address) {
        String[] parts = address.split("\\.", -1);
        if (parts.length != 4) throw new IllegalArgumentException("Enter a private IPv4 address");
        int[] octets = new int[4];
        StringBuilder normalized = new StringBuilder();
        for (int i = 0; i < parts.length; i++) {
            if (!parts[i].matches("[0-9]{1,3}")) throw new IllegalArgumentException("Invalid IPv4 address");
            octets[i] = Integer.parseInt(parts[i]);
            if (octets[i] > 255) throw new IllegalArgumentException("Invalid IPv4 address");
            if (i != 0) normalized.append('.');
            normalized.append(octets[i]);
        }
        if (!(octets[0] == 10 || (octets[0] == 172 && octets[1] >= 16 && octets[1] <= 31)
            || (octets[0] == 192 && octets[1] == 168))) {
            throw new IllegalArgumentException("Enter a private IPv4 address");
        }
        return normalized.toString();
    }

    static Set<String> candidates() throws IOException {
        Set<String> addresses = new LinkedHashSet<String>();
        DatagramSocket socket = new DatagramSocket();
        try {
            // A query from an ephemeral port requests legacy unicast replies.
            byte[] query = QUERY.clone();
            query[0] = (byte) RANDOM.nextInt(256);
            query[1] = (byte) RANDOM.nextInt(256);
            socket.send(new DatagramPacket(query, query.length, InetAddress.getByName("224.0.0.251"), 5353));
            byte[] data = new byte[1500];
            long end = android.os.SystemClock.elapsedRealtime() + 1500;
            while (addresses.size() < 12) {
                long remaining = end - android.os.SystemClock.elapsedRealtime();
                if (remaining <= 0) break;
                socket.setSoTimeout((int) remaining);
                DatagramPacket packet = new DatagramPacket(data, data.length);
                try { socket.receive(packet); } catch (SocketTimeoutException timeout) { break; }
                if (packet.getPort() != 5353 || packet.getLength() < 12
                    || data[0] != query[0] || data[1] != query[1] || (data[2] & 0x80) == 0
                    || (data[6] == 0 && data[7] == 0)) continue;
                try { addresses.add(privateAddress(packet.getAddress().getHostAddress())); }
                catch (IllegalArgumentException ignored) { }
            }
            return addresses;
        } finally {
            socket.close();
        }
    }

    static Server identify(String rawIp) throws Exception {
        String ip = privateAddress(rawIp);
        String nonce = Long.toHexString(RANDOM.nextLong());
        URL url = new URL("http://" + ip + ":47989/serverinfo?uniqueid=" + nonce + "&uuid=" + nonce);
        HttpURLConnection connection = (HttpURLConnection) url.openConnection();
        connection.setInstanceFollowRedirects(false);
        connection.setConnectTimeout(2000);
        connection.setReadTimeout(2500);
        try {
            if (connection.getResponseCode() != 200) throw new IOException("Server did not respond");
            ByteArrayOutputStream body = new ByteArrayOutputStream();
            InputStream stream = connection.getInputStream();
            try {
                byte[] buffer = new byte[2048];
                int read;
                while ((read = stream.read(buffer)) != -1) {
                    if (body.size() + read > 32768) throw new IOException("Server reply is too large");
                    body.write(buffer, 0, read);
                }
            } finally {
                stream.close();
            }
            XmlPullParser parser = Xml.newPullParser();
            parser.setInput(new ByteArrayInputStream(body.toByteArray()), "UTF-8");
            if (parser.next() != XmlPullParser.START_TAG || !"root".equals(parser.getName())
                || !"200".equals(parser.getAttributeValue(null, "status_code"))) {
                throw new IOException("Invalid Sunshine response");
            }
            String name = null;
            String version = null;
            while (parser.next() != XmlPullParser.END_DOCUMENT) {
                if (parser.getEventType() != XmlPullParser.START_TAG || parser.getDepth() != 2) continue;
                if ("hostname".equals(parser.getName())) name = parser.nextText();
                else if ("appversion".equals(parser.getName())) version = parser.nextText();
            }
            if (name == null || name.trim().length() == 0 || name.length() > 128 || version == null
                || !version.matches("[0-9]+\\.[0-9.]+-?[0-9]*")) throw new IOException("Invalid Sunshine identity");
            return new Server(ip, name);
        } finally {
            connection.disconnect();
        }
    }
}
