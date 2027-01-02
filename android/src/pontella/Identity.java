package pontella.viewer;

import android.content.Context;
import android.os.Build;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.math.BigInteger;
import java.security.KeyPair;
import java.security.KeyPairGenerator;
import java.security.KeyStore;
import java.security.MessageDigest;
import java.security.PrivateKey;
import java.security.SecureRandom;
import java.security.cert.X509Certificate;
import java.security.spec.ECGenParameterSpec;
import java.util.Date;
import javax.net.ssl.KeyManager;
import javax.net.ssl.KeyManagerFactory;
import javax.net.ssl.X509KeyManager;
import org.bouncycastle.asn1.x500.X500Name;
import org.bouncycastle.cert.jcajce.JcaX509CertificateConverter;
import org.bouncycastle.cert.jcajce.JcaX509v3CertificateBuilder;
import org.bouncycastle.jce.provider.BouncyCastleProvider;
import org.bouncycastle.operator.jcajce.JcaContentSignerBuilder;

final class Identity {
    static final char[] PASS = "pontella".toCharArray();
    final PrivateKey key;
    final X509Certificate cert;
    final byte[] fingerprint;
    final String name;

    Identity(PrivateKey key, X509Certificate cert, byte[] fingerprint, String name) {
        this.key = key;
        this.cert = cert;
        this.fingerprint = fingerprint;
        this.name = name;
    }

    static String sanitize(String name) {
        if (name == null) return "";
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < name.length() && s.length() < 40; i++) {
            char c = name.charAt(i);
            if (Character.getType(c) == Character.FORMAT || Character.isISOControl(c)) continue;
            s.append(Character.isWhitespace(c) ? ' ' : c);
        }
        return s.toString().trim();
    }

    static Identity load(Context ctx) throws Exception {
        if (java.security.Security.getProvider("BC") == null) java.security.Security.addProvider(new BouncyCastleProvider());
        File dir = ctx.getFilesDir();
        File f = new File(dir, "identidad.p12");
        KeyStore ks = KeyStore.getInstance("PKCS12");
        if (f.exists()) {
            FileInputStream in = new FileInputStream(f);
            try { ks.load(in, PASS); } finally { in.close(); }
        } else {
            ks.load(null, PASS);
            KeyPairGenerator g = KeyPairGenerator.getInstance("EC");
            g.initialize(new ECGenParameterSpec("secp256r1"), new SecureRandom());
            KeyPair kp = g.generateKeyPair();
            long now = System.currentTimeMillis();
            Date from = new Date(now - 86400000L), to = new Date(now + 30L * 365 * 86400000L);
            byte[] serial = new byte[16];
            new SecureRandom().nextBytes(serial);
            serial[0] = (byte) ((serial[0] & 0x7f) | 0x40);
            X500Name dn = new X500Name("CN=pontella");
            JcaX509v3CertificateBuilder b = new JcaX509v3CertificateBuilder(dn, new BigInteger(1, serial), from, to, dn, kp.getPublic());
            X509Certificate c = new JcaX509CertificateConverter().setProvider("BC").getCertificate(
                b.build(new JcaContentSignerBuilder("SHA256withECDSA").setProvider("BC").build(kp.getPrivate())));
            ks.setKeyEntry("pontella", kp.getPrivate(), PASS, new java.security.cert.Certificate[] {c});
            File tmp = new File(dir, "identidad.p12.tmp");
            FileOutputStream out = new FileOutputStream(tmp);
            try { ks.store(out, PASS); } finally { out.close(); }
            if (f.exists()) f.delete();
            if (!tmp.renameTo(f)) throw new Exception("Cannot save identity");
        }
        PrivateKey key = (PrivateKey) ks.getKey("pontella", PASS);
        X509Certificate cert = (X509Certificate) ks.getCertificate("pontella");
        if (key == null || cert == null) throw new Exception("Cannot read identity");
        byte[] fp = MessageDigest.getInstance("SHA-256").digest(cert.getEncoded());
        String n = sanitize(Build.MODEL);
        if (n.isEmpty()) n = "Projector";
        return new Identity(key, cert, fp, n);
    }

    X509KeyManager keyManager() throws Exception {
        KeyStore ks = KeyStore.getInstance("PKCS12");
        ks.load(null, PASS);
        ks.setKeyEntry("pontella", key, PASS, new java.security.cert.Certificate[] {cert});
        KeyManagerFactory f = KeyManagerFactory.getInstance("X509");
        f.init(ks, PASS);
        for (KeyManager m : f.getKeyManagers()) if (m instanceof X509KeyManager) return (X509KeyManager) m;
        throw new Exception("No key manager");
    }

    String id() {
        StringBuilder s = new StringBuilder(16);
        for (int i = 0; i < 8; i++) s.append(String.format("%02x", fingerprint[i] & 0xff));
        return s.toString();
    }
}
