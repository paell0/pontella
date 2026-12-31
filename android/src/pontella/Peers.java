package pontella.viewer;

import android.content.Context;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.List;
import org.json.JSONArray;
import org.json.JSONObject;

final class Peers {
    static final class Peer {
        final byte[] fingerprint;
        String name, system, address;
        int port;
        Peer(byte[] fingerprint, String name, String system, String address, int port) {
            this.fingerprint = fingerprint;
            this.name = name;
            this.system = system;
            this.address = address;
            this.port = port;
        }
    }

    private final File file;
    private final List<Peer> list = new ArrayList<Peer>();

    Peers(Context ctx) {
        file = new File(ctx.getFilesDir(), "equipos.json");
        load();
    }

    synchronized Peer find(byte[] fp) {
        for (Peer p : list) if (java.util.Arrays.equals(p.fingerprint, fp)) return p;
        return null;
    }

    synchronized void save(Peer p) {
        for (int i = 0; i < list.size(); i++) if (java.util.Arrays.equals(list.get(i).fingerprint, p.fingerprint)) { list.set(i, p); write(); return; }
        list.add(p);
        write();
    }

    private void load() {
        if (!file.exists()) return;
        try {
            FileInputStream in = new FileInputStream(file);
            byte[] b = new byte[(int) file.length()];
            int n = in.read(b);
            in.close();
            JSONArray a = new JSONArray(new String(b, 0, Math.max(n, 0), "UTF-8"));
            for (int i = 0; i < a.length(); i++) {
                JSONObject o = a.getJSONObject(i);
                byte[] fp = hex(o.optString("huella"));
                if (fp.length == 32) list.add(new Peer(fp, o.optString("nombre"), o.optString("sistema"), o.optString("direccion"), o.optInt("puerto")));
            }
        } catch (Exception ignored) {}
    }

    private void write() {
        try {
            JSONArray a = new JSONArray();
            for (Peer p : list) {
                JSONObject o = new JSONObject();
                o.put("huella", hex(p.fingerprint));
                o.put("nombre", p.name);
                o.put("sistema", p.system);
                o.put("direccion", p.address);
                o.put("puerto", p.port);
                o.put("automatico", new JSONArray().put("prestar"));
                o.put("modo", "extender");
                o.put("papel", "prestar");
                a.put(o);
            }
            File tmp = new File(file.getPath() + ".tmp");
            FileOutputStream out = new FileOutputStream(tmp);
            out.write(a.toString().getBytes("UTF-8"));
            out.close();
            if (file.exists()) file.delete();
            tmp.renameTo(file);
        } catch (Exception ignored) {}
    }

    static String hex(byte[] b) {
        StringBuilder s = new StringBuilder(b.length * 2);
        for (int i = 0; i < b.length; i++) s.append(String.format("%02x", b[i] & 0xff));
        return s.toString();
    }

    static byte[] hex(String s) {
        if (s == null || (s.length() & 1) != 0) return new byte[0];
        byte[] b = new byte[s.length() / 2];
        for (int i = 0; i < b.length; i++) b[i] = (byte) Integer.parseInt(s.substring(i * 2, i * 2 + 2), 16);
        return b;
    }
}
