package pontella;

import java.io.DataInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.security.MessageDigest;

final class Wire {
    static final class Msg {
        final char type;
        final byte[] data;
        Msg(char type, byte[] data) { this.type = type; this.data = data; }
    }

    static void send(OutputStream out, char t, byte[] d) throws IOException {
        if (d == null) d = new byte[0];
        byte[] h = new byte[5];
        h[0] = (byte) t;
        h[1] = (byte) d.length;
        h[2] = (byte) (d.length >> 8);
        h[3] = (byte) (d.length >> 16);
        h[4] = (byte) (d.length >> 24);
        synchronized (out) {
            out.write(h);
            if (d.length > 0) out.write(d);
            out.flush();
        }
    }

    static Msg read(InputStream in, int limit) throws IOException {
        DataInputStream d = in instanceof DataInputStream ? (DataInputStream) in : new DataInputStream(in);
        int t = d.read();
        if (t < 0) throw new IOException("closed");
        int n = (d.readUnsignedByte()) | (d.readUnsignedByte() << 8) | (d.readUnsignedByte() << 16) | (d.readUnsignedByte() << 24);
        if (n < 0 || n > limit) throw new IOException("too large");
        byte[] b = new byte[n];
        d.readFully(b);
        return new Msg((char) t, b);
    }

    static byte[] sha(byte[]... parts) {
        try {
            MessageDigest m = MessageDigest.getInstance("SHA-256");
            for (byte[] p : parts) m.update(p);
            return m.digest();
        } catch (Exception e) { throw new RuntimeException(e); }
    }

    static String code(byte[] hash) {
        long v = 0;
        for (int i = 0; i < 8; i++) v = (v << 8) | (hash[i] & 0xff);
        long n = v % 1000000L;
        if (n < 0) n += 1000000L;
        return String.format("%06d", n);
    }

    static boolean local(String ip) {
        if (ip == null) return false;
        if (ip.startsWith("::ffff:")) ip = ip.substring(7);
        String[] p = ip.split("\\.");
        if (p.length != 4) return false;
        int a, b;
        try { a = Integer.parseInt(p[0]); b = Integer.parseInt(p[1]); } catch (Exception e) { return false; }
        if (a == 10 || a == 127) return true;
        if (a == 192 && b == 168) return true;
        if (a == 172 && b >= 16 && b <= 31) return true;
        if (a == 169 && b == 254) return true;
        if (a == 100 && b >= 64 && b <= 127) return true;
        return false;
    }
}
