package pontella.viewer;

import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaFormat;
import android.view.Surface;
import java.nio.ByteBuffer;

final class Decoder {
    private MediaCodec codec;
    private ByteBuffer[] inputs;
    private Surface surface;
    private int width, height;
    private boolean needKey = true;
    private boolean catchUp;
    private long lastShown;

    synchronized void setSurface(Surface s) {
        if (surface == s) return;
        // A layout change can hand out a new wrapper for the same window. Keep the
        // running decoder: KitKat often refuses to attach a second codec to it.
        if (s != null && s.isValid() && codec != null) {
            surface = s;
            return;
        }
        release();
        surface = s;
    }

    synchronized boolean needsKeyframe() { return needKey || codec == null; }

    synchronized void setCatchUp(boolean on) { catchUp = on; }

    synchronized void decode(boolean keyframe, byte[] annexB, int off, int len) {
        if (surface == null || annexB == null || len <= 0) return;
        byte[] frame = annexB;
        if (off != 0 || len != annexB.length) {
            frame = new byte[len];
            System.arraycopy(annexB, off, frame, 0, len);
        }
        boolean key = keyframe || hasIdr(frame);
        if (needKey && !key) return;
        try {
            if (codec == null) open();
            // Show one picture per incoming frame. Releasing a burst makes the
            // projector skip a refresh and then hold, which looks like a microcut.
            int shown = drain(0, 1);
            int ix = codec.dequeueInputBuffer(0);
            if (ix < 0) {
                if (shown == 0) shown = drain(4000, 1);
                ix = codec.dequeueInputBuffer(0);
            }
            if (ix < 0) {
                // Unreleased pictures can pin every output buffer and stall input.
                shown += drain(0, Integer.MAX_VALUE);
                ix = codec.dequeueInputBuffer(0);
            }
            if (ix < 0) {
                needKey = true;
                return;
            }
            ByteBuffer in = inputs[ix];
            in.clear();
            if (frame.length > in.capacity()) {
                needKey = true;
                return;
            }
            in.put(frame);
            // A live clock PTS makes this decoder hold frames for display scheduling.
            codec.queueInputBuffer(ix, 0, frame.length, 0, key ? MediaCodec.BUFFER_FLAG_SYNC_FRAME : 0);
            needKey = false;
            if (shown == 0) {
                final long until = System.nanoTime() + 12000000L;
                do {
                    shown += drain(shown == 0 ? 2000 : 0, 1);
                } while (shown == 0 && System.nanoTime() < until);
            }
        } catch (Exception e) {
            release();
            needKey = true;
        }
    }

    synchronized void release() {
        if (codec != null) {
            try { codec.stop(); } catch (Exception ignored) {}
            try { codec.release(); } catch (Exception ignored) {}
            codec = null;
            inputs = null;
        }
        needKey = true;
        lastShown = 0;
    }

    void setSize(int w, int h) { width = w; height = h; }

    // The MStar decoder returns pictures in bursts. Holding each one to a 40 ms
    // clock keeps the projector from showing two refreshes and then a hitch.
    private void show(int out) {
        final long now = System.nanoTime();
        // Thread.sleep on this projector overshoots and the picture queue fills up.
        // Spin only while the decoder is keeping up; if frames are waiting, show now.
        if (!catchUp && lastShown != 0) {
            final long due = lastShown + 40000000L;
            while (System.nanoTime() < due) {
                if (due - System.nanoTime() > 80000000L) break;
            }
        }
        codec.releaseOutputBuffer(out, true);
        lastShown = System.nanoTime();
    }

    private int drain(int timeoutUs) {
        return drain(timeoutUs, Integer.MAX_VALUE);
    }

    private int drain(int timeoutUs, int maxRelease) {
        MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
        int timeout = timeoutUs, got = 0;
        while (got < maxRelease) {
            int out = codec.dequeueOutputBuffer(info, timeout);
            timeout = 0;
            if (out >= 0) {
                show(out);
                got++;
            } else if (out == MediaCodec.INFO_OUTPUT_BUFFERS_CHANGED) {
                codec.getOutputBuffers();
            } else if (out == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                codec.getOutputFormat();
            } else break;
        }
        return got;
    }

    private void open() throws Exception {
        MediaFormat f = MediaFormat.createVideoFormat("video/avc", width > 0 ? width : 1280, height > 0 ? height : 800);
        f.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 2 * 1024 * 1024);
        f.setInteger(MediaFormat.KEY_FRAME_RATE, 60);
        try { f.setInteger("low-latency", 1); } catch (Exception ignored) {}
        String hw = hardwareName();
        Exception last = null;
        String[] names = hw == null ? new String[] {"OMX.google.h264.decoder"} : new String[] {hw, "OMX.google.h264.decoder"};
        for (String name : names) {
            MediaCodec c = null;
            try {
                c = MediaCodec.createByCodecName(name);
                c.configure(f, surface, null, 0);
                c.start();
                codec = c;
                inputs = c.getInputBuffers();
                return;
            } catch (Exception e) {
                last = e;
                if (c != null) try { c.release(); } catch (Exception ignored) {}
            }
        }
        try {
            MediaCodec c = MediaCodec.createDecoderByType("video/avc");
            c.configure(f, surface, null, 0);
            c.start();
            codec = c;
            inputs = c.getInputBuffers();
        } catch (Exception e) {
            throw last != null ? last : e;
        }
    }

    private static String hardwareName() {
        int n = MediaCodecList.getCodecCount();
        for (int i = 0; i < n; i++) {
            MediaCodecInfo info = MediaCodecList.getCodecInfoAt(i);
            if (info.isEncoder()) continue;
            String name = info.getName();
            if (name.startsWith("OMX.google.") || name.startsWith("c2.android.")) continue;
            for (String t : info.getSupportedTypes()) if ("video/avc".equalsIgnoreCase(t)) return name;
        }
        return null;
    }

    private static boolean hasIdr(byte[] d) {
        for (int i = 0; i + 4 < d.length; i++) {
            if (d[i] == 0 && d[i + 1] == 0 && (d[i + 2] == 1 || (d[i + 2] == 0 && d[i + 3] == 1))) {
                int n = d[i + 2] == 1 ? i + 3 : i + 4;
                if (n < d.length && (d[n] & 0x1f) == 5) return true;
            }
        }
        return false;
    }
}
