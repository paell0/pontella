// niri implements Mutter's ScreenCast interface, but not RemoteDesktop or RecordVirtual.
#include "target_linux.h"
#include "video_linux.h"
#include <QDBusConnectionInterface>
#include <QFile>
#include <QGuiApplication>
#include <QTimer>
#include <linux/uinput.h>
#include <unistd.h>

namespace {
const QString cast = "org.gnome.Mutter.ScreenCast";
QDBusConnection bus() { return QDBusConnection::sessionBus(); }

class InputDevice : public QFile
{
public:
    bool create(bool mouse)
    {
        setFileName("/dev/uinput");
        if (!open(WriteOnly | Unbuffered)) return false;
        const int fd = handle();
        if (ioctl(fd, UI_SET_PHYS, "pontella/remote") < 0 || ioctl(fd, UI_SET_EVBIT, EV_KEY) < 0) return false;
        for (int c = mouse ? BTN_LEFT : 1; c <= (mouse ? BTN_TASK : 255); ++c)
            if (ioctl(fd, UI_SET_KEYBIT, c) < 0) return false;
        if (mouse) {
            if (ioctl(fd, UI_SET_EVBIT, EV_REL) < 0) return false;
            for (int c : {REL_X, REL_Y, REL_WHEEL, REL_HWHEEL, REL_WHEEL_HI_RES, REL_HWHEEL_HI_RES})
                if (ioctl(fd, UI_SET_RELBIT, c) < 0) return false;
        }
        uinput_setup setup{};
        setup.id.bustype = BUS_VIRTUAL;
        qstrncpy(setup.name, mouse ? "Pontella mouse" : "Pontella keyboard", sizeof setup.name);
        return ioctl(fd, UI_DEV_SETUP, &setup) == 0 && ioctl(fd, UI_DEV_CREATE) == 0;
    }
    void send(quint16 type, quint16 code, int value)
    {
        const input_event events[] = {{{}, type, code, value}, {{}, EV_SYN, SYN_REPORT, 0}};
        if (write(reinterpret_cast<const char *>(events), sizeof events) != sizeof events) qWarning("uinput: %s", qPrintable(errorString()));
    }
};

class Output : public QObject
{
    Q_OBJECT
public:
    Output(Target *target, int index, QSize size) : m_target(target), m_index(index), m_size(size) {}
    QTimer firstFrame;
    bool active = false;
    std::unique_ptr<PwVideo> video;
public Q_SLOTS:
    void onNode(uint id)
    {
        video = std::make_unique<PwVideo>(id, m_size, true, nullptr, PwVideo::Memory::LinearDmaBuf);
        connect(video.get(), &PwVideo::packet, this, [this](bool key, const QByteArray &data) { firstFrame.stop(); Q_EMIT m_target->packet(m_index, key, data); });
        connect(video.get(), &PwVideo::failed, m_target, &Target::lost);
        if (active) video->setActive(true);
    }
private:
    Target *m_target;
    int m_index;
    QSize m_size;
};

class NiriTarget : public Target
{
    Q_OBJECT
public:
    ~NiriTarget() override { close(); }
    bool hasPermission() override { return access("/dev/uinput", W_OK) == 0; }
    bool open(const QList<Monitor> &monitors, QString *error) override
    {
        close();
        const auto fail = [&](QString message) { *error = message; close(); return false; };
        for (const auto &m : monitors) if (m.name.isEmpty()) return fail(tr("niri can only mirror existing screens. Choose Mirror."));
        if (!m_keyboard.create(false) || !m_mouse.create(true)) return fail(tr("niri needs write access to /dev/uinput for the keyboard and mouse."));
        QDBusInterface service(cast, "/org/gnome/Mutter/ScreenCast", cast, bus());
        const QDBusReply<QDBusObjectPath> session = service.call("CreateSession", QVariantMap{});
        if (!session.isValid()) return fail(session.error().message());
        m_session = std::make_unique<QDBusInterface>(cast, session.value().path(), cast + ".Session", bus());
        bus().connect(cast, m_session->path(), cast + ".Session", "Closed", this, SLOT(onClosed()));
        for (const auto &m : monitors) {
            const QDBusReply<QDBusObjectPath> stream = m_session->call("RecordMonitor", m.name, QVariantMap{{"cursor-mode", 1u}});
            if (!stream.isValid()) return fail(stream.error().message());
            auto &o = m_outputs.emplace_back(new Output(this, int(m_outputs.size()), {m.w, m.h}));
            o->firstFrame.setSingleShot(true);
            connect(&o->firstFrame, &QTimer::timeout, this, [this] { Q_EMIT lost(tr("No video from niri. Check linear DMA-BUF support.")); });
            bus().connect(cast, stream.value().path(), cast + ".Stream", "PipeWireStreamAdded", o.get(), SLOT(onNode(uint)));
        }
        const QDBusReply<void> started = m_session->call("Start");
        if (!started.isValid()) return fail(started.error().message());
        m_inhibit = inhibitSleep();
        return true;
    }
    void close() override
    {
        m_outputs.clear();
        if (m_session) {
            bus().disconnect(cast, m_session->path(), cast + ".Session", "Closed", this, SLOT(onClosed()));
            m_session->call(QDBus::NoBlock, "Stop");
            m_session.reset();
        }
        m_keyboard.close();
        m_mouse.close();
        m_v = m_h = 0;
        m_inhibit = {};
    }
    void startVideo(int n) override { if (auto *o = output(n)) { o->active = true; o->firstFrame.start(10000); if (o->video) o->video->setActive(true); } }
    void stopVideo(int n) override { if (auto *o = output(n)) { o->active = false; o->firstFrame.stop(); if (o->video) o->video->setActive(false); } }
    void setPaused(int n, bool on) override { if (auto *o = output(n); o && o->video) o->video->setPaused(on); }
    void movePointer(int dx, int dy) override
    {
        if (dx) m_mouse.send(EV_REL, REL_X, dx);
        if (dy) m_mouse.send(EV_REL, REL_Y, dy);
    }
    void mouseButton(quint16 code, bool down) override { m_mouse.send(EV_KEY, code, down); }
    void keyEvent(quint16 code, bool down) override { m_keyboard.send(EV_KEY, code, down); }
    void mouseWheel(int v, int h) override
    {
        if (v) m_mouse.send(EV_REL, REL_WHEEL_HI_RES, v);
        if (h) m_mouse.send(EV_REL, REL_HWHEEL_HI_RES, h);
        m_v += v;
        m_h += h;
        if (m_v / 120) m_mouse.send(EV_REL, REL_WHEEL, m_v / 120);
        if (m_h / 120) m_mouse.send(EV_REL, REL_HWHEEL, m_h / 120);
        m_v %= 120;
        m_h %= 120;
    }
    void setControl(bool) override {}
private Q_SLOTS:
    void onClosed() { if (m_session) Q_EMIT lost(tr("niri stopped sharing the screen.")); }
private:
    Output *output(int n) { return size_t(n) < m_outputs.size() ? m_outputs[n].get() : nullptr; }
    std::vector<std::unique_ptr<Output>> m_outputs;
    std::unique_ptr<QDBusInterface> m_session;
    QDBusUnixFileDescriptor m_inhibit;
    InputDevice m_keyboard, m_mouse;
    int m_v = 0, m_h = 0;
};
}

bool Target::mirrorOnly()
{
    auto *i = bus().interface();
    return QGuiApplication::platformName().startsWith("wayland") && qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("niri", Qt::CaseInsensitive)
        && i && i->isServiceRegistered(cast);
}
std::unique_ptr<Target> createNiriTarget() { return std::make_unique<NiriTarget>(); }
#include "target_niri.moc"
