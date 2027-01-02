// Virtual speakers and microphone (PipeWire) and virtual camera (v4l2loopback). Real devices are in devices_linux_lend.cpp.
#include "devices.h"
#include "display.h"
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <algorithm>
#include <fcntl.h>
#include <linux/videodev2.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/param/latency-utils.h>
#include <spa/utils/ringbuffer.h>
#include <sys/ioctl.h>
#include <unistd.h>
extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

namespace {
constexpr uint32_t SampleRate = 48000, Prebuffer = SampleRate * 2 * 40 / 1000; // 40 ms

class PwAudio : public VirtualAudio
{
    Q_DECLARE_TR_FUNCTIONS(PwAudio)
public:
    explicit PwAudio(const QString &dir) : m_marker(dir + "/audio-selected") { pw_init(nullptr, nullptr); }
    ~PwAudio() override
    {
        if (!m_loop) return;
        pw_thread_loop_stop(m_loop);
        if (m_spk) pw_stream_destroy(m_spk);
        if (m_mic) pw_stream_destroy(m_mic);
        if (m_core) pw_core_disconnect(m_core);
        if (m_ctx) pw_context_destroy(m_ctx);
        pw_thread_loop_destroy(m_loop);
    }
    bool open(const QString &peerName) override
    {
        spa_ringbuffer_init(&m_ring);
        m_loop = pw_thread_loop_new("pontella-sonido", nullptr);
        m_ctx = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
        m_core = m_ctx ? pw_context_connect(m_ctx, nullptr, 0) : nullptr;
        if (!m_core) { qWarning("audio: cannot talk to PipeWire"); return false; }
        static const auto events = [](void (*f)(void *), bool mic) { pw_stream_events e{}; e.version = PW_VERSION_STREAM_EVENTS; e.process = f; if (mic) e.state_changed = &PwAudio::onState; return e; };
        static const pw_stream_events es = events(&PwAudio::onSpeaker, false), em = events(&PwAudio::onMic, true);
        const auto makeStream = [this](const char *name, const QString &label, const char *mediaClass, const char *icon, const pw_stream_events *e, spa_hook *h, pw_direction dir, uint32_t channels) {
            const QByteArray text = label.toUtf8();
            auto *s = pw_stream_new(m_core, name, pw_properties_new(PW_KEY_MEDIA_CLASS, mediaClass, PW_KEY_NODE_NAME, name, PW_KEY_NODE_DESCRIPTION, text.constData(), PW_KEY_NODE_NICK, text.constData(),
                PW_KEY_NODE_VIRTUAL, "true", PW_KEY_NODE_NETWORK, "true", PW_KEY_NODE_LATENCY, "480/48000", PW_KEY_DEVICE_ICON_NAME, icon, nullptr));
            pw_stream_add_listener(s, h, e, this);
            uint8_t m[1024];
            spa_pod_builder b = SPA_POD_BUILDER_INIT(m, sizeof m);
            spa_audio_info_raw i{};
            i.format = SPA_AUDIO_FORMAT_S16_LE;
            i.rate = SampleRate;
            i.channels = channels;
            i.position[0] = channels == 1 ? SPA_AUDIO_CHANNEL_MONO : SPA_AUDIO_CHANNEL_FL;
            if (channels == 2) i.position[1] = SPA_AUDIO_CHANNEL_FR;
            const spa_pod *p[] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &i)};
            if (pw_stream_connect(s, dir, PW_ID_ANY, PW_STREAM_FLAG_MAP_BUFFERS, p, 1) < 0) qWarning("audio: cannot create %s", name);
            return s;
        };
        m_spk = makeStream("pontella_altavoces", tr("%1 speakers").arg(peerName), "Audio/Sink", "audio-speakers", &es, &m_spkHook, PW_DIRECTION_INPUT, 2);
        m_mic = makeStream("pontella_micro", tr("%1 microphone").arg(peerName), "Audio/Source", "audio-input-microphone", &em, &m_micHook, PW_DIRECTION_OUTPUT, 1);
        // Plays about 100 ms later than video: report it so players delay video
        uint8_t m[256];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(m, sizeof m);
        spa_latency_info l = SPA_LATENCY_INFO(SPA_DIRECTION_INPUT);
        l.min_ns = l.max_ns = 100 * SPA_NSEC_PER_MSEC;
        const spa_pod *p[] = {spa_latency_build(&b, SPA_PARAM_Latency, &l)};
        pw_stream_update_params(m_spk, p, 1);
        pw_thread_loop_start(m_loop);
        QTimer::singleShot(800, this, [this] { setDefault(); });
        return true;
    }
    void pushVoice(const QByteArray &pcm) override
    {
        if (!m_loop || pcm.size() > qsizetype(Bytes / 2) || pcm.size() % 2) return;
        uint32_t i;
        const int32_t filled = spa_ringbuffer_get_write_index(&m_ring, &i);
        if (filled < 0 || filled + pcm.size() > qsizetype(Bytes)) return;
        spa_ringbuffer_write_data(&m_ring, m_data, Bytes, i % Bytes, pcm.constData(), uint32_t(pcm.size()));
        spa_ringbuffer_write_update(&m_ring, i + uint32_t(pcm.size()));
    }
    bool micInUse() const override { return m_inUse; }

private:
    static void onSpeaker(void *self)
    {
        auto *s = static_cast<PwAudio *>(self);
        auto *b = pw_stream_dequeue_buffer(s->m_spk);
        if (!b) return;
        const auto &d = b->buffer->datas[0];
        if (d.data && d.chunk->size) {
            const uint32_t o = std::min(d.chunk->offset, d.maxsize), n = std::min(d.chunk->size, d.maxsize - o);
            const QByteArray q(static_cast<const char *>(d.data) + o, n);
            QMetaObject::invokeMethod(s, [s, q] { Q_EMIT s->audioOut(q); }, Qt::QueuedConnection);
        }
        pw_stream_queue_buffer(s->m_spk, b);
    }
    static void onMic(void *self)
    {
        auto *s = static_cast<PwAudio *>(self);
        auto *b = pw_stream_dequeue_buffer(s->m_mic);
        if (!b) return;
        auto &d = b->buffer->datas[0];
        if (d.data) {
            uint32_t n = d.maxsize & ~1u, i;
#if PW_CHECK_VERSION(0, 3, 50)
            if (b->requested) n = std::min<uint32_t>(n, uint32_t(b->requested) * 2);
#endif
            int32_t avail = spa_ringbuffer_get_read_index(&s->m_ring, &i);
            if (avail > int32_t(Prebuffer * 4)) { i += uint32_t(avail) - Prebuffer; avail = Prebuffer; } // lag built up: drop
            if (avail >= int32_t(std::max(Prebuffer, n))) s->m_ready = true;
            if (avail < int32_t(n)) s->m_ready = false;
            if (s->m_ready) { spa_ringbuffer_read_data(&s->m_ring, s->m_data, Bytes, i % Bytes, d.data, n); i += n; } else memset(d.data, 0, n);
            spa_ringbuffer_read_update(&s->m_ring, int32_t(i));
            d.chunk->offset = 0;
            d.chunk->stride = 2;
            d.chunk->size = n;
        }
        pw_stream_queue_buffer(s->m_mic, b);
    }
    static void onState(void *self, pw_stream_state, pw_stream_state now, const char *)
    {
        auto *s = static_cast<PwAudio *>(self);
        const bool on = now == PW_STREAM_STATE_STREAMING;
        QMetaObject::invokeMethod(s, [s, on] { if (std::exchange(s->m_inUse, on) != on) Q_EMIT s->micActive(on); }, Qt::QueuedConnection);
    }
    // First time only: afterwards WirePlumber remembers whether the user prefers these or their own
    void setDefault()
    {
        if (QFile::exists(m_marker)) return;
        pw_thread_loop_lock(m_loop);
        const uint32_t a = pw_stream_get_node_id(m_spk), m = pw_stream_get_node_id(m_mic);
        pw_thread_loop_unlock(m_loop);
        if (a == PW_ID_ANY || m == PW_ID_ANY) return;
        if (QProcess::execute("wpctl", {"set-default", QString::number(a)}) == 0 && QProcess::execute("wpctl", {"set-default", QString::number(m)}) == 0) { QFile f(m_marker); (void)f.open(QIODevice::WriteOnly); }
    }
    const QString m_marker;
    pw_thread_loop *m_loop = nullptr;
    pw_context *m_ctx = nullptr;
    pw_core *m_core = nullptr;
    pw_stream *m_spk = nullptr, *m_mic = nullptr;
    spa_hook m_spkHook{}, m_micHook{};
    static constexpr uint32_t Bytes = 1 << 16;
    spa_ringbuffer m_ring{};
    char m_data[Bytes];
    bool m_ready = false, m_inUse = false;
};

constexpr int OutW = 1280, OutH = 720;

// PipeWire only inspects the device when it appears: re-announce it so it offers (or hides) the camera
void announceCamera(const QString &path)
{
    if (const QString p = "/usr/lib/pontella/pontella-camera"; QFile::exists(p)) { QProcess::startDetached(p, {}); return; }
    const auto tell = [f = "/sys/devices/virtual/video4linux/" + QFileInfo(path).fileName() + "/uevent"](const char *what) {
        QFile u(f);
        if (!u.open(QIODevice::WriteOnly | QIODevice::Unbuffered) || u.write(what) < 0) qWarning("camera: cannot announce to PipeWire");
    };
    tell("remove");
    QTimer::singleShot(700, qApp, [tell] { tell("add"); });
}

class V4lCamera : public VirtualCamera
{
    Q_OBJECT
public:
    explicit V4lCamera(const QString &dir) : m_file(dir + "/camera.json")
    {
        connect(&m_watcher, &QTimer::timeout, this, [this] { pollUsers(); });
        connect(&m_filler, &QTimer::timeout, this, [this] { writeBlack(); });
        m_saveTimer.setSingleShot(true);
        m_saveTimer.setInterval(800);
        connect(&m_saveTimer, &QTimer::timeout, this, [this] { save(); });
        QFile f(m_file);
        if (f.open(QIODevice::ReadOnly)) {
            const auto o = QJsonDocument::fromJson(f.readAll()).object(), l = o["local"].toObject();
            m_remote = o["pc"].toObject();
            applyCrop(l);
        }
    }
    ~V4lCamera() override
    {
        if (m_saveTimer.isActive()) save();
        sws_freeContext(m_sws);
        if (m_fd < 0) return;
        ::close(m_fd);
        announceCamera(m_path);
        for (const char *n : ServiceNames) if (m_dbus.removeOne(n)) QDBusConnection::sessionBus().unregisterService(n);
        QDBusConnection::sessionBus().unregisterObject("/Camara");
    }
    bool open() override
    {
        m_path = qEnvironmentVariable("PONTELLA_CAMERA");
        if (m_path.isEmpty()) for (const auto &v : QDir("/sys/devices/virtual/video4linux").entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile f("/sys/devices/virtual/video4linux/" + v + "/name");
            if (!f.open(QIODevice::ReadOnly)) continue;
            const auto n = f.readAll();
            if (n.contains("Pontella") || n.contains("(PC)")) m_path = "/dev/" + v; // "(PC)": the one created by the earlier Puente
        }
        if (m_path.isEmpty()) { qWarning("camera: virtual camera missing (v4l2loopback)"); return false; }
        m_fd = ::open(qPrintable(m_path), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        v4l2_format f{};
        f.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
        auto &x = f.fmt.pix;
        x.width = OutW;
        x.height = OutH;
        x.pixelformat = V4L2_PIX_FMT_YUYV;
        x.field = V4L2_FIELD_NONE;
        x.bytesperline = OutW * 2;
        x.sizeimage = OutW * OutH * 2;
        x.colorspace = V4L2_COLORSPACE_SRGB;
        // v4l2loopback 0.12 (Ubuntu 24.04) doesn't mark itself free on close if only write() was used: work around by opening as writer and closing
        // And it only notices it is free again when queried for capabilities
        const auto setFmt = [&] { auto g = f; v4l2_capability q{}; if (m_fd >= 0) ioctl(m_fd, VIDIOC_QUERYCAP, &q); if (m_fd < 0 || ioctl(m_fd, VIDIOC_S_FMT, &g) < 0) return false; f = g; return true; };
        bool ok = setFmt();
        if (!ok && m_fd >= 0) {
            int out = V4L2_BUF_TYPE_VIDEO_OUTPUT;
            ioctl(m_fd, VIDIOC_STREAMON, &out);
            ::close(m_fd);
            m_fd = ::open(qPrintable(m_path), O_RDWR | O_NONBLOCK | O_CLOEXEC);
            ok = setFmt();
        }
        if (!ok) { qWarning("camera: cannot open %s (%s)", qPrintable(m_path), strerror(errno)); if (m_fd >= 0) ::close(m_fd); m_fd = -1; return false; }
        m_dec = std::make_unique<Decoder>(false); // GPU isn't worth it here: we have to crop and write to RAM
        writeBlack();
        announceCamera(m_path);
        m_filler.start(200); // without frames, applications wouldn't list it
        m_watcher.start(700);
        // For the Camera app
        auto bus = QDBusConnection::sessionBus();
        bus.registerObject("/Camara", "org.tahoe.Puente.Camara", this, QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals);
        for (const char *n : ServiceNames) if (bus.registerService(n)) m_dbus << n;
        Q_EMIT Cambia(Estado());
        return true;
    }
    bool inUse() const override { return m_inUse; }
    void onReport(const QJsonObject &o) override
    {
        if (o.contains("error")) {
            const auto e = o["error"].toString();
            m_error = e == "NotReadableError" ? tr("Another program on the other computer is using it. Close it and try again.") : e == "NotFoundError" ? tr("It is not plugged into the other computer.")
                : e == "NotAllowedError" ? tr("The other computer is blocking it: check the camera permission in its privacy settings.") : tr("Camera error: %1").arg(e);
        } else {
            m_error.clear();
            m_caps = o["capacidades"].toObject();
            m_values = o["valores"].toObject();
            m_defaults = o["fabrica"].toObject();
            if (o["nueva"].toBool() && !m_remote.isEmpty()) Q_EMIT setControls(m_remote); // just turned on: restore how the user left it
        }
        Q_EMIT Cambia(Estado());
    }
    void pushFrame(const QByteArray &h264) override
    {
        if (m_fd < 0 || !m_inUse) return;
        bool error;
        const AVFrame *f = m_dec->decode(h264, &error);
        if (!f || f->format == AV_PIX_FMT_NV12) return;
        m_filler.stop();
        const int fw = int(f->width / m_zoom) & ~1, fh = int(f->height / m_zoom) & ~1;
        const int ox = int((f->width - fw) * m_x) & ~1, oy = int((f->height - fh) * m_y) & ~1;
        const uint8_t *in[4] = {f->data[0] + oy * f->linesize[0] + ox, f->data[1] + oy / 2 * f->linesize[1] + ox / 2, f->data[2] + oy / 2 * f->linesize[2] + ox / 2};
        // Whole and centered, letterboxed if not 16:9
        const double s = std::min(double(OutW) / fw, double(OutH) / fh);
        const int w = int(fw * s) & ~1, h = int(fh * s) & ~1, x = ((OutW - w) / 2) & ~1, y = (OutH - h) / 2;
        m_sws = sws_getCachedContext(m_sws, fw, fh, AVPixelFormat(f->format), w, h, AV_PIX_FMT_YUYV422, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_sws) return;
        if (m_frameSize != QSize(w, h)) { m_frameSize = QSize(w, h); fillBlack(); }
        uint8_t *out[4] = {reinterpret_cast<uint8_t *>(m_yuyv.data()) + y * OutW * 2 + x * 2};
        const int stride[4] = {OutW * 2};
        sws_scale(m_sws, in, f->linesize, 0, fh, out, stride);
        if (m_bw) for (qsizetype i = 1; i < m_yuyv.size(); i += 2) m_yuyv[i] = char(128);
        (void)!::write(m_fd, m_yuyv.constData(), size_t(m_yuyv.size()));
        if (!std::exchange(m_live, true)) Q_EMIT Cambia(Estado());
    }

public Q_SLOTS:
    Q_SCRIPTABLE QString Estado()
    {
        return QString::fromUtf8(QJsonDocument(QJsonObject{{"conectada", m_fd >= 0}, {"dispositivo", m_path}, {"encendida", m_live}, {"error", m_error}, {"capacidades", m_caps}, {"valores", m_values}, {"fabrica", m_defaults}, {"local", localState()}}).toJson(QJsonDocument::Compact));
    }
    Q_SCRIPTABLE void Ajustar(const QString &json)
    {
        const auto o = QJsonDocument::fromJson(json.toUtf8()).object();
        bool pc = false;
        if (o["restablecer"].toBool()) { m_zoom = 1; m_x = m_y = .5; m_bw = false; m_remote = m_defaults; pc = true; }
        applyCrop(o);
        for (auto i = o.begin(); i != o.end(); ++i) if (m_caps.contains(i.key())) { m_remote[i.key()] = m_values[i.key()] = *i; pc = true; }
        if (pc) Q_EMIT setControls(m_remote);
        m_saveTimer.start();
        Q_EMIT Cambia(Estado());
    }
Q_SIGNALS:
    Q_SCRIPTABLE void Cambia(const QString &json);

private:
    static constexpr const char *ServiceNames[] = {"io.github.paell0.Pontella", "org.tahoe.Puente"};
    QJsonObject localState() const { return {{"zoom", m_zoom}, {"x", m_x}, {"y", m_y}, {"byn", m_bw}}; }
    void applyCrop(const QJsonObject &o)
    {
        m_zoom = std::clamp(o["zoom"].toDouble(m_zoom), 1., 4.);
        m_x = std::clamp(o["x"].toDouble(m_x), 0., 1.);
        m_y = std::clamp(o["y"].toDouble(m_y), 0., 1.);
        m_bw = o["byn"].toBool(m_bw);
    }
    void save()
    {
        QSaveFile f(m_file);
        if (f.open(QIODevice::WriteOnly)) { f.write(QJsonDocument(QJsonObject{{"pc", m_remote}, {"local", localState()}}).toJson()); f.commit(); }
    }
    void fillBlack()
    {
        m_yuyv.resize(OutW * OutH * 2);
        for (qsizetype i = 0; i < m_yuyv.size(); i += 2) { m_yuyv[i] = 16; m_yuyv[i + 1] = char(128); }
    }
    void writeBlack() { fillBlack(); if (m_fd >= 0) (void)!::write(m_fd, m_yuyv.constData(), size_t(m_yuyv.size())); }
    void pollUsers()
    {
        bool used = false;
        const QString self = QString::number(getpid());
        for (const auto &p : QDir("/proc").entryList(QDir::Dirs)) {
            if (!p.at(0).isDigit() || p == self) continue;
            for (const auto &f : QDir("/proc/" + p + "/fd").entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot)) if (f.symLinkTarget() == m_path) { used = true; break; }
            if (used) break;
        }
        if (used == m_inUse) return;
        m_inUse = used;
        m_error.clear();
        if (!used) { m_live = false; m_filler.start(200); }
        Q_EMIT Cambia(Estado());
        Q_EMIT needed(used);
    }

    const QString m_file;
    QString m_path, m_error;
    QStringList m_dbus;
    QJsonObject m_caps, m_values, m_defaults, m_remote;
    double m_zoom = 1, m_x = .5, m_y = .5; // cropping happens here: works for any camera and in all applications
    bool m_bw = false, m_live = false, m_inUse = false;
    int m_fd = -1;
    QTimer m_watcher, m_filler, m_saveTimer;
    QByteArray m_yuyv;
    QSize m_frameSize;
    std::unique_ptr<Decoder> m_dec;
    SwsContext *m_sws = nullptr;
};
}

std::unique_ptr<VirtualAudio> VirtualAudio::create(const QString &dir) { return std::make_unique<PwAudio>(dir); }
std::unique_ptr<VirtualCamera> VirtualCamera::create(const QString &dir) { return std::make_unique<V4lCamera>(dir); }
#include "devices_linux.moc"
