package pontella;

import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaCodecList;
import android.media.MediaFormat;
import android.view.Surface;
import java.nio.ByteBuffer;

final class Decoder {
    private MediaCodec codec;
    private Surface surface;
    private int width, height;
    private boolean needKey = true;

    synchronized void setSurface(Surface s) {
        if (surface == s) return;
        release();
        surface = s;
    }

    synchronized boolean needsKeyframe() { return needKey || codec == null; }

    synchronized void decode(boolean keyframe, byte[] annexB) {
        if (surface == null || annexB == null || annexB.length == 0) return;
        if (needKey && !keyframe && !hasIdr(annexB)) return;
        try {
            if (codec == null) open();
            int ix = codec.dequeueInputBuffer(10000);
            if (ix >= 0) {
                ByteBuffer in = codec.getInputBuffers()[ix];
                in.clear();
                in.put(annexB);
                codec.queueInputBuffer(ix, 0, annexB.length, System.nanoTime() / 1000, keyframe || hasIdr(annexB) ? MediaCodec.BUFFER_FLAG_SYNC_FRAME : 0);
                needKey = false;
            }
            MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
            for (int out = codec.dequeueOutputBuffer(info, 0); out >= 0; out = codec.dequeueOutputBuffer(info, 0))
                codec.releaseOutputBuffer(out, true);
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
        }
        needKey = true;
    }

    private void open() throws Exception {
        MediaFormat f = MediaFormat.createVideoFormat("video/avc", width > 0 ? width : 1280, height > 0 ? height : 800);
        f.setInteger(MediaFormat.KEY_MAX_INPUT_SIZE, 2 * 1024 * 1024);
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
        } catch (Exception e) {
            throw last != null ? last : e;
        }
    }

    void setSize(int w, int h) { width = w; height = h; }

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
