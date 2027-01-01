// Real speakers and microphone (PipeWire) and camera (V4L2) on Linux
#include "devices.h"
#include <QDir>
#include <QGuiApplication>
#include <QJsonArray>
#include <QPointer>
#include <atomic>
#include <fcntl.h>
#include <functional>
#include <linux/videodev2.h>
#include <pipewire/impl.h>
#include <pipewire/pipewire.h>
#include <poll.h>
#include <spa/param/audio/format-utils.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}

namespace {
// An audio stream on its own thread. "callback" receives the buffer and frame count per channel
class AudioStream
{
public:
    AudioStream(bool playback, uint32_t channels, spa_audio_format f, const char *name, bool echoCancel, std::function<void(void *, uint32_t)> callback) : m_playback(playback), m_stride(channels * (f == SPA_AUDIO_FORMAT_F32_LE ? 4 : 2)), m_callback(std::move(callback))
    {
        pw_init(nullptr, nullptr);
        m_loop = pw_thread_loop_new("pontella-aparato", nullptr);
        m_ctx = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
        // Cancels whatever is playing on the default speakers from the microphone
        if (m_ctx && echoCancel) echoCancel = pw_context_load_module(m_ctx, "libpipewire-module-echo-cancel",
            "{ monitor.mode = true  audio.channels = 1  audio.position = [ MONO ]  capture.props = { node.name = \"pontella_eco_micro\" }  source.props = { node.name = \"pontella_sin_eco\"  node.description = \"Pontella, sin eco\" } }", nullptr);
        m_core = m_ctx ? pw_context_connect(m_ctx, nullptr, 0) : nullptr;
        if (!m_core) { qWarning("audio: cannot talk to PipeWire"); return; }
        if (!playback) qInfo("microphone open, %s", echoCancel ? "echo-cancelled" : "raw");
        auto *p = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, playback ? "Playback" : "Capture", PW_KEY_MEDIA_ROLE, "Communication", PW_KEY_NODE_NAME, name,
            PW_KEY_APP_NAME, "Pontella", PW_KEY_NODE_LATENCY, "480/48000", nullptr);
        if (echoCancel && !playback) pw_properties_set(p, "target.object", "pontella_sin_eco");
        m_s = pw_stream_new(m_core, name, p);
        static const pw_stream_events ev = [] { pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.process = [](void *y) { static_cast<AudioStream *>(y)->process(); }; return e; }();
        pw_stream_add_listener(m_s, &m_hook, &ev, this);
        uint8_t m[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(m, sizeof m);
        spa_audio_info_raw i{};
        i.format = f;
        i.rate = 48000;
        i.channels = channels;
        i.position[0] = channels == 1 ? SPA_AUDIO_CHANNEL_MONO : SPA_AUDIO_CHANNEL_FL;
        if (channels == 2) i.position[1] = SPA_AUDIO_CHANNEL_FR;
        const spa_pod *q[] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &i)};
        if (pw_stream_connect(m_s, playback ? PW_DIRECTION_OUTPUT : PW_DIRECTION_INPUT, PW_ID_ANY, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), q, 1) < 0) qWarning("audio: cannot open %s", name);
        pw_thread_loop_start(m_loop);
    }
    ~AudioStream()
    {
        if (m_loop) pw_thread_loop_stop(m_loop);
        if (m_s) pw_stream_destroy(m_s);
        if (m_core) pw_core_disconnect(m_core);
        if (m_ctx) pw_context_destroy(m_ctx);
        if (m_loop) pw_thread_loop_destroy(m_loop);
    }
private:
    void process()
    {
        auto *b = pw_stream_dequeue_buffer(m_s);
        if (!b) return;
        auto &d = b->buffer->datas[0];
        if (d.data && m_playback) {
            uint32_t n = d.maxsize / m_stride;
#if PW_CHECK_VERSION(0, 3, 50)
            if (b->requested) n = std::min(n, uint32_t(b->requested));
#endif
            m_callback(d.data, n);
            d.chunk->offset = 0;
            d.chunk->stride = int32_t(m_stride);
            d.chunk->size = n * m_stride;
        } else if (d.data && d.chunk->size) {
            const uint32_t o = std::min(d.chunk->offset, d.maxsize);
            m_callback(static_cast<char *>(d.data) + o, std::min(d.chunk->size, d.maxsize - o) / m_stride);
        }
        pw_stream_queue_buffer(m_s, b);
    }
    const bool m_playback;
    const uint32_t m_stride;
    const std::function<void(void *, uint32_t)> m_callback;
    pw_thread_loop *m_loop = nullptr;
    pw_context *m_ctx = nullptr;
    pw_core *m_core = nullptr;
    pw_stream *m_s = nullptr;
    spa_hook m_hook{};
};

class PwSpeakers : public AudioOutput
{
public:
    void play(const QByteArray &pcm) override { m_buf.push(pcm); }
private:
    AudioJitterBuffer m_buf;
    AudioStream m_s{true, 2, SPA_AUDIO_FORMAT_F32_LE, "pontella-suena", false, [this](void *d, uint32_t n) { m_buf.pop(static_cast<float *>(d), int(n)); }};
};

class PwMicrophone : public AudioInput
{
public:
    void setOpen(bool on) override
    {
        if (on == bool(m_s)) return;
        if (!on) { m_s.reset(); return; }
        m_pending.clear();
        m_s = std::make_unique<AudioStream>(false, 1, SPA_AUDIO_FORMAT_S16_LE, "pontella-escucha", true, [this](void *d, uint32_t n) {
            m_pending.append(static_cast<char *>(d), n * 2);
            for (; m_pending.size() >= 1920; m_pending.remove(0, 1920)) QMetaObject::invokeMethod(this, [this, t = m_pending.left(1920)] { if (m_s) Q_EMIT chunk(t); }, Qt::QueuedConnection);
        });
    }
private:
    QByteArray m_pending; // only on the audio thread, while streaming
    std::unique_ptr<AudioStream> m_s;
};

// Names and units match docs/protocol.md; exposure is already in tenths of a millisecond
struct ControlDesc { const char *name; uint32_t id; const char *mode; uint32_t autoId; };
const ControlDesc Controls[] = {{"brightness", V4L2_CID_BRIGHTNESS, nullptr, 0}, {"contrast", V4L2_CID_CONTRAST, nullptr, 0}, {"saturation", V4L2_CID_SATURATION, nullptr, 0}, {"sharpness", V4L2_CID_SHARPNESS, nullptr, 0},
    {"exposureCompensation", V4L2_CID_GAIN, nullptr, 0}, {"colorTemperature", V4L2_CID_WHITE_BALANCE_TEMPERATURE, "whiteBalanceMode", V4L2_CID_AUTO_WHITE_BALANCE},
    {"exposureTime", V4L2_CID_EXPOSURE_ABSOLUTE, "exposureMode", V4L2_CID_EXPOSURE_AUTO}, {"focusDistance", V4L2_CID_FOCUS_ABSOLUTE, "focusMode", V4L2_CID_FOCUS_AUTO}};

int xioctl(int f, unsigned long req, void *a) { int r; do r = ioctl(f, req, a); while (r < 0 && errno == EINTR); return r; }

struct CamEntry { QString path, id, name; };
QList<CamEntry> listCameras()
{
    QList<CamEntry> l;
    for (const auto &n : QDir("/dev").entryList({"video*"}, QDir::System, QDir::Name)) {
        const QString r = "/dev/" + n;
        const int f = ::open(qPrintable(r), O_RDWR | O_NONBLOCK | O_CLOEXEC); // opening it doesn't turn it on
        if (f < 0) continue;
        v4l2_capability c{};
        v4l2_fmtdesc d{};
        d.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        const bool ok = xioctl(f, VIDIOC_QUERYCAP, &c) == 0 && (c.device_caps & V4L2_CAP_VIDEO_CAPTURE) && (c.device_caps & V4L2_CAP_STREAMING) && xioctl(f, VIDIOC_ENUM_FMT, &d) == 0;
        ::close(f);
        const auto name = QString::fromUtf8(reinterpret_cast<char *>(c.card));
        // Never lend Pontella's own virtual camera: would loop
        if (ok && !(!qstrcmp(reinterpret_cast<char *>(c.driver), "v4l2 loopback") && (name == "Pontella" || name.endsWith("(PC)")))) l << CamEntry{r, QString::fromUtf8(reinterpret_cast<char *>(c.bus_info)) + "/" + name, name};
    }
    return l;
}

class V4l2Camera : public Camera
{
public:
    explicit V4l2Camera(const QString &id) : m_id(id) {}
    ~V4l2Camera() override { setActive(false); }
    void setActive(bool on) override
    {
        if (on == bool(m_state)) return;
        if (!on) { m_state->stop = true; m_state.reset(); return; } // without waiting: the next time will be a new thread
        m_state = std::make_shared<RunState>();
        std::thread([v = m_state, id = m_id, self = QPointer<V4l2Camera>(this)] { run(v, id, self); }).detach();
    }
    void applyControls(const QJsonObject &o) override { if (m_state) { const QMutexLocker c(&m_state->mu); m_state->wanted = o; m_state->dirty = true; } }
    void requestKeyframe() override { if (m_state) m_state->keyframe = true; }

private:
    struct RunState {
        std::atomic<bool> stop = false, keyframe = true, dirty = false;
        QMutex mu;
        QJsonObject wanted;
    };
    using Self = QPointer<V4l2Camera>;
    template<class F> static void post(const std::shared_ptr<RunState> &v, F f) { QMetaObject::invokeMethod(qApp, [v, f] { if (!v->stop) f(); }, Qt::QueuedConnection); }
    static bool queryCtrl(int f, uint32_t id, v4l2_queryctrl *q) { *q = {}; q->id = id; return xioctl(f, VIDIOC_QUERYCTRL, q) == 0 && !(q->flags & V4L2_CTRL_FLAG_DISABLED); }
    static int getCtrl(int f, uint32_t id) { v4l2_control c{id, 0}; return xioctl(f, VIDIOC_G_CTRL, &c) == 0 ? c.value : 0; }
    static void setCtrl(int f, uint32_t id, int x) { v4l2_control c{id, x}; xioctl(f, VIDIOC_S_CTRL, &c); }
    static bool isAuto(const ControlDesc &m, int x) { return m.autoId == V4L2_CID_EXPOSURE_AUTO ? x != V4L2_EXPOSURE_MANUAL : x; }
    static void setAuto(int f, const ControlDesc &m, bool on)
    {
        if (m.autoId != V4L2_CID_EXPOSURE_AUTO) { setCtrl(f, m.autoId, on); return; }
        if (!on) { setCtrl(f, m.autoId, V4L2_EXPOSURE_MANUAL); return; }
        setCtrl(f, m.autoId, V4L2_EXPOSURE_AUTO); // almost all only have one of the two
        setCtrl(f, m.autoId, V4L2_EXPOSURE_APERTURE_PRIORITY);
    }
    static QJsonObject readControls(int f)
    {
        QJsonObject caps, values, defaults;
        for (const auto &m : Controls) {
            v4l2_queryctrl q, a;
            if (!queryCtrl(f, m.id, &q)) continue;
            if (q.minimum < q.maximum) {
                caps[m.name] = QJsonObject{{"min", q.minimum}, {"max", q.maximum}, {"step", std::max(1, q.step)}};
                values[m.name] = getCtrl(f, m.id);
                defaults[m.name] = q.default_value;
            }
            if (!m.mode) continue;
            const bool has = queryCtrl(f, m.autoId, &a);
            caps[m.mode] = has ? QJsonArray{"continuous", "manual"} : QJsonArray{"manual"};
            values[m.mode] = has && isAuto(m, getCtrl(f, m.autoId)) ? "continuous" : "manual";
            defaults[m.mode] = has && isAuto(m, a.default_value) ? "continuous" : "manual";
        }
        return {{"capacidades", caps}, {"valores", values}, {"fabrica", defaults}};
    }
    static void writeControls(int f, const QJsonObject &o)
    {
        for (const auto &m : Controls) {
            v4l2_queryctrl q;
            if (!queryCtrl(f, m.id, &q)) continue;
            const auto mode = m.mode ? o[m.mode].toString() : QString();
            if (mode == "continuous") { setAuto(f, m, true); continue; }
            if (mode == "manual") setAuto(f, m, false);
            if (o[m.name].isDouble() && (!m.mode || mode == "manual")) setCtrl(f, m.id, std::clamp(int(std::lround(o[m.name].toDouble())), q.minimum, q.maximum));
        }
    }
    // Closest to 1280x720 at 30 fps
    static bool pickFormat(int f, v4l2_format *out)
    {
        double bestScore = 1e18;
        v4l2_fract bestRate{1, 30};
        for (const uint32_t fmt : {V4L2_PIX_FMT_YUYV, V4L2_PIX_FMT_NV12, V4L2_PIX_FMT_MJPEG}) {
            v4l2_frmsizeenum t{};
            for (t.pixel_format = fmt; xioctl(f, VIDIOC_ENUM_FRAMESIZES, &t) == 0; ++t.index) {
                uint32_t w = 1280, h = 720;
                if (t.type == V4L2_FRMSIZE_TYPE_DISCRETE) { w = t.discrete.width; h = t.discrete.height; }
                else { w = std::clamp(w, t.stepwise.min_width, t.stepwise.max_width); h = std::clamp(h, t.stepwise.min_height, t.stepwise.max_height); }
                v4l2_frmivalenum i{};
                i.pixel_format = fmt;
                i.width = w;
                i.height = h;
                double bestDiff = 1e9;
                v4l2_fract r{1, 30};
                for (; xioctl(f, VIDIOC_ENUM_FRAMEINTERVALS, &i) == 0; ++i.index) {
                    if (i.type != V4L2_FRMIVAL_TYPE_DISCRETE) { bestDiff = 0; r = {1, 30}; break; }
                    if (!i.discrete.numerator) continue;
                    const double x = std::abs(double(i.discrete.denominator) / i.discrete.numerator - 30);
                    if (x < bestDiff) { bestDiff = x; r = i.discrete; }
                }
                if (bestDiff > 1e8) bestDiff = 0; // doesn't report it
                const double q = std::abs(double(w) - 1280) + std::abs(double(h) - 720) + bestDiff * 40;
                if (q < bestScore) { bestScore = q; bestRate = r; out->fmt.pix.width = w; out->fmt.pix.height = h; out->fmt.pix.pixelformat = fmt; }
                if (t.type != V4L2_FRMSIZE_TYPE_DISCRETE) break;
            }
        }
        if (bestScore > 1e17) return false;
        out->type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        out->fmt.pix.field = V4L2_FIELD_ANY;
        if (xioctl(f, VIDIOC_S_FMT, out) < 0) return false;
        v4l2_streamparm p{};
        p.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        p.parm.capture.timeperframe = bestRate;
        xioctl(f, VIDIOC_S_PARM, &p);
        return true;
    }

    static void run(const std::shared_ptr<RunState> &v, const QString &id, const Self &self)
    {
        const auto fail = [&](const char *what) { post(v, [self, q = QString::fromLatin1(what)] { if (self) Q_EMIT self->report({{"error", q}}); }); };
        const auto l = listCameras();
        QString path;
        for (const auto &c : l) if (path.isEmpty() && (id.isEmpty() || c.id == id)) path = c.path;
        const int f = path.isEmpty() ? -1 : ::open(qPrintable(path), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (f < 0) { fail(path.isEmpty() ? "NotFoundError" : errno == EACCES ? "NotAllowedError" : "NotReadableError"); return; }
        struct Buf { void *p = MAP_FAILED; size_t n = 0; } mem[4];
        v4l2_format fmt{};
        v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        bool ok = pickFormat(f, &fmt) && xioctl(f, VIDIOC_REQBUFS, &req) == 0 && req.count >= 2;
        for (uint32_t i = 0; ok && i < std::min(req.count, 4u); ++i) {
            v4l2_buffer b{};
            b.type = req.type;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            ok = xioctl(f, VIDIOC_QUERYBUF, &b) == 0;
            if (ok) mem[i] = {mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, f, b.m.offset), b.length};
            ok = ok && mem[i].p != MAP_FAILED && xioctl(f, VIDIOC_QBUF, &b) == 0;
        }
        ok = ok && xioctl(f, VIDIOC_STREAMON, &type) == 0;
        const int w = int(fmt.fmt.pix.width) & ~1, h = int(fmt.fmt.pix.height) & ~1, stride = int(fmt.fmt.pix.bytesperline);
        if (!ok) fail("NotReadableError");
        else {
            Encoder enc(w, h, 30, 6000000);
            SwsContext *sws = nullptr;
            AVCodecContext *jpg = nullptr;
            AVPacket *pkt = av_packet_alloc();
            AVFrame *pic = av_frame_alloc();
            if (fmt.fmt.pix.pixelformat == V4L2_PIX_FMT_MJPEG) {
                const auto *k = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
                jpg = k ? avcodec_alloc_context3(k) : nullptr;
                if (jpg) { jpg->thread_count = 1; if (avcodec_open2(jpg, k, nullptr) < 0) avcodec_free_context(&jpg); }
            }
            std::vector<uint8_t> nv(size_t(w) * size_t(h) * 3 / 2);
            bool first = true;
            int timeouts = 0;
            while (!v->stop && enc.valid()) {
                pollfd p{f, POLLIN, 0};
                const int r = poll(&p, 1, 500);
                if (v->dirty.exchange(false)) {
                    QJsonObject o;
                    { const QMutexLocker c(&v->mu); o = v->wanted; }
                    writeControls(f, o);
                    post(v, [self, j = readControls(f)] { if (self) Q_EMIT self->report(j); });
                }
                if (r == 0) { if (++timeouts > 10) { fail("NotReadableError"); break; } continue; }
                v4l2_buffer b{};
                b.type = req.type;
                b.memory = V4L2_MEMORY_MMAP;
                if (xioctl(f, VIDIOC_DQBUF, &b) < 0) { if (errno == EAGAIN) continue; fail(errno == ENODEV ? "NotFoundError" : "NotReadableError"); break; }
                timeouts = 0;
                const auto *s = static_cast<const uint8_t *>(mem[b.index].p);
                const uint8_t *in[4] = {s};
                int inStride[4] = {stride};
                AVPixelFormat from = AV_PIX_FMT_YUYV422;
                bool hasFrame = !(b.flags & V4L2_BUF_FLAG_ERROR) && b.bytesused;
                if (fmt.fmt.pix.pixelformat == V4L2_PIX_FMT_NV12) { from = AV_PIX_FMT_NV12; in[1] = s + size_t(stride) * fmt.fmt.pix.height; inStride[1] = stride; hasFrame = hasFrame && b.bytesused >= size_t(stride) * fmt.fmt.pix.height * 3 / 2; }
                else if (fmt.fmt.pix.pixelformat == V4L2_PIX_FMT_MJPEG) {
                    hasFrame = hasFrame && jpg && av_new_packet(pkt, int(b.bytesused)) == 0;
                    if (hasFrame) { memcpy(pkt->data, s, b.bytesused); hasFrame = avcodec_send_packet(jpg, pkt) == 0 && avcodec_receive_frame(jpg, pic) == 0 && pic->width >= w && pic->height >= h; av_packet_unref(pkt); }
                    if (hasFrame) { from = AVPixelFormat(pic->format); for (int i = 0; i < 4; ++i) { in[i] = pic->data[i]; inStride[i] = pic->linesize[i]; } }
                } else hasFrame = hasFrame && b.bytesused >= size_t(stride) * size_t(h);
                if (hasFrame) {
                    uint8_t *out[4] = {nv.data(), nv.data() + size_t(w) * size_t(h)};
                    const int outStride[4] = {w, w};
                    sws = sws_getCachedContext(sws, w, h, from, w, h, AV_PIX_FMT_NV12, SWS_POINT, nullptr, nullptr, nullptr);
                    if (sws) sws_scale(sws, in, inStride, 0, h, out, outStride);
                }
                xioctl(f, VIDIOC_QBUF, &b);
                if (!hasFrame) continue;
                if (std::exchange(first, false)) {
                    auto j = readControls(f);
                    j["nueva"] = true;
                    qInfo("camera: %dx%d, %.4s, %s", w, h, reinterpret_cast<const char *>(&fmt.fmt.pix.pixelformat), qPrintable(enc.name()));
                    post(v, [self, j] { if (self) Q_EMIT self->report(j); });
                }
                for (const auto &t : enc.encodeNv12(nv.data(), w, nv.data() + size_t(w) * size_t(h), w, v->keyframe.exchange(false))) post(v, [self, t] { if (self) Q_EMIT self->frame(t.keyframe, t.data); });
            }
            sws_freeContext(sws);
            avcodec_free_context(&jpg);
            av_packet_free(&pkt);
            av_frame_free(&pic);
            xioctl(f, VIDIOC_STREAMOFF, &type);
        }
        for (auto &m : mem) if (m.p != MAP_FAILED) munmap(m.p, m.n);
        ::close(f);
    }
    const QString m_id;
    std::shared_ptr<RunState> m_state;
};
}

std::unique_ptr<AudioOutput> AudioOutput::create() { return std::make_unique<PwSpeakers>(); }
std::unique_ptr<AudioInput> AudioInput::create() { return std::make_unique<PwMicrophone>(); }
std::unique_ptr<Camera> Camera::create(const QString &id) { return std::make_unique<V4l2Camera>(id); }
QList<Camera::Info> Camera::list() { QList<Info> l; for (const auto &c : listCameras()) l << Info{c.id, c.name}; return l; }
