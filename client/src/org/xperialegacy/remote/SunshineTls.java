package org.xperialegacy.remote;

import java.io.IOException;
import java.util.Arrays;

final class SunshineTls {
    private SunshineTls() { }

    private static native byte[] exchange(String host, int port, byte[] request,
        byte[] pinnedDer, byte[] certificateDer, byte[] privateKeyDer);

    static byte[] get(String host, int port, String path, byte[] pin, SunshineIdentity identity)
            throws Exception {
        System.loadLibrary("xperiamoonlight");
        String request = "GET " + path + " HTTP/1.0\r\nHost: " + host + ":" + port
            + "\r\nConnection: close\r\n\r\n";
        byte[] response = exchange(host, port, request.getBytes("US-ASCII"), pin,
            identity.certificate.getEncoded(), identity.key.getEncoded());
        if (response == null) throw new IOException("Authenticated Sunshine connection failed");
        for (int i = 0; i + 3 < response.length && i < 16384; i++) {
            if (response[i] != 13 || response[i + 1] != 10 || response[i + 2] != 13 || response[i + 3] != 10) continue;
            String headers = new String(response, 0, i, "US-ASCII");
            String[] lines = headers.split("\\r\\n");
            if (!lines[0].matches("HTTP/1\\.[01] 200( .*)?")) throw new IOException("Sunshine rejected the request");
            int length = response.length - (i + 4);
            for (String line : lines) {
                String lower = line.toLowerCase(java.util.Locale.US);
                if (lower.startsWith("transfer-encoding:")) throw new IOException("Unexpected Sunshine transfer encoding");
                if (lower.startsWith("content-length:") && !line.substring(15).trim().equals(Integer.toString(length))) {
                    throw new IOException("Incomplete Sunshine response");
                }
            }
            return Arrays.copyOfRange(response, i + 4, response.length);
        }
        throw new IOException("Invalid Sunshine HTTP response");
    }
}
