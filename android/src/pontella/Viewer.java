package pontella.viewer;

import android.content.Context;
import android.net.wifi.WifiManager;
import android.os.Handler;
import android.os.Looper;
import android.util.DisplayMetrics;
import android.view.Surface;
import android.view.WindowManager;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.security.SecureRandom;
import java.security.cert.X509Certificate;
import java.util.Arrays;
import javax.net.ssl.SSLContext;
import javax.net.ssl.SSLServerSocket;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.TrustManager;
import javax.net.ssl.X509TrustManager;
import org.conscrypt.Conscrypt;
import org.json.JSONArray;
import org.json.JSONObject;

final class Viewer {
    static final int PORT = 47810, VERSION = 2;
    interface Ui {
        void status(String text);
        void code(String peer, String digits);
        void hidePrompt();
        void picture(boolean on);
        void cursor(int x, int y, boolean visible);
        int width();
        int height();
    }

    private final Context ctx;
    private final Ui ui;
    private final Handler main = new Handler(Looper.getMainLooper());
    private Identity self;
    private Peers peers;
    private SSLContext tls;
    private volatile boolean running;
    private ServerSocket tcp;
    private DatagramSocket udp;
    private WifiManager.MulticastLock lock;
    private Session session;
    private Surface surface;
    private long pairBlockedUntil, failedPairs;
    private final SecureRandom rng = new SecureRandom();

    Viewer(Context ctx, Ui ui) { this.ctx = ctx.getApplicationContext(); this.ui = ui; }

    synchronized void start() throws Exception {
        if (running) return;
        if (java.security.Security.getProvider("Conscrypt") == null)
            java.security.Security.insertProviderAt(Conscrypt.newProvider(), 1);
        self = Identity.load(ctx);
        peers = new Peers(ctx);
        tls = SSLContext.getInstance("TLS", "Conscrypt");
        tls.init(new javax.net.ssl.KeyManager[] {self.keyManager()}, new TrustManager[] {trustAll()}, rng);
        WifiManager wm = (WifiManager) ctx.getSystemService(Context.WIFI_SERVICE);
        if (wm != null) {
            lock = wm.createMulticastLock("pontella");
            lock.setReferenceCounted(false);
            lock.acquire();
        }
        tcp = tls.getServerSocketFactory().createServerSocket();
        tcp.setReuseAddress(true);
        tcp.bind(new InetSocketAddress(PORT));
        ((SSLServerSocket) tcp).setNeedClientAuth(true);
        ((SSLServerSocket) tcp).setEnabledProtocols(new String[] {"TLSv1.3"});
        udp = new DatagramSocket(null);
        udp.setReuseAddress(true);
        udp.setBroadcast(true);
        udp.bind(new InetSocketAddress(PORT));
        running = true;
        thread("pontella-tcp", new Runnable() { public void run() { acceptLoop(); } });
        thread("pontella-udp", new Runnable() { public void run() { udpLoop(); } });
        thread("pontella-ann", new Runnable() { public void run() { announceLoop(); } });
        ui.status("Waiting for a computer…");
    }

    synchronized void stop() {
        running = false;
        closeSession("usuario");
        closeQuiet(tcp); closeQuiet(udp);
        if (lock != null && lock.isHeld()) lock.release();
    }

    void confirm(boolean yes) {
        Session s;
        synchronized (this) { s = session; }
        if (s != null) s.confirm(yes);
    }

    synchronized void setSurface(Surface s) {
        surface = s;
        if (session != null) session.decoder.setSurface(s);
    }

    private void acceptLoop() {
        while (running) {
            try {
                Socket raw = tcp.accept();
                final SSLSocket s = (SSLSocket) raw;
                String ip = s.getInetAddress().getHostAddress();
                if (!Wire.local(ip)) { s.close(); continue; }
                thread("pontella-in", new Runnable() { public void run() { incoming(s); } });
            } catch (Exception e) {
                if (!running) return;
            }
        }
    }

    private void incoming(SSLSocket s) {
        try {
            s.setEnabledProtocols(new String[] {"TLSv1.3"});
            s.setNeedClientAuth(true);
            s.startHandshake();
            s.setTcpNoDelay(true);
            X509Certificate peer = (X509Certificate) s.getSession().getPeerCertificates()[0];
            byte[] fp = Wire.sha(peer.getEncoded());
            if (Arrays.equals(fp, self.fingerprint)) { bye(s, "yo-mismo"); return; }
            InputStream in = s.getInputStream();
            OutputStream out = s.getOutputStream();
            s.setSoTimeout(6000);
            Wire.Msg m = Wire.read(in, 16 * 1024);
            if (m.type != 'H') { bye(s, "protocolo"); return; }
            JSONObject h = new JSONObject(new String(m.data, "UTF-8"));
            if (h.optInt("version") != VERSION) { bye(s, "version"); return; }
            if ("canal".equals(h.optString("quiere"))) { channel(s, in, out, fp, h); return; }
            greetAndRun(s, in, out, fp, h);
        } catch (Exception e) {
            closeQuiet(s);
        }
    }

    private void greetAndRun(SSLSocket s, InputStream in, OutputStream out, byte[] fp, JSONObject h) throws Exception {
        String want = h.optString("quiere");
        if (!"sesion".equals(want) && !"emparejar".equals(want)) { bye(s, "protocolo"); return; }
        boolean sess = "sesion".equals(want);
        Peers.Peer known = peers.find(fp);
        if (sess && known == null) { bye(s, "no-emparejado"); return; }
        synchronized (this) {
            if (session != null && session.open && sess && session.pairing && !session.confirmed) session.close("ocupado");
            if (session != null || (!sess && System.currentTimeMillis() < pairBlockedUntil)) { bye(s, "ocupado"); return; }
        }
        String name = Identity.sanitize(h.optString("nombre"));
        if (name.isEmpty()) name = "Unnamed computer";
        String system = h.optString("sistema");
        int port = h.optInt("puerto", PORT);
        Session run = new Session(s, in, out, fp, name, system, port, sess);
        synchronized (this) { session = run; }
        try { run.go(); }
        finally {
            synchronized (this) {
                if (session == run) session = null;
                if (!sess && !run.pairedOk) {
                    failedPairs = Math.min(failedPairs + 1, 7);
                    pairBlockedUntil = System.currentTimeMillis() + Math.min(5000L << (int) (failedPairs - 1), 300000L);
                } else if (run.pairedOk) failedPairs = 0;
            }
            uiHide();
            uiPicture(false);
            if (running) uiStatus("Waiting for a computer…");
        }
    }

    private void channel(SSLSocket s, InputStream in, OutputStream out, byte[] fp, JSONObject h) throws Exception {
        Session ses;
        synchronized (this) { ses = session; }
        if (ses == null || !ses.open || !Arrays.equals(ses.fp, fp)) { bye(s, "no-emparejado"); return; }
        String tipo = h.optString("tipo");
        if ("sonido".equals(tipo)) { sound(s, in, out); return; }
        if (!"video".equals(tipo) || h.optInt("n", -1) != 0) { closeQuiet(s); return; }
        Wire.send(out, 'R', null);
        s.setSoTimeout(0);
        s.setTcpNoDelay(true);
        // Movie frames are larger than a desktop refresh. A small window stalls the
        // computer as soon as the next picture is still arriving.
        try { s.setReceiveBufferSize(512 * 1024); } catch (Exception ignored) {}
        try { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DISPLAY); } catch (Exception ignored) {}
        ses.video = s;
        uiPicture(true);
        uiStatus("");
        java.io.DataInputStream din = in instanceof java.io.DataInputStream ? (java.io.DataInputStream) in : new java.io.DataInputStream(in);
        final java.util.concurrent.LinkedBlockingQueue<byte[]> frames = new java.util.concurrent.LinkedBlockingQueue<byte[]>(12);
        final java.util.concurrent.atomic.AtomicBoolean decoding = new java.util.concurrent.atomic.AtomicBoolean(true);
        final java.util.concurrent.atomic.AtomicBoolean wantKey = new java.util.concurrent.atomic.AtomicBoolean(ses.decoder.needsKeyframe());
        // MediaCodec stays on this thread. The socket thread only reads, so a decode
        // wait cannot fill the TCP window and freeze the next movie frames.
        final Thread decoderThread = new Thread(new Runnable() {
            public void run() {
                try { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DISPLAY); } catch (Exception ignored) {}
                try {
                    while (decoding.get() && running && ses.open) {
                        byte[] data = frames.poll(40, java.util.concurrent.TimeUnit.MILLISECONDS);
                        if (data == null) continue;
                        ses.decoder.setCatchUp(frames.size() > 2);
                        ses.decoder.decode(data[0] != 0, data, 1, data.length - 1);
                        if (ses.decoder.needsKeyframe()) wantKey.set(true);
                    }
                } catch (Exception ignored) {
                } finally {
                    ses.decoder.release();
                }
            }
        }, "pontella-decode");
        decoderThread.start();
        boolean skip = false;
        try {
            while (running && ses.open) {
                if (wantKey.getAndSet(false)) try { Wire.send(out, 'r', null); } catch (Exception ignored) {}
                Wire.Msg m = Wire.read(din, 8 * 1024 * 1024);
                if (m.type == 'p' && m.data.length >= 5) {
                    int x = (m.data[0] & 0xff) | ((m.data[1] & 0xff) << 8);
                    int y = (m.data[2] & 0xff) | ((m.data[3] & 0xff) << 8);
                    if (x >= 32768) x -= 65536;
                    if (y >= 32768) y -= 65536;
                    uiCursor(x, y, m.data[4] != 0);
                } else if (m.type == 'v' && m.data.length > 1) {
                    final boolean key = m.data[0] != 0;
                    if (skip && !key) continue;
                    skip = false;
                    if (!frames.offer(m.data)) {
                        frames.clear();
                        skip = !key;
                        if (key) frames.offer(m.data);
                        wantKey.set(true);
                    }
                }
            }
        } catch (Exception ignored) {
        } finally {
            decoding.set(false);
            decoderThread.interrupt();
            try { decoderThread.join(800); } catch (InterruptedException ignored) {}
            if (ses.video == s) ses.video = null;
            closeQuiet(s);
            if (ses.open) try { Wire.send(ses.out, 'r', null); } catch (Exception ignored) {}
        }
    }

    private void sound(SSLSocket s, InputStream in, OutputStream out) throws Exception {
        Wire.send(out, 'R', null);
        s.setSoTimeout(0);
        s.setTcpNoDelay(true);
        android.media.AudioTrack track = null;
        try {
            int min = android.media.AudioTrack.getMinBufferSize(48000, android.media.AudioFormat.CHANNEL_OUT_STEREO, android.media.AudioFormat.ENCODING_PCM_16BIT);
            // Hold about 180 ms so the sound stays with the picture the decoder is still holding.
            int buf = Math.max(min, 48000 * 4 * 180 / 1000);
            track = new android.media.AudioTrack(android.media.AudioManager.STREAM_MUSIC, 48000, android.media.AudioFormat.CHANNEL_OUT_STEREO, android.media.AudioFormat.ENCODING_PCM_16BIT, buf, android.media.AudioTrack.MODE_STREAM);
            byte[] lead = new byte[48000 * 4 * 180 / 1000];
            track.write(lead, 0, lead.length);
            track.play();
            java.io.DataInputStream din = in instanceof java.io.DataInputStream ? (java.io.DataInputStream) in : new java.io.DataInputStream(in);
            Session ses;
            synchronized (this) { ses = session; }
            while (running && ses != null && ses.open) {
                Wire.Msg m = Wire.read(din, 65536);
                if (m.type == 's' && m.data.length > 0) track.write(m.data, 0, m.data.length);
            }
        } catch (Exception ignored) {
        } finally {
            if (track != null) {
                try { track.pause(); } catch (Exception ignored) {}
                try { track.release(); } catch (Exception ignored) {}
            }
            closeQuiet(s);
        }
    }

    private void udpLoop() {
        byte[] buf = new byte[2048];
        while (running) {
            try {
                DatagramPacket p = new DatagramPacket(buf, buf.length);
                udp.receive(p);
                String ip = p.getAddress().getHostAddress();
                if (!Wire.local(ip)) continue;
                JSONObject o = new JSONObject(new String(p.getData(), 0, p.getLength(), "UTF-8"));
                if (o.optInt("pontella") < 1 || o.optString("id").length() != 16) continue;
                if (self.id().equals(o.optString("id"))) continue;
                if (!o.optBoolean("respuesta")) {
                    byte[] reply = beacon(true);
                    udp.send(new DatagramPacket(reply, reply.length, p.getAddress(), p.getPort()));
                }
            } catch (Exception e) {
                if (!running) return;
            }
        }
    }

    private void announceLoop() {
        while (running) {
            try {
                byte[] d = beacon(false);
                udp.send(new DatagramPacket(d, d.length, InetAddress.getByName("255.255.255.255"), PORT));
            } catch (Exception ignored) {}
            try { Thread.sleep(2000); } catch (InterruptedException e) { return; }
        }
    }

    private byte[] beacon(boolean reply) throws Exception {
        JSONObject o = new JSONObject();
        o.put("pontella", VERSION);
        o.put("id", self.id());
        o.put("nombre", self.name);
        o.put("sistema", "android");
        o.put("puerto", PORT);
        if (reply) o.put("respuesta", true);
        return o.toString().getBytes("UTF-8");
    }

    private void closeSession(String reason) {
        Session s;
        synchronized (this) { s = session; }
        if (s != null) s.close(reason);
    }

    private final class Session {
        final SSLSocket sock;
        final InputStream in;
        final OutputStream out;
        final byte[] fp;
        final String name, system;
        final int port;
        final boolean sess;
        final boolean pairing;
        final Decoder decoder = new Decoder();
        volatile boolean open, confirmed, pairedOk, wantYes, wantNo;
        volatile SSLSocket video;
        byte[] nonce, commitment, remoteNonce;
        boolean localOk, remoteOk;
        long heard, pingAt;

        Session(SSLSocket sock, InputStream in, OutputStream out, byte[] fp, String name, String system, int port, boolean sess) {
            this.sock = sock; this.in = in; this.out = out; this.fp = fp; this.name = name; this.system = system; this.port = port;
            this.sess = sess; this.pairing = !sess;
        }

        void go() throws Exception {
            JSONObject g = new JSONObject();
            g.put("version", VERSION);
            g.put("nombre", self.name);
            g.put("sistema", "android");
            g.put("puerto", PORT);
            Wire.send(out, 'H', g.toString().getBytes("UTF-8"));
            nonce = new byte[32];
            rng.nextBytes(nonce);
            if (sess) {
                uiStatus("“" + name + "” wants to use this screen");
                // Paired computers are accepted so the projector can start without a second tap.
                acceptSession();
                sessionLoop();
                return;
            }
            sock.setSoTimeout(6000);
            Wire.Msg e = Wire.read(in, 16 * 1024);
            if (e.type != 'E' || e.data.length != 32) { close("protocolo"); return; }
            commitment = e.data;
            Wire.send(out, 'N', nonce);
            sock.setSoTimeout(120000);
            Wire.Msg n = Wire.read(in, 16 * 1024);
            if (n.type != 'N' || n.data.length != 32) { close("protocolo"); return; }
            if (!Arrays.equals(Wire.sha("pontella-compromiso".getBytes("UTF-8"), n.data), commitment)) { close("protocolo"); return; }
            remoteNonce = n.data;
            String digits = Wire.code(Wire.sha("pontella-codigo".getBytes("UTF-8"), fp, self.fingerprint, remoteNonce, nonce));
            uiCode(name, digits);
            long until = System.currentTimeMillis() + 120000;
            sock.setSoTimeout(200);
            while (running && !pairedOk && System.currentTimeMillis() < until) {
                if (wantNo) { close("usuario"); return; }
                if (wantYes && !localOk) {
                    localOk = true;
                    Wire.send(out, 'K', null);
                    maybePaired();
                }
                try {
                    Wire.Msg m = Wire.read(in, 16 * 1024);
                    if (m.type == 'X') return;
                    if (m.type == 'K') remoteOk = true;
                    maybePaired();
                } catch (java.net.SocketTimeoutException ignored) {
                } catch (Exception closed) {
                    if (pairedOk) return;
                    throw closed;
                }
            }
            if (!pairedOk) close("caducado");
        }

        synchronized void confirm(boolean yes) {
            if (pairing) {
                // TLS writes stay on the session thread: this KitKat stack drops or resets if the UI thread writes while reading.
                if (yes) wantYes = true; else wantNo = true;
                return;
            }
            if (!yes) close("rechazado");
        }

        synchronized void maybePaired() {
            if (!localOk || !remoteOk || pairedOk) return;
            peers.save(new Peers.Peer(fp, name, system, sock.getInetAddress().getHostAddress(), port));
            pairedOk = true;
            // Closing immediately can drop the last K on this TLS stack, so the computer never stores the pairing.
            thread("pontella-paired", new Runnable() { public void run() {
                try { Thread.sleep(1500); } catch (InterruptedException ignored) {}
                closeQuiet(sock);
            }});
        }

        void acceptSession() throws Exception {
            Peers.Peer known = peers.find(fp);
            if (known == null) { close("no-emparejado"); return; }
            known.name = name; known.address = sock.getInetAddress().getHostAddress(); known.port = port; known.system = system;
            peers.save(known);
            int w = even(ui.width()), h = even(ui.height());
            decoder.setSize(w, h);
            decoder.setSurface(surface);
            Wire.send(out, 'R', null);
            JSONArray mons = new JSONArray();
            JSONObject mon = new JSONObject();
            mon.put("x", 0); mon.put("y", 0); mon.put("w", w); mon.put("h", h);
            mons.put(mon);
            Wire.send(out, 'd', mons.toString().getBytes("UTF-8"));
            open = true;
            heard = pingAt = System.currentTimeMillis();
            uiStatus("Connected. Waiting for the picture…");
        }

        void sessionLoop() throws Exception {
            sock.setSoTimeout(1000);
            while (running && open) {
                long now = System.currentTimeMillis();
                if (now - heard > 5000) { close("cortado"); return; }
                if (now - pingAt >= 1000) {
                    pingAt = now;
                    Wire.send(out, 'P', new byte[8]);
                }
                try {
                    Wire.Msg m = Wire.read(in, 16 * 1024);
                    heard = System.currentTimeMillis();
                    if (m.type == 'X') { open = false; return; }
                    if (m.type == 'P' && m.data.length == 8) Wire.send(out, 'Q', m.data);
                    else if (m.type == 'Q') {}
                    else if (m.type == 'e' || (m.type >= 'a' && m.type <= 'z')) {}
                } catch (java.net.SocketTimeoutException ignored) {}
            }
        }

        synchronized void close(String reason) {
            open = false;
            try { Wire.send(out, 'X', reason.getBytes("UTF-8")); } catch (Exception ignored) {}
            closeQuiet(video);
            closeQuiet(sock);
            decoder.release();
        }
    }

    private static int even(int n) { return n < 2 ? 2 : n & ~1; }

    private static X509TrustManager trustAll() {
        return new X509TrustManager() {
            public void checkClientTrusted(X509Certificate[] c, String a) {}
            public void checkServerTrusted(X509Certificate[] c, String a) {}
            public X509Certificate[] getAcceptedIssuers() { return new X509Certificate[0]; }
        };
    }

    private static void thread(String name, Runnable r) {
        Thread t = new Thread(r, name);
        t.setDaemon(true);
        t.start();
    }

    private static void bye(SSLSocket s, String reason) {
        try { Wire.send(s.getOutputStream(), 'X', reason.getBytes("UTF-8")); } catch (Exception ignored) {}
        closeQuiet(s);
    }

    private static void closeQuiet(Object c) {
        try {
            if (c instanceof Socket) ((Socket) c).close();
            else if (c instanceof ServerSocket) ((ServerSocket) c).close();
            else if (c instanceof DatagramSocket) ((DatagramSocket) c).close();
        } catch (Exception ignored) {}
    }

    private void uiStatus(final String t) { main.post(new Runnable() { public void run() { ui.status(t); } }); }
    private void uiCode(final String p, final String d) { main.post(new Runnable() { public void run() { ui.code(p, d); } }); }
    private void uiHide() { main.post(new Runnable() { public void run() { ui.hidePrompt(); } }); }
    private void uiPicture(final boolean on) { main.post(new Runnable() { public void run() { ui.picture(on); if (!on) ui.cursor(0, 0, false); } }); }
    private void uiCursor(final int x, final int y, final boolean visible) { main.post(new Runnable() { public void run() { ui.cursor(x, y, visible); } }); }
}
