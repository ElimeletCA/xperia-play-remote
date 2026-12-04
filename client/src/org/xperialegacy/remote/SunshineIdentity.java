package org.xperialegacy.remote;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.Base64;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.math.BigInteger;
import java.security.KeyFactory;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.PrivateKey;
import java.security.SecureRandom;
import java.security.Signature;
import java.security.cert.CertificateFactory;
import java.security.cert.X509Certificate;
import java.security.spec.PKCS8EncodedKeySpec;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;
import javax.security.auth.x500.X500Principal;

final class SunshineIdentity {
    static final SecureRandom RANDOM = new SecureRandom();
    final PrivateKey key;
    final X509Certificate certificate;
    final String id;

    private SunshineIdentity(String id, PrivateKey key, X509Certificate certificate) {
        this.id = id;
        this.key = key;
        this.certificate = certificate;
    }

    static synchronized SunshineIdentity load(Context context) throws Exception {
        SharedPreferences store = context.getSharedPreferences("sunshine-identity", Context.MODE_PRIVATE);
        String id = store.getString("id", null);
        if (id != null) {
            return new SunshineIdentity(id,
                KeyFactory.getInstance("RSA").generatePrivate(new PKCS8EncodedKeySpec(
                    Base64.decode(store.getString("key", ""), Base64.DEFAULT))),
                certificate(Base64.decode(store.getString("certificate", ""), Base64.DEFAULT)));
        }
        KeyPairGenerator generator = KeyPairGenerator.getInstance("RSA");
        generator.initialize(2048, RANDOM);
        KeyPair pair = generator.generateKeyPair();
        X509Certificate certificate = selfSigned(pair);
        id = hex(random(8));
        if (!store.edit().putString("id", id)
            .putString("key", Base64.encodeToString(pair.getPrivate().getEncoded(), Base64.NO_WRAP))
            .putString("certificate", Base64.encodeToString(certificate.getEncoded(), Base64.NO_WRAP))
            .commit()) throw new java.io.IOException("Could not save Sunshine identity");
        return new SunshineIdentity(id, pair.getPrivate(), certificate);
    }

    static X509Certificate certificate(byte[] bytes) throws Exception {
        return (X509Certificate)CertificateFactory.getInstance("X.509")
            .generateCertificate(new ByteArrayInputStream(bytes));
    }

    private static X509Certificate selfSigned(KeyPair pair) throws Exception {
        // SHA256 with RSA, PKCS#1 v1.5.
        byte[] algorithm = der(0x30, der(0x06, new byte[] {42, (byte)134, 72, (byte)134, (byte)247, 13, 1, 1, 11}),
            der(0x05));
        byte[] name = new X500Principal("CN=Xperia Remote").getEncoded();
        long now = System.currentTimeMillis();
        SimpleDateFormat date = new SimpleDateFormat("yyyyMMddHHmmss'Z'", Locale.US);
        date.setTimeZone(TimeZone.getTimeZone("UTC"));
        byte[] validity = der(0x30,
            der(0x18, date.format(new Date(now - 86400000L)).getBytes("US-ASCII")),
            der(0x18, date.format(new Date(now + 315360000000L)).getBytes("US-ASCII")));
        byte[] serial = new BigInteger(159, RANDOM).setBit(158).toByteArray();
        byte[] tbs = der(0x30, der(0x02, serial), algorithm, name, validity, name, pair.getPublic().getEncoded());
        Signature signer = Signature.getInstance("SHA256withRSA");
        signer.initSign(pair.getPrivate(), RANDOM);
        signer.update(tbs);
        X509Certificate result = certificate(der(0x30, tbs, algorithm, der(0x03, new byte[] {0}, signer.sign())));
        result.verify(pair.getPublic());
        return result;
    }

    private static byte[] der(int tag, byte[]... fields) {
        int size = 0;
        for (byte[] field : fields) size += field.length;
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(tag);
        if (size < 128) out.write(size);
        else if (size < 256) { out.write(0x81); out.write(size); }
        else { out.write(0x82); out.write(size >>> 8); out.write(size); }
        for (byte[] field : fields) out.write(field, 0, field.length);
        return out.toByteArray();
    }

    static byte[] random(int length) {
        byte[] result = new byte[length];
        RANDOM.nextBytes(result);
        return result;
    }

    static String hex(byte[] bytes) {
        char[] digits = "0123456789abcdef".toCharArray();
        StringBuilder out = new StringBuilder(bytes.length * 2);
        for (byte b : bytes) {
            out.append(digits[(b & 255) >>> 4]);
            out.append(digits[b & 15]);
        }
        return out.toString();
    }
}
