#include "session.h"
#include "display.h"
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QProcess>
#include <QScreen>
#ifdef Q_OS_LINUX
#include "target_linux.h"
#endif
#include <QtEndian>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

template<typename T> static T readLe(const QByteArray &b, int i) { return i + int(sizeof(T)) <= b.size() ? qFromLittleEndian<T>(b.constData() + i) : T(0); }
static QByteArray packPair(qint16 a, qint16 b)
{
    QByteArray d(4, 0);
    qToLittleEndian(a, d.data());
    qToLittleEndian(b, d.data() + 2);
    return d;
}
static QByteArray packKey(quint16 c, bool pressed)
{
    QByteArray d(3, 0);
    qToLittleEndian(c, d.data());
    d[2] = pressed;
    return d;
}
static qint16 clamp16(int v) { return qint16(std::clamp(v, -32000, 32000)); }

Session::Session(Network *net, const Parts &p, QObject *parent) : QObject(parent), m_net(net), m_link(net->link()), m_parts(p), m_role(m_link->role()), m_peerFp(m_link->peer().fingerprint), m_mode(m_link->mode())
{
    connect(m_link, &Link::data, this, &Session::onData);
    connect(net, &Network::channel, this, &Session::attachChannel);
    if (p.clipboard) {
        m_files = std::make_unique<FileTransfer>(p.receiveDir);
        m_files->clipboardSeq = [this] { return m_clipboard ? m_clipboard->changes() : 0; };
        connect(m_files.get(), &FileTransfer::readyFiles, this, [this](const QStringList &l) { if (m_clipboard) m_clipboard->setFiles(l); });
    }
    m_localTimer.setSingleShot(true);
    connect(&m_localTimer, &QTimer::timeout, this, &Session::updateRules);
    if (m_role == Role::Lend) QMetaObject::invokeMethod(this, [this] { startLending(); }, Qt::QueuedConnection); // with signals already connected
}

Session::~Session()
{
    m_closing = true;
#ifdef Q_OS_WIN
    if (m_role == Role::Lend) SetThreadExecutionState(ES_CONTINUOUS);
#endif
    if (m_capture) m_capture->stop();
    for (auto &c : m_video) delete c;
    for (auto *c : {&m_audioCh, &m_camCh, &m_clipCh, &m_filesCh}) delete *c;
    qDeleteAll(m_displays);
    if (m_target) m_target->close();
    if (m_parts.fastWifi && m_role == Role::Use) setWifiFast(false);
}

void Session::fail(const QString &reason)
{
    if (std::exchange(m_closing, true)) return;
    Q_EMIT failed(reason);
    if (m_link) m_link->close(Link::CloseReason::Unsupported);
}

// Who is in control. On the using side, its owner: they can block it, and touching their mouse or keyboard blocks the peer
bool Session::isAllowed(char t, quint16 c, bool pressed)
{
    if (t != 'b' && t != 'k') return mouseAllowed();
    auto &held = t == 'k' ? m_heldKeys : m_heldButtons;
    if (!pressed) return held.removeOne(c); // otherwise it was released when the rules changed
    if (!(t == 'k' ? keyboardAllowed() : mouseAllowed())) return false;
    if (!held.contains(c)) held << c;
    return true;
}

void Session::allowInput(bool mouse, bool keyboard)
{
    if (mouse == m_allowMouse && keyboard == m_allowKeyboard) return;
    m_allowMouse = mouse;
    m_allowKeyboard = keyboard;
    updateRules();
}

void Session::updateRules()
{
    const bool lending = m_role == Role::Lend;
    const auto releaseAll = [&](char t, QList<quint16> &held) {
        // Release a chord in reverse order when permission is withdrawn.
        const auto pressed = std::exchange(held, {});
        for (auto it = pressed.crbegin(); it != pressed.crend(); ++it) {
            const auto c = *it;
            if (lending) { if (m_link) m_link->sendSession(t, packKey(c, false)); }
            else if (m_target) { if (t == 'k') m_target->keyEvent(c, false); else m_target->mouseButton(c, false); }
        }
    };
    if (!mouseAllowed()) releaseAll('b', m_heldButtons);
    if (!keyboardAllowed()) releaseAll('k', m_heldKeys);
    if (!lending) {
        if (m_link) m_link->sendSession('c', QByteArray(1, char((mouseAllowed() ? 1 : 0) + (keyboardAllowed() ? 2 : 0))));
        if (m_target && m_remote) m_target->setRemoteInput(true, mouseAllowed());
    }
    Q_EMIT changed();
}

void Session::startLending()
{
    if (!m_link) return;
    m_mons = m_parts.monitors();
    m_capture = m_parts.capture();
    if (m_mons.isEmpty() || !m_capture) { fail(tr("This computer can't lend its monitors yet.")); return; }
    connect(m_capture.get(), &Capture::mouseMoved, this, &Session::onMouseMoved);
    connect(m_capture.get(), &Capture::mouseWheel, this, [this](int v, int h) { if (m_link && isAllowed('w')) m_link->sendSession('w', packPair(clamp16(v), clamp16(h))); });
    connect(m_capture.get(), &Capture::mouseButton, this, [this](quint16 c, bool pressed) { if (m_link && isAllowed('b', c, pressed)) m_link->sendSession('b', packKey(c, pressed)); });
    connect(m_capture.get(), &Capture::keyEvent, this, [this](quint16 c, bool pressed) { if (m_link && isAllowed('k', c, pressed)) m_link->sendSession('k', packKey(c, pressed)); });
    connect(m_capture.get(), &Capture::controlChanged, this, [this](bool remote) {
        m_remote = remote;
        if (m_link) m_link->sendSession('t', QByteArray(1, remote ? 1 : 0));
        // Primary last: it stays on top
        for (qsizetype i = m_displays.size(); i-- > 0;) m_displays[i]->setShown(remote);
        if (remote) for (const int ms : {60, 250, 700}) QTimer::singleShot(ms, this, [this] { if (m_capture) m_capture->hideCursor(); });
        Q_EMIT changed();
    });
    const bool pictureOnly = m_link->peer().system == "android";
    if (!pictureOnly && m_parts.speakers) m_speakers = m_parts.speakers();
    if (!pictureOnly && m_parts.microphone) m_mic = m_parts.microphone();
    if (!pictureOnly && m_parts.camera) m_camera = m_parts.camera();
    if (m_mic) connect(m_mic.get(), &AudioInput::chunk, this, [this](const QByteArray &d) { if (m_audioCh && m_micOn && m_audioCh->pending() < 40000) m_audioCh->send('n', d); });
#ifdef Q_OS_MACOS
    if (m_mic) connect(m_mic.get(), &AudioInput::openFailed, this, [this] {
        m_micOn = false;
        Q_EMIT changed();
        if (m_parts.notify) m_parts.notify("Pontella", tr("Could not open the microphone. Check Microphone access for Pontella."));
    });
    if (m_camera) connect(m_camera.get(), &Camera::report, this, [this](const QJsonObject &o) {
        if (!o.contains("error")) return;
        m_camOn = false;
        Q_EMIT changed();
        if (m_parts.notify && o["error"].toString() == "NotAllowedError")
            m_parts.notify("Pontella", Camera::tr("Could not open the camera. Check Camera access for Pontella."));
    });
#endif
    if (m_camera) {
        connect(m_camera.get(), &Camera::report, this, [this](const QJsonObject &o) { if (m_camCh) m_camCh->send('j', QJsonDocument(o).toJson(QJsonDocument::Compact)); });
        connect(m_camera.get(), &Camera::frame, this, [this](bool keyframe, const QByteArray &d) {
            if (!m_camCh) return;
            // If frames pile up, drop until the next keyframe
            if (m_camCh->pending() > 400000) { m_camDrop = true; return; }
            if (m_camDrop && !keyframe) { m_camera->requestKeyframe(); return; }
            m_camDrop = false;
            m_camCh->send('i', d);
        });
    }
#ifdef Q_OS_WIN
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
#elif defined(Q_OS_LINUX)
    m_awake = AwakeGuard::keep();
#endif
    m_link->sendSession('d', QJsonDocument(Monitor::toJson(m_mons)).toJson(QJsonDocument::Compact));
    // When mirroring, the peer first says how many monitors it will show and at what size
    if (m_mode == Mode::Extend) showMonitors(m_mons);
}

void Session::onMouseMoved(int x, int y)
{
    if (!m_link || !isAllowed('m')) return;
    // Keep pointer speed matching hand movement even if the image is shown larger or smaller
    double k = 1;
    if (const QSize v = m_mode == Mode::Extend || m_displays.isEmpty() ? QSize() : m_displays[0]->videoSize(); !v.isEmpty()) k = double(v.width()) / Monitor::fit(v, {m_mons[0].w, m_mons[0].h}).width();
    m_remX += x * k;
    m_remY += y * k;
    const int a = int(m_remX), b = int(m_remY);
    m_remX -= a;
    m_remY -= b;
    if (a || b) m_link->sendSession('m', packPair(clamp16(a), clamp16(b)));
}

void Session::showMonitors(const QList<Monitor> &remote)
{
    if (!m_displays.isEmpty()) return;
    if (remote.isEmpty() || remote.size() > m_mons.size()) { m_link->close(Link::CloseReason::Protocol); return; }
    m_mons.resize(remote.size()); // any extra ones stay with this computer
    for (int i = 0; i < m_mons.size(); ++i) {
        auto *p = new DisplayWindow(i, m_mons[i], m_parts.hidden);
        m_displays << p;
        if (m_parts.hidden) p->setShown(true);
        connect(p, &DisplayWindow::keyframeNeeded, this, [this, i] { if (m_video[i]) m_video[i]->send('r'); });
    }
    m_capture->setWindows(QList<QWindow *>(m_displays.begin(), m_displays.end()));
    // Until there is something to show, this computer stays with its owner
    connect(m_displays[0], &DisplayWindow::firstFrame, this, [this] {
        if (!m_capture->start(m_mons[0])) { fail(tr("The system won't allow the keyboard and mouse to be used.")); return; }
        m_capture->switchControl(true);
    });
    for (auto &c : m_video) if (c) c->send('r'); // anything that arrived before we had a place to display it is lost
    openChannels();
    Q_EMIT changed();
}

void Session::startUsing(const QList<Monitor> &l)
{
    if (l.isEmpty() || !m_mons.isEmpty()) { m_link->close(Link::CloseReason::Protocol); return; }
    m_mons = l;
    if (m_mode != Mode::Extend) {
        auto local = m_parts.monitors();
        local.removeIf([](const Monitor &m) { return m.name.isEmpty() || m.name.contains("Pontella-") || m.name.startsWith("Meta-"); }); // virtual ones that haven't disappeared yet
        if (local.isEmpty()) { fail(tr("This computer has no active screen to mirror. Try Extend.")); return; }
        if (m_mode == Mode::Mixed) {
            // The rest, positioned next to this one as they were next to the peer's
            const auto &primary = m_mons[0] = local[0];
            for (int i = 1; i < m_mons.size(); ++i) {
                const auto p = Monitor::beside(l[i], {l[0].w, l[0].h}, {0, 0, primary.w, primary.h});
                m_mons[i].x = p.x();
                m_mons[i].y = p.y();
            }
        } else m_mons = local.first(std::min(local.size(), l.size()));
        // If what was being shown is turned off or unplugged, better report it than freeze the image
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { QTimer::singleShot(1500, this, [this] {
            const auto current = m_parts.monitors();
            for (const auto &m : m_mons) if (!m.name.isEmpty() && std::none_of(current.begin(), current.end(), [&](const Monitor &q) { return q.name == m.name; })) { fail(tr("The screen being mirrored was disconnected.")); return; }
        }); });
    }
    m_target = m_parts.target ? m_parts.target() : nullptr;
    if (!m_target) { fail(tr("This computer can't use another one's monitors yet.")); return; }
    const bool pictureOnly = m_link && m_link->peer().system == "android";
    if (pictureOnly) {
        m_target->setCompatibleEncode(true);
        m_allowMouse = m_allowKeyboard = false;
    }
    connect(m_target.get(), &Target::lost, this, &Session::fail);
#ifdef Q_OS_MACOS
    if (!m_parts.hidden) connect(m_target.get(), &Target::systemAudio, this, [this](const QByteArray &d) {
        if (m_audioCh && m_audioCh->pending() < 40000) m_audioCh->send('s', d);
    });
#endif
    connect(m_target.get(), &Target::packet, this, [this, pictureOnly](int n, bool keyframe, const QByteArray &d) {
        auto *c = n >= 0 && n < Monitor::Max ? m_video[n].data() : nullptr;
        if (!c) return;
        c->send('v', QByteArray(1, keyframe ? 1 : 0) + d);
        // If the network can't keep up, pause encoding: better drop frames than build up latency
        // A projector movie frame can be tens of kilobytes. Pausing at 160 KB froze the picture for a beat.
        const qint64 pauseAt = pictureOnly ? 800000 : 400000;
        const qint64 resumeAt = pictureOnly ? 200000 : 60000;
        if (c->pending() < pauseAt || std::exchange(m_paused[n], true)) return;
        m_target->setPaused(n, true);
        auto *t = new QTimer(c);
        connect(t, &QTimer::timeout, this, [this, t, c, n, resumeAt] {
            if (c->pending() > resumeAt) return;
            t->stop();
            t->deleteLater();
            m_paused[n] = false;
            m_target->setPaused(n, false);
        });
        t->start(4);
    });
    QString error;
    if (!m_target->open(m_mons, &error)) { fail(error); return; }
    m_link->sendSession('e', QJsonDocument(Monitor::toJson(m_mons)).toJson(QJsonDocument::Compact));
    if (pictureOnly) connect(m_target.get(), &Target::cursor, this, [this](int x, int y, bool visible) {
        if (!m_video[0]) return;
        QByteArray d(5, 0);
        qToLittleEndian(qint16(x), d.data());
        qToLittleEndian(qint16(y), d.data() + 2);
        d[4] = visible ? 1 : 0;
        m_video[0]->send('p', d);
    });
    m_remote = !pictureOnly;
    if (!pictureOnly && m_parts.localInput) m_localInput = m_parts.localInput();
    if (m_localInput) connect(m_localInput.get(), &LocalInput::used, this, [this] {
        const bool wasActive = localInputActive();
        m_localTimer.start(LocalGraceMs);
        if (!wasActive) updateRules();
    });
    if (m_parts.fastWifi) setWifiFast(true);
    if (m_parts.virtualAudio) m_virtAudio = m_parts.virtualAudio();
    if (!pictureOnly && m_parts.virtualCamera) m_virtCam = m_parts.virtualCamera();
    if (m_virtAudio) {
        connect(m_virtAudio.get(), &VirtualAudio::audioOut, this, [this, pictureOnly](const QByteArray &d) {
            // If the network stalls, better drop a chunk than lag from then on
            // Movie sound on the projector should ride out a short Wi-Fi hitch instead of cutting.
            const qint64 dropAt = pictureOnly ? 200000 : 40000;
            if (m_audioCh && m_audioCh->pending() < dropAt) m_audioCh->send('s', d);
        });
        connect(m_virtAudio.get(), &VirtualAudio::micActive, this, [this](bool on) { m_micOn = on; if (m_audioCh) m_audioCh->send('m', QByteArray(1, on)); Q_EMIT changed(); });
        if (!m_virtAudio->open(m_link->peer().name)) m_virtAudio.reset();
    }
    if (m_virtCam) {
#ifdef Q_OS_MACOS
        connect(m_virtCam.get(), &VirtualCamera::videoFailed, this, [this] { m_cameraFailed = true; Q_EMIT changed(); });
        connect(m_virtCam.get(), &VirtualCamera::needed, this, [this](bool on) { if (on) m_cameraFailed = false; });
#endif
        connect(m_virtCam.get(), &VirtualCamera::needed, this, [this](bool on) { m_camOn = on; if (m_camCh) m_camCh->send('c', QByteArray(1, on)); Q_EMIT changed(); });
        connect(m_virtCam.get(), &VirtualCamera::setControls, this, [this](const QJsonObject &o) { if (m_camCh) m_camCh->send('a', QJsonDocument(o).toJson(QJsonDocument::Compact)); });
        if (!m_virtCam->open()) m_virtCam.reset();
    }
    openChannels();
    Q_EMIT changed();
}

void Session::onData(char t, const QByteArray &d)
{
    if (m_closing) return;
    if (m_role == Role::Lend) { // receives no commands: only what the peer will show and what it allows controlling
        if (t == 'c' && !d.isEmpty()) { m_peerAllows = d[0]; Q_EMIT changed(); }
        if (t == 'e' && m_capture && m_mode != Mode::Extend) showMonitors(Monitor::fromJson(QJsonDocument::fromJson(d).array()));
        return;
    }
    if (t == 'd') { startUsing(Monitor::fromJson(QJsonDocument::fromJson(d).array())); return; }
    if (!m_target) return;
    const auto c = readLe<quint16>(d, 0);
    const bool pressed = d.size() > 2 && d[2];
    switch (t) {
    case 'm': if (isAllowed('m')) m_target->movePointer(readLe<qint16>(d, 0), readLe<qint16>(d, 2)); break;
    case 'w': if (isAllowed('w')) m_target->mouseWheel(readLe<qint16>(d, 0), readLe<qint16>(d, 2)); break;
    case 'b': if (c >= 0x110 && c <= 0x117 && isAllowed('b', c, pressed)) m_target->mouseButton(c, pressed); break;
    case 'k': if (c > 0 && c < 0x100 && isAllowed('k', c, pressed)) m_target->keyEvent(c, pressed); break;
    case 't':
        m_remote = !d.isEmpty() && d[0];
        if (!m_remote || mouseAllowed() || keyboardAllowed()) m_target->setRemoteInput(m_remote, mouseAllowed());
        Q_EMIT changed();
        break;
    default: break;
    }
}

// One connection per stream. Opened by the caller, and reopened if dropped.
void Session::openChannels()
{
    if (m_link->incoming()) return;
    for (int i = 0; i < m_mons.size(); ++i) openChannel("video", i);
    openChannel("sonido", 0);
    if (m_link->peer().system == "android") return;
    openChannel("camara", 0);
    if (m_parts.clipboard) for (const char *t : {"portapapeles", "archivos"}) openChannel(t, 0);
}

void Session::openChannel(const QString &type, int n)
{
    if (!m_link || m_closing || m_link->phase() != Link::Phase::Open) return;
    attachChannel(m_net->openChannel(type, n));
}

void Session::attachChannel(Channel *c)
{
    const QString t = c->type();
    const int n = c->number();
    QPointer<Channel> *slot = t == "video" && n >= 0 && n < m_mons.size() ? &m_video[n] : t == "sonido" ? &m_audioCh : t == "camara" ? &m_camCh : t == "portapapeles" && m_parts.clipboard ? &m_clipCh : t == "archivos" && m_files ? &m_filesCh : nullptr;
    if (m_closing || m_mons.isEmpty() || !slot) { c->deleteLater(); return; }
    if (auto *prev = slot->data()) { prev->disconnect(this); prev->deleteLater(); }
    c->setParent(this);
    *slot = c;
    const bool initiator = !m_link->incoming();
    connect(c, &Channel::closed, this, [this, slot, t, n, initiator, c] {
        *slot = nullptr;
        c->deleteLater();
        if (t == "video") { if (m_target) m_target->stopVideo(n); }
        else if (t == "sonido" && m_mic) { m_mic->setOpen(false); m_micOn = false; Q_EMIT changed(); }
        else if (t == "camara" && m_camera) { m_camera->setActive(false); m_camOn = false; Q_EMIT changed(); }
        else if (t == "archivos") m_files->setChannel(nullptr);
        if (initiator) QTimer::singleShot(t == "video" ? 400 : 1500, this, [this, slot, t, n] { if (!*slot) openChannel(t, n); });
    });
    if (t == "video") attachVideo(c);
    else if (t == "sonido") attachAudio(c);
    else if (t == "camara") attachCamera(c);
    else if (t == "archivos") attachFiles(c);
    else attachClipboard(c);
}

void Session::attachAudio(Channel *c)
{
    connect(c, &Channel::message, this, [this](char t, const QByteArray &d) {
        if (t == 's' && m_speakers && d.size() <= 65536) m_speakers->play(d);
        if (t == 'm' && m_mic && !d.isEmpty()) { m_micOn = d[0]; m_mic->setOpen(m_micOn); Q_EMIT changed(); }
        if (t == 'n' && m_virtAudio) m_virtAudio->pushVoice(d);
    });
    const auto onReady = [this, c] { if (m_virtAudio) c->send('m', QByteArray(1, m_virtAudio->micInUse())); };
    connect(c, &Channel::ready, this, onReady);
    c->start();
    if (m_link->incoming()) onReady();
}

void Session::attachCamera(Channel *c)
{
    connect(c, &Channel::message, this, [this](char t, const QByteArray &d) {
        const auto json = [&d] { return QJsonDocument::fromJson(d).object(); };
        if (t == 'c' && m_camera && !d.isEmpty()) { m_camOn = d[0]; m_camDrop = false; m_camera->setActive(m_camOn); Q_EMIT changed(); }
        if (t == 'a' && m_camera) m_camera->applyControls(json());
        if (t == 'i' && m_virtCam) m_virtCam->pushFrame(d);
        if (t == 'j' && m_virtCam) m_virtCam->onReport(json());
    });
    const auto onReady = [this, c] { if (m_virtCam) c->send('c', QByteArray(1, m_virtCam->inUse())); };
    connect(c, &Channel::ready, this, onReady);
    c->start();
    if (m_link->incoming()) onReady();
}

void Session::attachClipboard(Channel *c)
{
    if (!m_clipboard) {
        m_clipboard = std::make_unique<Clipboard>(m_target ? m_target->clipboardBackend() : m_capture ? m_capture->clipboardBackend() : nullptr);
        connect(m_clipboard.get(), &Clipboard::copied, this, [this](const QByteArray &d) { if (m_clipCh && m_shareClip && m_peerShareClip) m_clipCh->send('p', d); });
        connect(m_clipboard.get(), &Clipboard::files, this, [this](const QStringList &l) { if (m_shareClip && m_peerShareClip) m_files->offer(l); else m_files->clearOffer(); });
        connect(m_clipboard.get(), &Clipboard::otherContent, m_files.get(), &FileTransfer::clearOffer);
        m_clipboard->setMuted(!m_shareClip);
    }
    connect(c, &Channel::message, this, [this](char t, const QByteArray &d) {
        if (t == 'p' && m_shareClip) m_clipboard->receive(d);
        if (t == 't' && !d.isEmpty()) { m_peerShareClip = d[0]; Q_EMIT changed(); }
    });
    // On connect, whatever was already copied on the lending side applies
    const auto onReady = [this, c] {
        c->send('t', QByteArray(1, m_shareClip));
        if (m_role == Role::Lend) m_clipboard->resend();
    };
    connect(c, &Channel::ready, this, onReady);
    c->start();
    if (m_link->incoming()) onReady();
}

void Session::attachFiles(Channel *c)
{
    m_files->setChannel(c, m_link->incoming());
    c->start();
}

void Session::setShareClipboard(bool on)
{
    if (on == m_shareClip || !m_files) return;
    m_shareClip = on;
    if (m_clipboard) m_clipboard->setMuted(!on);
    if (m_clipCh) m_clipCh->send('t', QByteArray(1, on));
    m_files->setEnabled(on);
    Q_EMIT changed();
}

// Wi-Fi power saving adds up to 100 ms of latency. Toggled by a tiny helper with permission only for that (../install-system.sh).
void Session::setWifiFast(bool fast)
{
#ifdef Q_OS_LINUX
    for (const char *p : {"/usr/lib/pontella/pontella-wifi", "/usr/local/bin/pontella-wifi", "/usr/local/bin/tahoe-wifi"})
        if (QFile::exists(p)) { QProcess::startDetached(p, {fast ? "rapido" : "normal"}); return; }
#else
    Q_UNUSED(fast);
#endif
}

void Session::attachVideo(Channel *c)
{
    const int n = c->number();
    // A dropped channel takes its resume timer with it; tell the target directly when reconnecting.
    if (std::exchange(m_paused[n], false) && m_target) m_target->setPaused(n, false);
    const auto start = [this, n] { if (m_target) m_target->startVideo(n); };
    connect(c, &Channel::ready, this, start);
    connect(c, &Channel::message, this, [this, n, start](char t, const QByteArray &d) {
        if (t == 'v' && n < m_displays.size() && d.size() > 1) m_displays[n]->pushFrame(d[0], d.mid(1));
        if (t == 'r') start();
    });
    const bool incoming = m_link && m_link->incoming();
    c->start();
    if (incoming) start();
}
