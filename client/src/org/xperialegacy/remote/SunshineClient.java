package org.xperialegacy.remote;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.Base64;
import android.util.Xml;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URI;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.ByteBuffer;
import java.security.MessageDigest;
import java.security.Signature;
import java.security.cert.X509Certificate;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import javax.crypto.Cipher;
import javax.crypto.spec.SecretKeySpec;
import org.json.JSONObject;
import org.xmlpull.v1.XmlPullParser;

final class SunshineClient {
    static final class Entry {
        final String id;
        final String title;
        Entry(String id, String title) { this.id = id; this.title = title; }
        @Override public String toString() { return title; }
    }

    static final class ActiveAppException extends IOException {
        final String appId;
        ActiveAppException(String appId) {
            super("Sunshine still has another application open");
            this.appId = appId;
        }
    }

    private final String ip;
    private final SunshineIdentity identity;
    private final SharedPreferences pins;
    private byte[] pin;
    private int tlsPort = 47984;
    SunshineClient(Context context, String ip) throws Exception {
        this.ip = SunshineDirectory.privateAddress(ip);
        identity = SunshineIdentity.load(context);
        pins = context.getSharedPreferences("sunshine-pins", Context.MODE_PRIVATE);
        String saved = pins.getString(this.ip, null);
        if (saved != null) pin = Base64.decode(saved, Base64.DEFAULT);
    }

    boolean isPaired() { return pin != null; }

    static String generatePin() {
        return String.format(Locale.US, "%04d", SunshineIdentity.RANDOM.nextInt(10000));
    }

    private static byte[] unhex(String text) throws IOException {
        if (text == null || (text.length() & 1) != 0) throw new IOException("Invalid Sunshine pairing response");
        byte[] result = new byte[text.length() / 2];
        for (int i = 0; i < result.length; i++) {
            int hi = Character.digit(text.charAt(i * 2), 16);
            int lo = Character.digit(text.charAt(i * 2 + 1), 16);
            if (hi < 0 || lo < 0) throw new IOException("Invalid Sunshine pairing response");
            result[i] = (byte)((hi << 4) | lo);
        }
        return result;
    }

    private static byte[] hash(byte[]... fields) throws Exception {
        MessageDigest sha = MessageDigest.getInstance("SHA-256");
        for (byte[] field : fields) sha.update(field);
        return sha.digest();
    }

    private static byte[] crypt(int mode, byte[] key, byte[] block) throws Exception {
        Cipher aes = Cipher.getInstance("AES/ECB/NoPadding");
        aes.init(mode, new SecretKeySpec(key, "AES"));
        return aes.doFinal(block);
    }

    void pair(String code) throws Exception {
        if (pin != null) throw new IOException("This address already has a pinned certificate");
        Map<String, String> info = fields(request("serverinfo", null, 4000));
        if (!value(info, "appversion", "").matches("[789][0-9]*\\..*")) {
            throw new IOException("Sunshine SHA-256 pairing is unavailable");
        }
        tlsPort = Integer.parseInt(value(info, "HttpsPort", "47984"));
        byte[] salt = SunshineIdentity.random(16);
        byte[] aesKey = Arrays.copyOf(hash(salt, code.getBytes("US-ASCII")), 16);
        byte[] pem = ("-----BEGIN CERTIFICATE-----\n"
            + Base64.encodeToString(identity.certificate.getEncoded(), Base64.DEFAULT)
            + "-----END CERTIFICATE-----\n").getBytes("US-ASCII");
        X509Certificate server = SunshineIdentity.certificate(unhex(pairStep(null, 150000,
            "phrase", "getservercert", "salt", SunshineIdentity.hex(salt), "clientcert", SunshineIdentity.hex(pem))
            .get("plaincert")));
        byte[] challenge = SunshineIdentity.random(16);
        byte[] response = crypt(Cipher.DECRYPT_MODE, aesKey, unhex(pairStep(null, 8000,
            "clientchallenge", SunshineIdentity.hex(crypt(Cipher.ENCRYPT_MODE, aesKey, challenge)))
            .get("challengeresponse")));
        if (response.length != 48) throw new IOException("Invalid Sunshine challenge");
        byte[] clientSecret = SunshineIdentity.random(16);
        byte[] digest = hash(Arrays.copyOfRange(response, 32, 48), identity.certificate.getSignature(), clientSecret);
        byte[] provided = unhex(pairStep(null, 8000, "serverchallengeresp",
            SunshineIdentity.hex(crypt(Cipher.ENCRYPT_MODE, aesKey, digest))).get("pairingsecret"));
        if (provided.length <= 16) throw new IOException("Missing Sunshine signature");
        byte[] serverSecret = Arrays.copyOf(provided, 16);
        Signature verifier = Signature.getInstance("SHA256withRSA");
        verifier.initVerify(server);
        verifier.update(serverSecret);
        if (!verifier.verify(Arrays.copyOfRange(provided, 16, provided.length))
            || !MessageDigest.isEqual(hash(challenge, server.getSignature(), serverSecret), Arrays.copyOf(response, 32))) {
            throw new IOException("PIN did not authenticate the Sunshine certificate");
        }
        Signature signer = Signature.getInstance("SHA256withRSA");
        signer.initSign(identity.key, SunshineIdentity.RANDOM);
        signer.update(clientSecret);
        pairStep(null, 8000, "clientpairingsecret", SunshineIdentity.hex(clientSecret) + SunshineIdentity.hex(signer.sign()));
        byte[] authenticated = server.getEncoded();
        pairStep(authenticated, 8000, "phrase", "pairchallenge");
        if (!pins.edit().putString(ip, Base64.encodeToString(authenticated, Base64.NO_WRAP))
            .putInt(ip + ".port", tlsPort).commit()) throw new IOException("Could not save the authenticated server");
        pin = authenticated;
    }

    private Map<String, String> pairStep(byte[] certificate, int timeout, String... query) throws Exception {
        String[] arguments = Arrays.copyOf(query, query.length + 4);
        arguments[query.length] = "devicename";
        arguments[query.length + 1] = "Xperia Remote";
        arguments[query.length + 2] = "updateState";
        arguments[query.length + 3] = "1";
        Map<String, String> response = fields(request("pair", certificate, timeout, arguments));
        if (!"1".equals(response.get("paired"))) throw new IOException("Sunshine rejected pairing");
        return response;
    }

    ArrayList<Entry> applications() throws Exception {
        authenticatedInfo();
        XmlPullParser parser = request("applist", pin, 8000);
        ArrayList<Entry> list = new ArrayList<Entry>();
        while (parser.next() != XmlPullParser.END_DOCUMENT) {
            if (parser.getEventType() != XmlPullParser.START_TAG || parser.getDepth() != 2
                || !"App".equals(parser.getName())) continue;
            Map<String, String> app = fields(parser);
            String id = app.get("ID"), title = app.get("AppTitle");
            if (id != null && id.matches("[0-9]{1,10}") && title != null && title.length() > 0) {
                list.add(new Entry(id, title));
            }
        }
        return list;
    }

    private Map<String, String> authenticatedInfo() throws Exception {
        if (pin == null) throw new IOException("Pair with Sunshine first");
        tlsPort = pins.getInt(ip + ".port", 47984);
        Map<String, String> info = fields(request("serverinfo", pin, 8000));
        if (!"1".equals(info.get("PairStatus"))) throw new IOException("Sunshine no longer recognizes this identity");
        return info;
    }

    void quitActiveApp(String expected) throws Exception {
        String current = value(authenticatedInfo(), "currentgame", "0");
        if ("0".equals(current)) return;
        if (!expected.equals(current)) throw new ActiveAppException(current);
        request("cancel", pin, 8000);
        if (!"0".equals(value(authenticatedInfo(), "currentgame", "0"))) {
            throw new IOException("Sunshine still reports an active application");
        }
    }

    JSONObject launch(Entry app, boolean stable) throws Exception {
        return launch(app, stable, false);
    }

    JSONObject launch(Entry app, boolean stable, boolean resumeOnly) throws Exception {
        Map<String, String> info = authenticatedInfo();
        String running = value(info, "currentgame", "0");
        String endpoint = running.equals(app.id) ? "resume" : "launch";
        if (resumeOnly && !"resume".equals(endpoint)) throw new IOException("The original game is no longer active");
        if (!"0".equals(running) && !"resume".equals(endpoint)) throw new ActiveAppException(running);
        byte[] key = SunshineIdentity.random(16);
        byte[] iv = Arrays.copyOf(SunshineIdentity.random(4), 16);
        Map<String, String> reply = fields(request(endpoint, pin, 8000,
            "appid", app.id, "mode", "854x480x30", "additionalStates", "1", "sops", "0",
            "rikey", SunshineIdentity.hex(key), "rikeyid", Integer.toString(ByteBuffer.wrap(iv).getInt()),
            "hdrMode", "0", "localAudioPlayMode", "0", "surroundAudioInfo", "196610",
            "remoteControllersBitmap", "1", "gcmap", "1", "gcpersist", "0", "corever", "1"));
        String url = value(reply, "sessionUrl0", "");
        URI parsed = new URI(url);
        if (!("rtsp".equals(parsed.getScheme()) || "rtspenc".equals(parsed.getScheme()))
            || parsed.getHost() == null) throw new IOException("Sunshine did not return a valid streaming address");
        return new JSONObject().put("host", ip).put("appversion", info.get("appversion"))
            .put("gfeversion", value(info, "GfeVersion", "")).put("url", url)
            .put("bitrate", 4000).put("frames", stable ? 1800 : 0).put("width", 854).put("height", 480)
            .put("slices", 4).put("decode_order", !stable).put("minimum_buffers", !stable).put("credits", stable ? 0 : 4)
            .put("key", Base64.encodeToString(key, Base64.NO_WRAP)).put("iv", Base64.encodeToString(iv, Base64.NO_WRAP));
    }

    android.graphics.Bitmap cover(Entry app) {
        try {
            byte[] image = SunshineTls.get(ip, tlsPort,
                path("appasset", "appid", app.id, "AssetType", "2", "AssetIdx", "0"), pin, identity);
            android.graphics.BitmapFactory.Options options = new android.graphics.BitmapFactory.Options();
            options.inJustDecodeBounds = true;
            android.graphics.BitmapFactory.decodeByteArray(image, 0, image.length, options);
            int edge = Math.max(options.outWidth, options.outHeight);
            if (edge < 1 || edge > 4096) return null;
            options.inSampleSize = 1;
            while (edge / options.inSampleSize > 256) options.inSampleSize *= 2;
            options.inJustDecodeBounds = false;
            return android.graphics.BitmapFactory.decodeByteArray(image, 0, image.length, options);
        } catch (Exception ignored) { return null; }
    }

    private String path(String endpoint, String... args) throws Exception {
        StringBuilder path = new StringBuilder("/").append(endpoint).append("?uniqueid=").append(identity.id)
            .append("&uuid=").append(SunshineIdentity.hex(SunshineIdentity.random(16)));
        for (int i = 0; i < args.length; i += 2) {
            path.append('&').append(args[i]).append('=').append(URLEncoder.encode(args[i + 1], "UTF-8"));
        }
        return path.toString();
    }

    private XmlPullParser request(String endpoint, byte[] certificate, int timeout, String... args) throws Exception {
        String path = path(endpoint, args);
        byte[] body;
        if (certificate != null) body = SunshineTls.get(ip, tlsPort, path, certificate, identity);
        else {
            if (!"pair".equals(endpoint) && !"serverinfo".equals(endpoint)) throw new IOException("TLS is required");
            HttpURLConnection connection = (HttpURLConnection)new URL("http://" + ip + ":47989" + path).openConnection();
            connection.setInstanceFollowRedirects(false);
            connection.setConnectTimeout(4000);
            connection.setReadTimeout(timeout);
            try {
                if (connection.getResponseCode() != 200) throw new IOException("Sunshine did not accept the request");
                InputStream input = connection.getInputStream();
                try {
                    ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                    byte[] buffer = new byte[4096];
                    int count;
                    while ((count = input.read(buffer)) != -1) {
                        if (bytes.size() + count > 1024 * 1024) throw new IOException("Sunshine response is too large");
                        bytes.write(buffer, 0, count);
                    }
                    body = bytes.toByteArray();
                } finally { input.close(); }
            } finally { connection.disconnect(); }
        }
        XmlPullParser parser = Xml.newPullParser();
        parser.setInput(new ByteArrayInputStream(body), "UTF-8");
        if (parser.next() != XmlPullParser.START_TAG || !"root".equals(parser.getName())
            || !"200".equals(parser.getAttributeValue(null, "status_code"))) throw new IOException("Sunshine rejected the request");
        return parser;
    }

    private static Map<String, String> fields(XmlPullParser parser) throws Exception {
        int depth = parser.getDepth();
        Map<String, String> fields = new LinkedHashMap<String, String>();
        while (parser.next() != XmlPullParser.END_DOCUMENT) {
            if (parser.getEventType() == XmlPullParser.END_TAG && parser.getDepth() == depth) break;
            if (parser.getEventType() == XmlPullParser.START_TAG && parser.getDepth() == depth + 1) {
                String field = parser.getName();
                fields.put(field, parser.nextText());
            }
        }
        return fields;
    }

    private static String value(Map<String, String> fields, String key, String fallback) {
        String value = fields.get(key);
        return value == null ? fallback : value;
    }
}
