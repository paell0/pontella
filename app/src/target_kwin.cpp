// Virtual displays, keyboard and mouse on KDE Plasma (KWin on Wayland).
// KWin only grants permission to the executable listed in its .desktop file (see ../install.sh)
#include "capture.h"
#include "target_linux.h"
#include "wayland-fake-input-client-protocol.h"
#include "wayland-screencast-client-protocol.h"
#ifdef PONTELLA_KPIPEWIRE
#include <PipeWireEncodedStream>
using Video = PipeWireEncodedStream;
#else // before Plasma 6.8, KPipeWire cannot pause: encode like on GNOME
#include "video_linux.h"
using Video = PwVideo;
#endif
#include <QGuiApplication>
#include <QProcess>
#include <QScreen>
#include <QTimer>
#include <algorithm>
#include <cstring>
#include <map>

namespace {
#ifdef PONTELLA_KPIPEWIRE
constexpr uint32_t CastVersion = 6; // the version that reports serial numbers
#else
constexpr uint32_t CastVersion = 5; // a newer version would send events we don't handle here
#endif
class KwinTarget;
struct Slot {
    KwinTarget *owner = nullptr;
    int n = 0;
    Monitor mon;
    zkde_screencast_stream_unstable_v1 *stream = nullptr;
    quint64 serial = 0; // without KPipeWire, the node
    Video *video = nullptr;
    bool active = false;
    bool isMirror() const { return !mon.name.isEmpty(); }
    QString name() const { return isMirror() ? mon.name : kOutputPrefix + QString::number(n + 1); }
};

class KwinTarget : public Target
{
    Q_DECLARE_TR_FUNCTIONS(KwinTarget)
public:
    explicit KwinTarget(const QString &dir) : m_layouts(dir)
    {
        m_arrangeTimer.setSingleShot(true);
        m_arrangeTimer.setInterval(700);
        connect(&m_arrangeTimer, &QTimer::timeout, this, [this] { arrange(); });
        m_changeTimer.setSingleShot(true);
        m_changeTimer.setInterval(500);
        connect(&m_changeTimer, &QTimer::timeout, this, [this] { onGeometryChanged(); });
    }
    ~KwinTarget() override { close(); }
    bool hasPermission() override { return bindProtocols(); }

    bool open(const QList<Monitor> &l, QString *error) override
    {
        close();
        if (!bindProtocols()) { *error = tr("KDE won't let Pontella create displays. It has to be installed, not just opened."); return false; }
        static zkde_screencast_stream_unstable_v1_listener listener{};
        listener.closed = [](void *d, auto *) { auto *y = static_cast<Slot *>(d)->owner; QMetaObject::invokeMethod(y, [y] { if (!y->m_slots.empty()) Q_EMIT y->lost(tr("KDE removed the display.")); }, Qt::QueuedConnection); };
#ifdef PONTELLA_KPIPEWIRE
        listener.created = [](void *, auto *, uint32_t) {};
        listener.failed = [](void *d, auto *, const char *e) { auto *y = static_cast<Slot *>(d)->owner; const auto t = QString::fromUtf8(e); QMetaObject::invokeMethod(y, [y, t] { if (!y->m_slots.empty()) Q_EMIT y->lost(tr("KDE could not create the display: %1").arg(t)); }, Qt::QueuedConnection); };
        listener.serial = [](void *d, auto *, uint32_t a, uint32_t b) { auto *p = static_cast<Slot *>(d); p->serial = quint64(a) << 32 | b; p->owner->startStream(*p); };
#else
        listener.created = [](void *d, auto *, uint32_t node) { auto *p = static_cast<Slot *>(d); p->serial = node; p->owner->startStream(*p); };
#endif
        for (int i = 0; i < l.size(); ++i) {
            auto &p = m_slots.emplace_back(new Slot{.owner = this, .n = i, .mon = l[i]});
            if (p->isMirror()) {
                auto *s = findScreen(*p);
                auto *w = s ? s->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
                if (!w) { *error = tr("Display %1 was not found.").arg(p->name()); m_slots.pop_back(); close(); return false; }
                p->stream = zkde_screencast_unstable_v1_stream_output(m_cast, w->output(), ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_EMBEDDED);
            } else p->stream = zkde_screencast_unstable_v1_stream_virtual_output(m_cast, qPrintable(p->name()), p->mon.w, p->mon.h, wl_fixed_from_int(1), ZKDE_SCREENCAST_UNSTABLE_V1_POINTER_EMBEDDED);
            zkde_screencast_stream_unstable_v1_add_listener(p->stream, &listener, p.get());
        }
        flushWayland();
        m_inhibitFd = inhibitSleep();
        m_here = m_needCenter = false;
        updateFence();
        for (auto &p : m_slots) if (auto *s = p->isMirror() ? findScreen(*p) : nullptr) connect(s, &QScreen::geometryChanged, &m_changeTimer, qOverload<>(&QTimer::start), Qt::UniqueConnection);
        m_attempts = 0;
        m_arrangeTimer.start();
        return true;
    }
    void close() override
    {
        if (m_slots.empty()) return;
        saveLayout();
        m_arrangeTimer.stop();
        for (const auto c : std::exchange(m_keys, {})) org_kde_kwin_fake_input_keyboard_key(m_input, c, 0);
        for (const auto c : std::exchange(m_buttons, {})) org_kde_kwin_fake_input_button(m_input, c, 0);
        for (auto &p : m_slots) { stopStream(*p); zkde_screencast_stream_unstable_v1_close(p->stream); } // "close" already destroys it
        m_slots.clear();
        m_inhibitFd = QDBusUnixFileDescriptor();
        flushWayland();
    }
    void startVideo(int n) override { if (auto *p = slot(n)) { p->active = true; startStream(*p); } }
    void stopVideo(int n) override { if (auto *p = slot(n)) { p->active = false; stopStream(*p); } }
    void setPaused(int n, bool on) override { if (auto *p = slot(n); p && p->video) {
#ifdef PONTELLA_KPIPEWIRE
        p->video->setEncoderPaused(on);
#else
        p->video->setPaused(on);
#endif
    } }

    void movePointer(int dx, int dy) override
    {
        if (m_slots.empty()) return;
        // Video is in pixels while KWin uses scaled coordinates
        const double k = m_slots[0]->isMirror() ? m_scale : 1;
        if (int which; m_fence.active()) {
            const auto p = m_fence.move(dx / k, dy / k, &which);
            org_kde_kwin_fake_input_pointer_motion_absolute(m_input, wl_fixed_from_double(p.x()), wl_fixed_from_double(p.y()));
        } else org_kde_kwin_fake_input_pointer_motion(m_input, wl_fixed_from_double(dx / k), wl_fixed_from_double(dy / k));
        flushWayland();
    }
    void mouseButton(quint16 c, bool pressed) override { if (m_slots.empty()) return; trackHeld(m_buttons, c, pressed); org_kde_kwin_fake_input_button(m_input, c, pressed); flushWayland(); }
    void keyEvent(quint16 c, bool pressed) override { if (m_slots.empty()) return; trackHeld(m_keys, c, pressed); org_kde_kwin_fake_input_keyboard_key(m_input, c, pressed); flushWayland(); }
    void mouseWheel(int v, int h) override
    {
        if (m_slots.empty()) return;
        if (v) org_kde_kwin_fake_input_axis(m_input, 0, wl_fixed_from_double(-v / 12.));
        if (h) org_kde_kwin_fake_input_axis(m_input, 1, wl_fixed_from_double(h / 12.));
        flushWayland();
    }
    // While control is on the other computer, its monitors don't show this one: leaving the pointer there would let the trackpad move an invisible one
    void setControl(bool here) override
    {
        if (m_slots.empty() || m_here == here) return;
        m_here = here;
        centerPointer();
    }

private:
    void centerPointer()
    {
        m_needCenter = false;
        for (auto *s : QGuiApplication::screens()) {
            if (m_here || m_slots[0]->isMirror() ? s != findScreen(*m_slots[0]) : s->name().contains(kOutputPrefix)) continue;
            m_fence.center();
            const QPoint c = s->geometry().center();
            org_kde_kwin_fake_input_pointer_motion_absolute(m_input, wl_fixed_from_int(c.x()), wl_fixed_from_int(c.y()));
            flushWayland();
            return;
        }
        m_needCenter = true; // Qt hasn't seen the new screen yet
    }
    static QScreen *findScreen(const Slot &p)
    {
        for (auto *s : QGuiApplication::screens()) if (p.isMirror() ? s->name() == p.name() : s->name().endsWith(p.name())) return s;
        return nullptr;
    }
    int virtualCount() const { return int(std::count_if(m_slots.begin(), m_slots.end(), [](const auto &p) { return !p->isMirror(); })); }
    // One of the mirrored displays changed resolution or scale
    void onGeometryChanged()
    {
        const auto l = Capture::monitors();
        for (auto &p : m_slots) for (const auto &m : l) if (p->isMirror() && m.name == p->mon.name && (m.w != p->mon.w || m.h != p->mon.h)) { p->mon.w = m.w; p->mon.h = m.h; startStream(*p); }
        updateFence();
    }
    // When mirroring, the pointer never leaves what is visible
    void updateFence()
    {
        m_fence = {};
        if (m_slots.empty() || !m_slots[0]->isMirror()) return;
        QList<QRectF> l;
        for (const auto &p : m_slots) if (auto *s = findScreen(*p)) l << s->geometry();
        if (!l.isEmpty()) m_scale = std::max(.1, m_slots[0]->mon.w / l[0].width());
        if (l.size() < QGuiApplication::screens().size()) m_fence.setBounds(l);
    }
    static wl_display *waylandDisplay()
    {
        auto *n = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        return n ? n->display() : nullptr;
    }
    static void flushWayland() { if (auto *d = waylandDisplay()) wl_display_flush(d); }
    static void trackHeld(QList<quint16> &l, quint16 c, bool pressed) { l.removeAll(c); if (pressed) l << c; }
    Slot *slot(int n) { return n >= 0 && n < int(m_slots.size()) ? m_slots[size_t(n)].get() : nullptr; }

    bool bindProtocols()
    {
        if (m_cast && m_input) return true;
        auto *d = waylandDisplay();
        if (!d) return false;
        static const wl_registry_listener rl = {[](void *self, wl_registry *r, uint32_t id, const char *i, uint32_t v) {
            auto *p = static_cast<KwinTarget *>(self);
            if (!p->m_cast && !std::strcmp(i, zkde_screencast_unstable_v1_interface.name)) p->m_cast = static_cast<zkde_screencast_unstable_v1 *>(wl_registry_bind(r, id, &zkde_screencast_unstable_v1_interface, std::min<uint32_t>(v, CastVersion)));
            if (!p->m_input && !std::strcmp(i, org_kde_kwin_fake_input_interface.name)) p->m_input = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(r, id, &org_kde_kwin_fake_input_interface, std::min<uint32_t>(v, 4)));
        }, [](void *, wl_registry *, uint32_t) {}};
        auto *r = wl_display_get_registry(d);
        wl_registry_add_listener(r, &rl, this);
        wl_display_roundtrip(d);
        wl_registry_destroy(r); // don't call back into this object after it is gone
        if (!m_cast || !m_input) return false;
        org_kde_kwin_fake_input_authenticate(m_input, "Pontella", "Keyboard and mouse from another computer");
        return true;
    }
    void stopStream(Slot &p)
    {
        if (!p.video) return;
        p.video->disconnect(this);
#ifdef PONTELLA_KPIPEWIRE
        p.video->stop();
#else
        p.video->setActive(false);
#endif
        p.video->deleteLater();
        p.video = nullptr;
    }
    void startStream(Slot &p)
    {
        if (!p.serial || !p.active) return;
        stopStream(p);
#ifdef PONTELLA_KPIPEWIRE
        auto *v = p.video = new Video(this);
        v->setObjectSerial(p.serial);
        v->setEncoder(PipeWireBaseEncodedStream::H264Main);
        v->setEncodingPreference(PipeWireBaseEncodedStream::Speed);
        v->setMaxFramerate(119);
        v->setMaxPendingFrames(3);
        v->setQuality(85);
        connect(v, &PipeWireEncodedStream::newPacket, this, [this, n = p.n](const PipeWireEncodedStream::Packet &k) { Q_EMIT packet(n, k.isKeyFrame(), k.data()); });
        connect(v, &PipeWireBaseEncodedStream::errorFound, this, [n = p.n](const QString &e) { qWarning("display %d: %s", n, qPrintable(e)); });
        v->start();
        // KPipeWire only honors the cap if changed at runtime; at its default (exact 60) it drops one in three frames due to rounding
        v->setMaxFramerate(120);
#else
        auto *v = p.video = new Video(quint32(p.serial), {p.mon.w, p.mon.h}, true, this);
        connect(v, &Video::packet, this, [this, n = p.n](bool keyframe, const QByteArray &d) { Q_EMIT packet(n, keyframe, d); });
        connect(v, &Video::failed, this, [n = p.n](const QString &e) { qWarning("display %d: %s", n, qPrintable(e)); });
        v->setActive(true);
#endif
    }

    // Layout: as arranged on the desk; local ones on the left. Repositioning in Settings is remembered.
    QString layoutSig() const { QList<Monitor> l; for (const auto &p : m_slots) l << p->mon; return Layouts::signature(l); }
    void arrange()
    {
        if (m_slots.empty()) return;
        int found = 0;
        const QScreen *local = nullptr;
        for (auto *s : QGuiApplication::screens()) { if (s->name().contains(kOutputPrefix)) ++found; else if (!local) local = s; }
        if (found < virtualCount()) { if (++m_attempts < 12) m_arrangeTimer.start(); return; }
        if (!virtualCount()) { if (m_needCenter) centerPointer(); return; }
        const auto saved = m_layouts.get(layoutSig());
        QStringList args;
        const auto addOut = [&args](const QString &s, int x, int y, int priority) { args << QStringLiteral("output.%1.position.%2,%3").arg(s).arg(x).arg(y) << QStringLiteral("output.%1.priority.%2").arg(s).arg(priority); };
        if (!saved.isEmpty()) {
            for (auto i = saved.begin(); i != saved.end(); ++i) { const auto q = i.value().toObject(); addOut(i.key(), q["x"].toInt(), q["y"].toInt(), q["p"].toInt()); }
        } else if (const auto *mirrorScr = m_slots[0]->isMirror() ? findScreen(*m_slots[0]) : nullptr) {
            QList<Monitor> l;
            QList<QRect> localRects;
            QList<QPair<QString, QPoint>> pos{{mirrorScr->name(), mirrorScr->geometry().topLeft()}};
            for (const auto &p : m_slots) l << p->mon;
            for (auto *s : QGuiApplication::screens()) if (!s->name().contains(kOutputPrefix)) { localRects << s->geometry(); if (s != mirrorScr) pos << qMakePair(s->name(), s->geometry().topLeft()); }
            const auto beside = Layouts::placeBeside(l, mirrorScr->geometry(), localRects);
            for (qsizetype i = 0; i < beside.size(); ++i) pos << qMakePair("Virtual-" + m_slots[size_t(l.size() - beside.size() + i)]->name(), beside[i]);
            QPoint minPt = pos[0].second;
            for (const auto &d : pos) minPt = {std::min(minPt.x(), d.second.x()), std::min(minPt.y(), d.second.y())};
            for (qsizetype i = 0; i < pos.size(); ++i) addOut(pos[i].first, pos[i].second.x() - minPt.x(), pos[i].second.y() - minPt.y(), int(i) + 1);
        } else if (local) {
            const QPoint localPos(-local->size().width(), m_slots[0]->mon.h - local->size().height());
            QPoint minPt = localPos;
            for (const auto &p : m_slots) { minPt.setX(std::min(minPt.x(), p->mon.x)); minPt.setY(std::min(minPt.y(), p->mon.y)); }
            addOut(local->name(), localPos.x() - minPt.x(), localPos.y() - minPt.y(), 1);
            for (const auto &p : m_slots) addOut("Virtual-" + p->name(), p->mon.x - minPt.x(), p->mon.y - minPt.y(), p->n + 2);
        }
        if (!args.isEmpty()) QProcess::startDetached("kscreen-doctor", args);
        QTimer::singleShot(4000, this, [this] { m_arranged = !m_slots.empty(); updateFence(); });
        if (m_needCenter) centerPointer();
    }
    void saveLayout()
    {
        if (!std::exchange(m_arranged, false)) return;
        QProcess q;
        q.start("kscreen-doctor", {"-j"});
        if (!q.waitForFinished(1500)) { qWarning("could not remember display layout: %s", qPrintable(q.errorString())); return; }
        QJsonObject o;
        for (const auto &v : QJsonDocument::fromJson(q.readAllStandardOutput()).object()["outputs"].toArray()) {
            const auto s = v.toObject();
            if (s["enabled"].toBool(true)) // virtual ones omit the field
                o[s["name"].toString()] = QJsonObject{{"x", s["pos"].toObject()["x"]}, {"y", s["pos"].toObject()["y"]}, {"p", s["priority"]}};
        }
        if (o.size() < virtualCount() + 1) return; // incomplete: better keep the previous one
        m_layouts.save(layoutSig(), o);
    }

    const Layouts m_layouts;
    zkde_screencast_unstable_v1 *m_cast = nullptr;
    org_kde_kwin_fake_input *m_input = nullptr;
    std::vector<std::unique_ptr<Slot>> m_slots;
    QList<quint16> m_keys, m_buttons;
    QTimer m_arrangeTimer, m_changeTimer;
    QDBusUnixFileDescriptor m_inhibitFd;
    PointerFence m_fence;
    double m_scale = 1;
    int m_attempts = 0;
    bool m_arranged = false, m_here = false, m_needCenter = false;
};
}

bool hasKwin() { return qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() && qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("KDE"); }
std::unique_ptr<Target> createKwinTarget(const QString &dir) { return std::make_unique<KwinTarget>(dir); }
