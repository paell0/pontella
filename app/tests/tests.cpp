#ifdef PONTELLA_KDE
#include "wayland-fake-input-client-protocol.h"
#include <cstring>
#include <wayland-client.h>
#endif
#include "display.h"
#include "notify.h"
#include "language.h"
#include "window.h"
#include "desk.h"
#include "layout.h"
#include "hyprland.h"
#include <QtGlobal>
#include "macos/keys.h"
#ifdef Q_OS_LINUX
#include "video_linux.h"
#ifdef PONTELLA_HYPRLAND
#include "target_linux.h"
#endif
#elif defined(Q_OS_MACOS)
#include "macos/mac.h"
#include <QDialog>
#include <QSet>
#endif
#include <QApplication>
#include <QAction>
#include <cmath>
#include <QClipboard>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QCheckBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QJsonArray>
#include <QProcess>
#include <QRadioButton>
#include <QScreen>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <QMimeData>
#include <QComboBox>
#include <QLineEdit>
#include <QLocalServer>
#include <QProgressBar>
#include <QMenu>
#include <QScopeGuard>
#include <QScrollArea>
#include <QUrl>
#include <QTextStream>
#include <QXmlStreamReader>
#include <QTcpServer>
#include <QNetworkReply>
#include "updater.h"
#include "signature.h"
#include <openssl/evp.h>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "keys_win.h"
#include "video_win.h"
#include "devices.h"
#include "camera_win.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif
extern "C" {
#include <libavutil/frame.h>
}

// Local peer on 127.0.0.1 with a temporary folder
struct PeerSide {
    QTemporaryDir dir;
    Identity self{dir.path()};
    Network net{&self};
    QString code;
    bool requested = false, opened = false, paired = false;
    QList<Link::CloseReason> reasons;
    PeerSide()
    {
        QString e;
        if (!self.prepare(&e) || !net.listen(0, true)) qFatal("%s", qPrintable(e));
        QObject::connect(&net, &Network::code, [this](const QString &n) { code = n; });
        QObject::connect(&net, &Network::requested, [this] { requested = true; });
        QObject::connect(&net, &Network::opened, [this] { opened = true; });
        QObject::connect(&net, &Network::paired, [this] { paired = true; });
        QObject::connect(&net, &Network::closed, [this](Link::CloseReason r) { reasons << r; });
    }
};

// Ed25519 signature over "0.0.2", "prueba" and a checksum of all 1s
static const char *const GoodSig = "834e4c4055050547aa4bd240116329f69938c10d0a657099d7b6c1e29dbde584aec874a2393b6c0072b1566489ce12faec0eafa7f76545028caf1e9882704509";

struct FakeLocalInput : LocalInput {};

// One clipboard per side, even though both run in the same process
struct FakeClipboard : ClipboardBackend {
    std::unique_ptr<QMimeData> data;
    void set(std::unique_ptr<QMimeData> m) override { data = std::move(m); Q_EMIT changed(); }
    void read(std::function<void(const QMimeData *)> done) override { done(data.get()); }
    void setText(const QString &t) { auto m = std::make_unique<QMimeData>(); m->setText(t); set(std::move(m)); }
    void setFiles(const QStringList &l) { QList<QUrl> u; for (const auto &r : l) u << QUrl::fromLocalFile(r); auto m = std::make_unique<QMimeData>(); m->setUrls(u); set(std::move(m)); }
    QStringList paths() const { QStringList l; if (data) for (const auto &u : data->urls()) l << u.toLocalFile(); return l; }
};
struct ClipboardCapture : NullCapture { ClipboardBackend *c; explicit ClipboardCapture(ClipboardBackend *q) : c(q) {} ClipboardBackend *clipboardBackend() override { return c; } };
static bool writeFile(const QString &path, const QByteArray &d) { QDir().mkpath(QFileInfo(path).path()); QFile f(path); return f.open(QIODevice::WriteOnly) && f.write(d) == d.size(); }
static QByteArray readFile(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("missing"); }
// QTRY sleeps between polls; this does not, so we can measure like the real app
template<class F> static bool waitUntil(F f, int ms)
{
    QEventLoop l;
    QTimer t;
    QElapsedTimer q;
    q.start();
    QObject::connect(&t, &QTimer::timeout, [&] { if (f() || q.elapsed() > ms) l.quit(); });
    t.start(30);
    l.exec();
    return f();
}
static int entryCount(const QString &dir) { return int(QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size()); }

struct FakeTarget : Target {
    QStringList *log;
    const bool continuous; // the same frame a hundred times per second
    ClipboardBackend *clip = nullptr;
    ClipboardBackend *clipboardBackend() override { return clip; }
    explicit FakeTarget(QStringList *h, bool s = false) : log(h), continuous(s) {}
    bool hasPermission() override { return true; }
    bool open(const QList<Monitor> &l, QString *e) override { *log << QString("open %1").arg(l.size()); for (const auto &m : l) *log << QString("%1 %2x%3 at %4").arg(m.name.isEmpty() ? "create" : m.name).arg(m.w).arg(m.h).arg(m.x); *e = "refused"; return l[0].w != 666; }
    void close() override { *log << "close"; }
    void startVideo(int n) override
    {
        *log << QString("start %1").arg(n);
        QFile f(QFINDTESTDATA("color.h264"));
        // First frame only: up to the second chunk that starts one
        if (f.open(QIODevice::ReadOnly)) {
            const auto d = f.readAll();
            const auto first = d.left(d.indexOf(QByteArray("\0\0\1\x41", 4)));
            Q_EMIT packet(n, true, first);
            if (continuous) { auto *t = new QTimer(this); connect(t, &QTimer::timeout, this, [this, n, first] { Q_EMIT packet(n, true, first); }); t->start(10); }
        }
    }
    void stopVideo(int n) override { *log << QString("stop %1").arg(n); }
    void setPaused(int n, bool on) override { *log << QString("pause %1 %2").arg(n).arg(on); }
    void movePointer(int x, int y) override { *log << QString("move %1 %2").arg(x).arg(y); }
    void mouseButton(quint16 c, bool on) override { *log << QString("button %1 %2").arg(c).arg(on); }
    void mouseWheel(int v, int h) override { *log << QString("wheel %1 %2").arg(v).arg(h); }
    void keyEvent(quint16 c, bool on) override { *log << QString("key %1 %2").arg(c).arg(on); }
    void setControl(bool a) override { *log << QString("control %1").arg(a); }
};

struct FakeSpeakers : AudioOutput { QByteArray *out; explicit FakeSpeakers(QByteArray *s) : out(s) {} void play(const QByteArray &d) override { *out += d; } };
struct FakeMicrophone : AudioInput { bool open = false; void setOpen(bool on) override { open = on; if (on) Q_EMIT chunk("hello"); } };
struct FakeCamera : Camera {
    bool on = false;
    QJsonObject applied;
    void setActive(bool active) override { on = active; if (active) { Q_EMIT report({{"nueva", true}}); Q_EMIT frame(true, "frame"); } }
    void applyControls(const QJsonObject &o) override { applied = o; }
    void requestKeyframe() override {}
};
struct FakeVirtualAudio : VirtualAudio { bool inUse = false; QByteArray heard; bool open(const QString &) override { return true; } void pushVoice(const QByteArray &d) override { heard += d; } bool micInUse() const override { return inUse; } };
struct FakeVirtualCamera : VirtualCamera { bool used = false; QByteArray seen; QJsonObject info; bool open() override { return true; } void pushFrame(const QByteArray &d) override { seen += d; } void onReport(const QJsonObject &o) override { info = o; } bool inUse() const override { return used; } };

// Simulated devices noticeable on the other side: a tone on the mic and a bright frame on the camera
struct MeterSpeakers : AudioOutput { double sum = 0, count = 0; void play(const QByteArray &d) override { const auto *m = reinterpret_cast<const qint16 *>(d.constData()); for (int i = 0; i < d.size() / 2; ++i) if (m[i]) { sum += double(m[i]) * m[i]; ++count; } } };
struct ToneMicrophone : AudioInput {
    QTimer t;
    int n = 0;
    ToneMicrophone() { t.setTimerType(Qt::PreciseTimer); connect(&t, &QTimer::timeout, this, [this] { QByteArray p(1920, 0); for (int i = 0; i < 960; ++i) reinterpret_cast<qint16 *>(p.data())[i] = qint16(4000 * std::sin(6.283185307 * 500 * (n++) / 48000.)); Q_EMIT chunk(p); }); }
    void setOpen(bool on) override { if (on) t.start(20); else t.stop(); }
};
struct PatternCamera : Camera {
    QTimer t;
    Encoder enc{1280, 720, 30, 4000000};
    int n = 0;
    PatternCamera() { connect(&t, &QTimer::timeout, this, [this] { std::vector<uint8_t> y(1280 * 720, uint8_t(150 + n % 20)), uv(1280 * 360, 128); for (const auto &k : enc.encodeNv12(y.data(), 1280, uv.data(), 1280, n++ == 0)) Q_EMIT frame(k.keyframe, k.data); }); }
    void setActive(bool on) override { n = 0; if (on) { Q_EMIT report({{"nueva", true}, {"capacidades", QJsonObject{{"brightness", QJsonObject{{"min", 0}, {"max", 9}, {"step", 1}}}}}}); t.start(33); } else t.stop(); }
    void applyControls(const QJsonObject &o) override { qInfo("requested controls: %s", QJsonDocument(o).toJson(QJsonDocument::Compact).constData()); }
    void requestKeyframe() override {}
};

static void pairPeers(PeerSide &a, PeerSide &b)
{
    a.net.pair("127.0.0.1", b.net.port());
    QTRY_VERIFY(!a.code.isEmpty() && !b.code.isEmpty());
    QCOMPARE(a.code, b.code);
    a.net.link()->confirmCode();
    b.net.link()->confirmCode();
    QTRY_VERIFY(a.paired && b.paired);
}

class Tests : public QObject
{
    Q_OBJECT
    // Client that speaks the protocol by hand, to misbehave
    struct RawClient {
        QTemporaryDir dir;
        Identity self{dir.path()};
        QSslSocket sock;
        QByteArray rest;
        void connectTo(quint16 port, bool withCert = true)
        {
            QString e;
            QVERIFY(self.prepare(&e));
            auto c = Link::tlsConfig(self);
            if (!withCert) { c.setLocalCertificateChain({}); c.setPrivateKey({}); }
            sock.setSslConfiguration(c);
            QSignalSpy encrypted(&sock, &QSslSocket::encrypted); // without a certificate, the server disconnects right away
            sock.connectToHostEncrypted("127.0.0.1", port);
            QTRY_COMPARE(encrypted.size(), 1);
        }
        void send(char t, const QByteArray &d)
        {
            QByteArray c(5, t);
            qToLittleEndian(quint32(d.size()), c.data() + 1);
            sock.write(c + d);
        }
        QByteArray readAll() { rest += sock.readAll(); return rest; }
    };
    static QByteArray hello(const char *wants) { return QJsonDocument(QJsonObject{{"version", Link::Version}, {"nombre", "bad"}, {"sistema", "linux"}, {"puerto", 1}, {"quiere", wants}, {"papel", "prestar"}}).toJson(); }

#ifdef Q_OS_WIN
    static void pressBothCtrl(bool ordered)
    {
        INPUT i[4]{};
        for (auto &k : i) k.type = INPUT_KEYBOARD;
        i[0].ki = {VK_LCONTROL, 0x1D, 0, 0, 0};
        i[1].ki = {VK_RCONTROL, 0x1D, KEYEVENTF_EXTENDEDKEY, 0, 0};
        if (!ordered) std::swap(i[0], i[1]);
        i[2] = i[0]; i[2].ki.dwFlags |= KEYEVENTF_KEYUP;
        i[3] = i[1]; i[3].ki.dwFlags |= KEYEVENTF_KEYUP;
        SendInput(4, i, sizeof(INPUT));
    }
    static void sendInput(DWORD type, INPUT i) { i.type = type; SendInput(1, &i, sizeof(INPUT)); }
    // Does it draw anything? Some cursors are transparent: paint on black and on white
    static bool hasCursor()
    {
        CURSORINFO c{};
        c.cbSize = sizeof c;
        GetCursorInfo(&c);
        if (!(c.flags & CURSOR_SHOWING) || !c.hCursor) return false;
        HDC p = GetDC(nullptr), d = CreateCompatibleDC(p);
        HBITMAP b = CreateCompatibleBitmap(p, 64, 64);
        const auto old = SelectObject(d, b);
        bool visible = false;
        for (const int bg : {BLACKNESS, WHITENESS}) {
            PatBlt(d, 0, 0, 64, 64, DWORD(bg));
            DrawIconEx(d, 0, 0, c.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
            const COLORREF fill = bg == int(BLACKNESS) ? 0 : 0xffffff;
            for (int i = 0; i < 64 * 64 && !visible; ++i) visible = GetPixel(d, i % 64, i / 64) != fill;
        }
        SelectObject(d, old);
        DeleteObject(b);
        DeleteDC(d);
        ReleaseDC(nullptr, p);
        return visible;
    }
    static QRgb pixelAt(int x, int y) { HDC d = GetDC(nullptr); const COLORREF c = GetPixel(d, x, y); ReleaseDC(nullptr, d); return qRgb(GetRValue(c), GetGValue(c), GetBValue(c)); }
    static bool isRed(QRgb c) { return qAbs(qRed(c) - 0xc0) < 8 && qAbs(qGreen(c) - 0x40) < 8 && qAbs(qBlue(c) - 0x20) < 8; }
    // With visible windows and real hooks. Keystrokes are synthetic and sent only once routed to the other peer.
    void testVisible(Session &s, int seconds)
    {
        const HWND prevWin = GetForegroundWindow();
        POINT cursorPos;
        GetCursorPos(&cursorPos);
        const auto restore = qScopeGuard([&] { s.switchControl(false); QTest::qWait(150); SetForegroundWindow(prevWin); SetCursorPos(cursorPos.x, cursorPos.y); });
        QTRY_VERIFY_WITH_TIMEOUT(s.remoteControl(), 15000);
        const auto l = Capture::monitors().first(s.monitorCount());
        for (int i = 0; i < l.size(); ++i) QTRY_VERIFY2_WITH_TIMEOUT(isRed(pixelAt(l[i].x + l[i].w / 4, l[i].y + l[i].h / 4)), qPrintable(QString("monitor %1: #%2").arg(i + 1).arg(pixelAt(l[i].x + l[i].w / 4, l[i].y + l[i].h / 4) & 0xffffff, 6, 16)), 12000);
        qInfo("all %lld monitors show the peer", (long long)l.size());
        QTRY_VERIFY2(!hasCursor(), "Windows cursor stayed visible");
        qInfo("Windows cursor is hidden");
        for (auto *v : s.displays()) v->stats();
        for (int i = 0; i < seconds * 100; ++i) { INPUT m{}; m.mi.dx = i % 100 < 50 ? 6 : -6; m.mi.dwFlags = MOUSEEVENTF_MOVE; sendInput(INPUT_MOUSE, m); QTest::qWait(10); }
        for (auto *v : s.displays()) { const auto m = v->stats(); qInfo("%s: %d fps, %.1f ms", qPrintable(v->title()), m.frames / qMax(1, seconds), m.ms); }
        QVERIFY(s.remoteControl());
        for (const DWORD f : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) { INPUT m{}; m.mi.dwFlags = f; sendInput(INPUT_MOUSE, m); }
        QTest::qWait(400);
        QVERIFY(s.remoteControl());
        for (const DWORD f : {DWORD(0), DWORD(KEYEVENTF_KEYUP)}) { INPUT k{}; k.ki = {'A', 0x1E, f, 0, 0}; sendInput(INPUT_KEYBOARD, k); }
        { INPUT m{}; m.mi.dwFlags = MOUSEEVENTF_WHEEL; m.mi.mouseData = DWORD(-120); sendInput(INPUT_MOUSE, m); }
        QTest::qWait(300);
        for (int round = 0; round < 3; ++round) {
            pressBothCtrl(round % 2);
            QTRY_VERIFY(!s.remoteControl());
            QTest::qWait(250);
            for (auto *v : s.displays()) QVERIFY(!v->isVisible());
            QVERIFY2(hasCursor(), "Windows cursor did not return");
            pressBothCtrl(!(round % 2));
            QTRY_VERIFY(s.remoteControl());
            for (const auto &m : l) QTRY_VERIFY(isRed(pixelAt(m.x + m.w / 4, m.y + m.h / 4)));
            QTRY_VERIFY2(!hasCursor(), "Windows cursor stayed visible on return");
        }
        qInfo("both Ctrl keys switched peers six times in a row");
        for (const int c : {VK_LCONTROL, VK_RCONTROL, int('A'), VK_LBUTTON}) QVERIFY2(!(GetAsyncKeyState(c) & 0x8000), "a key or button remained pressed");
    }
#else
    // On Wayland no app can type for another: PONTELLA_TYPE is a pipe to a simulated keyboard and mouse (tests/type.py)
    // PONTELLA_TYPE=kwin: on a test KWin, via fake_input
    static void sendKey(int type, int code, int value)
    {
#ifdef PONTELLA_KDE
        if (qEnvironmentVariable("PONTELLA_TYPE") == "kwin") {
            static org_kde_kwin_fake_input *input = nullptr;
            static auto *d = wl_display_connect(nullptr); // separate from Qt's, as if it were another program
            if (!input) {
                static const wl_registry_listener rl = {[](void *, wl_registry *r, uint32_t id, const char *i, uint32_t) { if (!std::strcmp(i, org_kde_kwin_fake_input_interface.name)) input = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(r, id, &org_kde_kwin_fake_input_interface, 4)); }, [](void *, wl_registry *, uint32_t) {}};
                wl_registry_add_listener(wl_display_get_registry(d), &rl, nullptr);
                wl_display_roundtrip(d);
                if (!input) return;
                org_kde_kwin_fake_input_authenticate(input, "Pontella", "tests");
            }
            if (type == 1 && code < 256) org_kde_kwin_fake_input_keyboard_key(input, uint32_t(code), uint32_t(value));
            else if (type == 1) org_kde_kwin_fake_input_button(input, uint32_t(code), uint32_t(value));
            else if (code == 0) org_kde_kwin_fake_input_pointer_motion(input, wl_fixed_from_int(value), 0);
            else org_kde_kwin_fake_input_axis(input, 0, wl_fixed_from_int(-value * 10));
            wl_display_flush(d);
            return;
        }
#endif
        static QFile f(qEnvironmentVariable("PONTELLA_TYPE")); if (!f.isOpen() && !f.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) return; f.write(QByteArray::number(type) + ' ' + QByteArray::number(code) + ' ' + QByteArray::number(value) + '\n');
    }
    static void pressBothCtrl(bool reversed) { const int a = reversed ? 97 : 29, b = reversed ? 29 : 97; for (const auto &[c, v] : {std::pair(a, 1), {b, 1}, {b, 0}, {a, 0}}) { sendKey(1, c, v); QTest::qWait(30); } }
    void testVisible(Session &s, int seconds)
    {
        QVERIFY2(qEnvironmentVariableIsSet("PONTELLA_TYPE"), "missing PONTELLA_TYPE");
        for (const auto &m : Capture::monitors()) qInfo("monitor %s: %dx%d at %d,%d", qPrintable(m.name), m.w, m.h, m.x, m.y);
        const auto restore = qScopeGuard([&] { s.switchControl(false); QTest::qWait(150); });
        QTRY_VERIFY_WITH_TIMEOUT(s.remoteControl(), 15000);
        for (auto *v : s.displays()) {
            QTRY_VERIFY_WITH_TIMEOUT(v->isExposed() && v->stats().size.isValid(), 12000);
            QCOMPARE(v->visibility(), QWindow::FullScreen);
        }
        QTest::qWait(4500); // GNOME's permission prompt: longer than expected without it
        if (!QGuiApplication::focusWindow()) { qInfo("desktop prompt shown; accepting"); for (const int v : {1, 0}) { sendKey(1, 28, v); QTest::qWait(30); } }
        QTRY_VERIFY(QGuiApplication::focusWindow());
        QTest::qWait(1000);
        const auto ms = Capture::monitors();
        for (int i = 0; i < s.displays().size(); ++i) { // when mirroring there may be extra monitors
            const auto *v = s.displays()[i];
            const auto t = QSizeF(v->size()) * v->devicePixelRatio();
            qInfo("%s on %s: %.0fx%.0f px", qPrintable(v->title()), qPrintable(v->screen()->name()), t.width(), t.height());
            QCOMPARE(v->screen()->name(), ms[i].name);
            QVERIFY(qAbs(t.width() - ms[i].w) <= 2 && qAbs(t.height() - ms[i].h) <= 2);
        }
        for (auto *v : s.displays()) v->stats();
        for (int i = 0; i < seconds * 100; ++i) { sendKey(2, 0, i % 100 < 50 ? 6 : -6); QTest::qWait(10); }
        for (auto *v : s.displays()) { const auto m = v->stats(); qInfo("%s: %d fps, %.1f ms, %dx%d x%.2f", qPrintable(v->title()), m.frames / qMax(1, seconds), m.ms, v->width(), v->height(), v->devicePixelRatio()); }
        QVERIFY(s.remoteControl());
        for (const int v : {1, 0}) { sendKey(1, 272, v); QTest::qWait(30); }
        QTest::qWait(400);
        for (const int v : {1, 0}) { sendKey(1, 30, v); QTest::qWait(30); }
        sendKey(2, 8, -1);
        QTest::qWait(400);
        for (const int v : {1, 0}) { sendKey(1, 125, v); QTest::qWait(30); } // the Windows key, which the desktop would normally intercept
        QTest::qWait(500);
        QVERIFY2(s.remoteControl(), "Super key broke out of the peer");
        for (int round = 0; round < 3; ++round) {
            pressBothCtrl(round % 2);
            QTRY_VERIFY(!s.remoteControl());
            QTest::qWait(700);
            QVERIFY2(!s.remoteControl(), "switched back on its own");
            for (auto *v : s.displays()) QVERIFY(!v->isVisible());
            // fake_input doesn't go through the kernel, which is where pontella-dosctrl listens: switch back like the window button
            if (qEnvironmentVariable("PONTELLA_TYPE") == "kwin") s.switchControl(true); else pressBothCtrl(!(round % 2));
            QTRY_VERIFY2(s.remoteControl(), "pontella-dosctrl did not fire");
            for (auto *v : s.displays()) QTRY_VERIFY(v->isExposed());
            QTRY_VERIFY(QGuiApplication::focusWindow());
            QTest::qWait(700);
            QVERIFY2(s.remoteControl(), "switched back on its own");
        }
        qInfo("both Ctrl keys switched peers six times in a row");
    }
#endif

private Q_SLOTS:
    void initTestCase()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_VISIBLE")) return;
        qunsetenv("QT_QTESTLIB_RUNNING"); // with it, Qt draws its own window background while the other thread paints, and Mesa runs out of buffers
        QGuiApplication::setDesktopFileName("io.github.paell0.Pontella"); // GNOME remembers the answer per application
    }
    void identityPersists()
    {
        QTemporaryDir d;
        QString e;
        Identity a(d.path()), b(d.path());
        QVERIFY(a.prepare(&e) && b.prepare(&e));
        QCOMPARE(a.fingerprint().size(), 32);
        QCOMPARE(a.fingerprint(), b.fingerprint());
#ifndef Q_OS_WIN
        QCOMPARE(int(QFile::permissions(d.path() + "/identidad.pem") & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther)), 0);
#endif
    }
    void corruptIdentityNotOverwritten()
    {
        QTemporaryDir d;
        QFile f(d.path() + "/identidad.pem");
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("bad") == 3);
        f.close();
        QString e;
        QVERIFY(!Identity(d.path()).prepare(&e));
        QVERIFY(!e.isEmpty());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("bad"));
    }
    void remoteNames()
    {
        QCOMPARE(Identity::sanitize(QString::fromUtf8(" a\n\u202Eb\x01 ")), QString("ab"));
        QCOMPARE(Identity::sanitize(QString(500, 'x')).size(), 40);
    }
    void pairAndConnect()
    {
        PeerSide a, b;
        pairPeers(a, b);
        QCOMPARE(a.self.peers().size(), 1);
        QCOMPARE(b.self.peers()[0].fingerprint, a.self.fingerprint());
        QCOMPARE(b.self.peers()[0].port, a.net.port());
        // The called peer can also call back
        QSignalSpy ms(&b.net, &Network::latency);
        b.net.connectTo(a.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(a.requested);
        QVERIFY(!a.opened && !b.opened);
        QCOMPARE(a.net.link()->role(), Role::Use);
        a.net.link()->reply(true);
        QTRY_VERIFY(a.opened && b.opened);
        QTRY_VERIFY(ms.size() >= 1);
        b.net.closeLink();
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::User});
        QCOMPARE(b.reasons, QList{Link::CloseReason::User});
        QVERIFY(!a.net.link() && !b.net.link());
    }
    void oneConfirmNotEnough()
    {
        PeerSide a, b;
        a.net.pair("127.0.0.1", b.net.port());
        QTRY_VERIFY(!a.code.isEmpty() && !b.code.isEmpty());
        a.net.link()->confirmCode();
        QTest::qWait(200);
        QVERIFY(!a.paired && !b.paired);
        b.net.closeLink();
        QTRY_COMPARE(a.reasons.size(), 1);
        QVERIFY(a.self.peers().isEmpty() && b.self.peers().isEmpty());
    }
    void reject()
    {
        PeerSide a, b;
        pairPeers(a, b);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(b.requested);
        b.net.link()->reply(false);
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::Rejected});
        QVERIFY(!a.opened && !b.opened);
    }
    void autoAcceptOnlyWhenChosen()
    {
        PeerSide a, b;
        pairPeers(a, b);
        auto e = b.self.peers()[0];
        QVERIFY(!e.autoAccept[0] && !e.autoAccept[1]);
        e.autoAccept[int(Role::Lend)] = true; // let it use my monitors
        b.self.save(e);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(a.opened && b.opened);
        QVERIFY(!b.requested);
        QVERIFY(b.self.autoAccept(a.self.fingerprint(), Role::Lend) && !b.self.autoAccept(a.self.fingerprint(), Role::Use));
        a.net.closeLink();
        QTRY_VERIFY(!b.net.link());
        // Controlling this computer is different: that still asks
        b.opened = false;
        a.net.connectTo(b.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(b.requested);
        QVERIFY(!b.opened);
        // Stored separately, and the blanket permission from earlier versions doesn't carry over
        { Identity other(b.dir.path()); QString x; QVERIFY(other.prepare(&x)); QVERIFY(other.autoAccept(a.self.fingerprint(), Role::Lend) && !other.autoAccept(a.self.fingerprint(), Role::Use)); }
        const QString listFile = b.dir.path() + "/equipos.json";
        auto j = QJsonDocument::fromJson(readFile(listFile)).array();
        auto o = j[0].toObject();
        o["automatico"] = true;
        j[0] = o;
        QVERIFY(writeFile(listFile, QJsonDocument(j).toJson()));
        { Identity other(b.dir.path()); QString x; QVERIFY(other.prepare(&x)); QCOMPARE(other.peers().size(), 1); QVERIFY(!other.peers()[0].autoAccept[0] && !other.peers()[0].autoAccept[1]); }
    }
    // A stranger on the network cannot keep pestering or lock out known peers
    void unpairedRateLimit()
    {
        PeerSide a, b, c;
        pairPeers(a, b);
        b.code.clear();
        c.net.pair("127.0.0.1", b.net.port());
        QTRY_VERIFY(!b.code.isEmpty() && !c.code.isEmpty());
        a.net.connectTo(b.self.fingerprint(), Role::Use); // cuts in front
        QTRY_COMPARE(c.reasons, QList{Link::CloseReason::Busy});
        QTRY_VERIFY(b.requested);
        QCOMPARE(b.net.link()->peer().fingerprint, a.self.fingerprint());
        a.net.closeLink();
        QTRY_VERIFY(!b.net.link());
        b.code.clear();
        c.net.pair("127.0.0.1", b.net.port()); // and must wait before trying again
        QTRY_COMPARE(c.reasons.size(), 2);
        QCOMPARE(c.reasons[1], Link::CloseReason::Busy);
        QVERIFY(b.code.isEmpty());
        const auto left = b.net.m_pairBackoff.remainingTime();
        QVERIFY(left > 0 && left <= 5000);
        b.net.m_pairBackoff.setRemainingTime(0);
        c.net.pair("127.0.0.1", b.net.port());
        QTRY_VERIFY(!b.code.isEmpty());
        c.net.closeLink();
        QTRY_VERIFY(!b.net.link());
        QVERIFY(b.net.m_pairBackoff.remainingTime() > 5000); // longer each time
        // Calling from here is always allowed
        b.code.clear();
        b.net.pair("127.0.0.1", c.net.port());
        QTRY_VERIFY(!b.code.isEmpty());
    }
    void localNetworkOnly()
    {
        for (const char *d : {"127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.0.7", "169.254.3.4", "100.64.0.1", "100.127.9.9", "::ffff:192.168.1.2"}) QVERIFY2(Network::isLocal(QHostAddress(d)), d);
        for (const char *d : {"8.8.8.8", "172.32.0.1", "172.15.0.1", "192.169.0.1", "100.128.0.1", "100.63.0.1", "2001:db8::1", "0.0.0.0", ""}) QVERIFY2(!Network::isLocal(QHostAddress(d)), d);
    }
    void forgottenRejected()
    {
        PeerSide a, b;
        pairPeers(a, b);
        b.self.forget(a.self.fingerprint());
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::Unpaired});
        QVERIFY(!b.requested);
    }
    void wrongPeerAtAddress()
    {
        PeerSide a, b, c;
        pairPeers(a, b);
        auto e = a.self.peers()[0];
        e.port = c.net.port();
        a.self.save(e);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::WrongPeer});
        QVERIFY(!c.requested && !a.opened);
    }
    void rejectSelf()
    {
        PeerSide a;
        a.net.pair("127.0.0.1", a.net.port());
        QTRY_VERIFY(a.reasons.contains(Link::CloseReason::Self));
        QVERIFY(a.code.isEmpty());
    }
    void noAnswer()
    {
        PeerSide a;
        a.net.pair("127.0.0.1", 1);
        QTRY_COMPARE_WITH_TIMEOUT(a.reasons.size(), 1, 8000);
        QVERIFY(!a.net.link());
    }
    void busy()
    {
        PeerSide a, b, c;
        a.net.pair("127.0.0.1", b.net.port());
        QTRY_VERIFY(!b.code.isEmpty());
        c.net.pair("127.0.0.1", b.net.port());
        QTRY_COMPARE(c.reasons, QList{Link::CloseReason::Busy});
        QVERIFY(b.net.link());
        QCOMPARE(b.net.link()->peer().fingerprint, a.self.fingerprint());
    }
    void unknownCannotOpenSession()
    {
        PeerSide b;
        RawClient x;
        x.connectTo(b.net.port());
        x.send('H', hello("sesion"));
        QTRY_VERIFY(x.readAll().contains("no-emparejado"));
        QVERIFY(!b.requested && !b.net.link());
    }
    void noCertRejected()
    {
        PeerSide b;
        RawClient x;
        x.connectTo(b.net.port(), false);
        x.send('H', hello("emparejar"));
        QTRY_VERIFY(x.sock.state() == QAbstractSocket::UnconnectedState);
        QVERIFY(b.code.isEmpty() && !b.net.link());
    }
    void changedNonceRejected()
    {
        PeerSide b;
        RawClient x;
        x.connectTo(b.net.port());
        x.send('H', hello("emparejar"));
        x.send('E', QByteArray(32, 'a'));
        x.send('N', QByteArray(32, 'b')); // not the committed one
        QTRY_VERIFY(x.readAll().contains("protocolo"));
        QVERIFY(b.code.isEmpty());
        QCOMPARE(b.reasons, QList{Link::CloseReason::Protocol});
    }
    void earlyConfirmRejected()
    {
        PeerSide b;
        RawClient x;
        x.connectTo(b.net.port());
        x.send('H', hello("emparejar"));
        x.send('K', {});
        QTRY_VERIFY(x.readAll().contains("protocolo"));
        QVERIFY(b.self.peers().isEmpty());
    }
    void oversizedMessageRejected()
    {
        PeerSide b;
        RawClient x;
        x.connectTo(b.net.port());
        x.sock.write(QByteArray("H\xff\xff\xff\x7f", 5));
        QTRY_VERIFY(x.readAll().contains("protocolo"));
    }
    void silentClientsDoNotBlock()
    {
        PeerSide a, b;
        std::vector<std::unique_ptr<RawClient>> l;
        for (int i = 0; i < 5; ++i) { l.push_back(std::make_unique<RawClient>()); l.back()->connectTo(b.net.port()); }
        a.net.pair("127.0.0.1", b.net.port());
        QTRY_VERIFY(!b.code.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(b.net.m_pendingHellos == 0, 9000);
        QVERIFY(b.net.link());
    }
    void beacons()
    {
        PeerSide a, b;
        const auto packet = [](const QString &id, const QString &n, int p) { return QJsonDocument(QJsonObject{{"pontella", 1}, {"id", id}, {"nombre", n}, {"sistema", "linux"}, {"puerto", p}}).toJson(); };
        const QHostAddress from("192.168.1.9");
        a.net.record("garbage", from);
        a.net.record(packet(Network::idOf(a.self.fingerprint()), "me", 5), from);
        a.net.record(packet("0123456789abcdef", "x", 70000), from);
        QVERIFY(a.net.discovered().isEmpty());
        a.net.record(packet(Network::idOf(b.self.fingerprint()), "b", 5), from);
        QVERIFY(a.net.findDiscovered(b.self.fingerprint()));
        QVERIFY(a.net.record(b.net.beacon(false), from));
        QVERIFY(!a.net.record(b.net.beacon(true), from)); // never reply to a reply
        a.net.record(packet(Network::idOf(b.self.fingerprint()), "b", 5), from);
        QCOMPARE(a.net.findDiscovered(b.self.fingerprint())->address, QString("192.168.1.9"));
        for (int i = 0; i < 300; ++i) a.net.record(packet(QString("%1").arg(i, 16, 16, QChar('0')), "z", 5), from);
        QCOMPARE(a.net.discovered().size(), 64);
    }
    void largeChannel()
    {
        PeerSide a, b;
        pairPeers(a, b);
        auto e = b.self.peers()[0];
        e.autoAccept = {true, true};
        b.self.save(e);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(a.opened && b.opened);
        QByteArray received;
        QByteArray types;
        connect(&b.net, &Network::channel, this, [&](Channel *c) {
            connect(c, &Channel::message, this, [&](char t, const QByteArray &d) {
                types += t;
                if (t == 'p') received = d;
                if (t == 'e') QVERIFY(d.isEmpty());
                if (t == 'z') QCOMPARE(d, QByteArray("end"));
            });
            c->start();
        });
        auto *c = a.net.openChannel("portapapeles", 0);
        QSignalSpy ready(c, &Channel::ready);
        c->start();
        QTRY_COMPARE(ready.size(), 1);
        QByteArray big(60 << 20, 0);
        for (qsizetype i = 0; i < big.size(); i += 997) big[i] = char(i);
        // While sending, the rest of the program must not stall
        qint64 worst = 0;
        QElapsedTimer t;
        QTimer tick;
        connect(&tick, &QTimer::timeout, this, [&] { worst = qMax(worst, t.restart()); });
        t.start();
        tick.start(1);
        c->send('p', big);
        QVERIFY(c->pending() > 0);
        c->send('e');
        c->send('z', "end");
        QTRY_COMPARE_WITH_TIMEOUT(types, QByteArray("pez"), 20000);
        QVERIFY(received == big);
        QTRY_COMPARE(c->pending(), 0);
        qInfo("60 MB; longest stall %lld ms", (long long)worst);
        QVERIFY(worst < 120);
    }
    void clipboardFormat()
    {
        using P = Clipboard;
        P::Clip c{true, {{"texto", "ñ\n2"}, {"html", "<b>ñ</b>"}}}, s;
        const auto d = P::pack(c);
        QVERIFY(P::unpack(d, &s));
        QVERIFY(s.secret);
        QCOMPARE(s.parts.size(), 2);
        QCOMPARE(s.parts[1].data, QByteArray("<b>ñ</b>"));
        for (qsizetype i = 0; i < d.size(); i += 7) { P::Clip x; P::unpack(d.left(i), &x); }
        QByteArray bad = d;
        bad.replace("\"largo\":4", "\"largo\":-");
        P::Clip x;
        QVERIFY(!P::unpack(bad, &x));
        QCOMPARE(FileTransfer::sanitizeName("../a:b.txt"), QString(".._a_b.txt"));
        QCOMPARE(FileTransfer::sanitizeName("nul.txt"), QString("_nul.txt"));
        for (const char *n : {"..", ".", "", "  ", "/"}) QCOMPARE(FileTransfer::sanitizeName(n), QString("_"));
        const auto m = P::toMime(s, {"/a", "/b", "/c"});
        QCOMPARE(m->text(), QString::fromUtf8("ñ\n2"));
        QCOMPARE(m->urls().size(), 3);
        QVERIFY(m->formats().join(' ').contains(QRegularExpression("passwordManagerHint|ExcludeClipboard")));
    }
    // Using the offscreen platform clipboard, which lives only inside this process
    void copyAndPaste()
    {
        if (QGuiApplication::platformName() != "offscreen") QSKIP("would touch the real clipboard");
        Clipboard p;
        QSignalSpy out(&p, &Clipboard::copied);
        auto *cb = QGuiApplication::clipboard();
        cb->setText("one");
        QTRY_COMPARE(out.size(), 1);
        cb->setText("one"); // the same content is not sent twice
        QTest::qWait(300);
        QCOMPARE(out.size(), 1);
        p.resend(); // unless reconnected
        QTRY_COMPARE(out.size(), 2);
        out.clear();
        out << QVariantList{};
        p.receive(Clipboard::pack({false, {{"texto", "two"}}}));
        QTRY_COMPARE(cb->text(), QString("two"));
        QTest::qWait(300);
        QCOMPARE(out.size(), 1); // incoming content does not bounce back
        QImage i(300, 200, QImage::Format_RGB32);
        i.fill(Qt::red);
        cb->setImage(i);
        QTRY_COMPARE(out.size(), 2);
        Clipboard::Clip c;
        QVERIFY(Clipboard::unpack(out.last()[0].toByteArray(), &c));
        QCOMPARE(c.parts[0].type, QString("png"));
        QCOMPARE(QImage::fromData(c.parts[0].data).pixelColor(5, 5), QColor(Qt::red));
    }
    void fileScan()
    {
        QTemporaryDir t;
        const QString d = t.path() + "/mine";
        for (const char *f : {"/a.txt", "/inside/b.txt", "/inside/more/.hidden"}) QVERIFY(writeFile(d + f, "12345"));
        QDir().mkpath(d + "/empty");
        QVERIFY(writeFile(t.path() + "/outside/no.txt", "secret"));
        QVERIFY(writeFile(t.path() + "/other/mine", "x"));
        int skipped = 0;
#ifdef Q_OS_LINUX
        QVERIFY(QFile::link(t.path() + "/outside", d + "/link") && QFile::link(d, d + "/inside/loop"));
        skipped = 2;
#endif
        std::atomic<bool> stop{false};
        const auto l = FileTransfer::scan({d, t.path() + "/other/mine", t.path() + "/missing"}, stop);
        QStringList r;
        for (const auto &e : l.entries) r << e.path + (e.isDir ? "/" : "");
        r.sort();
        QStringList expected{"mine/", "mine/a.txt", "mine/inside/", "mine/inside/b.txt", "mine/inside/more/", "mine/inside/more/.hidden", "mine/empty/", "2 mine"};
        expected.sort();
        QCOMPARE(r, expected);
        QCOMPARE(l.count, 2);
        QCOMPARE(l.bytes, 16);
        QCOMPARE(l.name, QString("mine"));
        QCOMPARE(l.skipped, skipped + 1);
    }
    // Misbehaving peer: nothing outside the folder, no more than announced, no leftovers
    void maliciousFiles()
    {
        QTemporaryDir t;
        const QString base = t.path() + "/received";
        DiskWorker d(base);
        QSignalSpy ok(&d, &DiskWorker::received), bad(&d, &DiskWorker::writeFailed);
        const auto entry = [](const QJsonObject &o, const QByteArray &data = {}) {
            const auto j = QJsonDocument(o).toJson(QJsonDocument::Compact);
            QByteArray n(4, 0);
            qToLittleEndian(quint32(j.size()), n.data());
            return n + j + data;
        };
        const auto fileEntry = [&](const QString &path, const QByteArray &data, qint64 len = -1) { return entry({{"ruta", path}, {"largo", len < 0 ? data.size() : len}}, data); };
        const auto dirEntry = [&](const QString &path) { return entry({{"ruta", path}, {"carpeta", true}}); };
        quint32 id = 0;
        const auto runCase = [&](const QByteArray &payload, qint64 bytes, int step = 7) {
            ok.clear();
            bad.clear();
            d.startWrite(++id, bytes);
            for (qsizetype i = 0; i < payload.size(); i += step) d.writeChunk(id, payload.mid(i, step));
            d.finishWrite(id);
            return ok.size() == 1 && bad.isEmpty();
        };
        // Valid, in chunks that split headers; weird names are sanitized and duplicates don't overwrite each other
        QVERIFY(runCase(dirEntry("..") + fileEntry("../a", "123") + fileEntry("../A", "45") + fileEntry("a:b", "6") + fileEntry("nul", ""), 6));
        const auto r = ok[0][1].toStringList();
        QCOMPARE(r.size(), 3);
        QCOMPARE(QFileInfo(r[0]).fileName(), QString("_"));
        QCOMPARE(readFile(r[0] + "/a"), QByteArray("123"));
        QCOMPARE(entryCount(r[0]), 2);
        QCOMPARE(QFileInfo(r[2]).fileName(), QString("_nul"));
        QCOMPARE(entryCount(base), 1);
        QCOMPARE(entryCount(t.path()), 1);
        for (const auto &[payload, bytes] : QList<std::pair<QByteArray, qint64>>{
            {fileEntry("a/b", "1"), 1},                      // missing its folder
            {fileEntry("/etc/x", "1"), 1}, {fileEntry("C:/x", "1"), 1}, {fileEntry("../x", "1"), 1},
            {fileEntry("a", "12"), 1},                       // more than announced
            {fileEntry("a", "1") + fileEntry("b", "2"), 1},
            {fileEntry("a", "1"), 5},                        // less
            {fileEntry("a", "12", 5), 5},                    // cut off halfway
            {fileEntry("a", "", -1).replace("\"largo\":0", "\"largo\":-"), 0},
            {dirEntry("a") + dirEntry("a"), 0},
            {entry({}), 0}, {QByteArray("\xff\xff\xff\xff"), 0}, {QByteArray(4, 0), 0}, {QByteArray("some garbage"), 0}, {QByteArray(), 0}}) {
            QVERIFY2(!runCase(payload, bytes) && bad.size() == 1, payload.left(80).constData());
            QCOMPARE(entryCount(base), 1); // nothing left behind
        }
        // Out of space is reported before starting
        QVERIFY(!runCase({}, qint64(1) << 60) && bad[0][1].toBool());
        QCOMPARE(entryCount(base), 1);
        QCOMPARE(entryCount(t.path()), 1);
    }
    // New versions: only announce and install what has a valid signature, for this system and newer than current
    void updater()
    {
        const auto hex = [](const QByteArray &d) { return QString::fromLatin1(d.toHex()); };
        QByteArray pkg(3 << 20, 'p');
        QTcpServer web;
        QVERIFY(web.listen(QHostAddress::LocalHost));
        QHash<QString, QByteArray> files;
        QStringList requested;
        bool slow = false;
        connect(&web, &QTcpServer::newConnection, this, [&] {
            auto *s = web.nextPendingConnection();
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QTcpSocket::readyRead, this, [&, s] {
                const QString path = s->readAll().split(' ').value(1);
                requested << path;
                const bool exists = files.contains(path);
                const auto d = files.value(path);
                s->write(QByteArray("HTTP/1.1 ") + (exists ? "200 OK" : "404 No") + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(d.size()) + "\r\n\r\n");
                if (slow) { s->write(d.left(1 << 20)); return; }
                s->write(d);
                s->disconnectFromHost();
            });
        });
        // A real signature can't be made here: one created externally with Pontella's key for a nonexistent version ("prueba")
        QVERIFY(!pontella_verify_signature("0.0.2", "prueba", QByteArray(64, '1').constData(), QByteArray(128, '0').constData()));
        QVERIFY(pontella_verify_signature("0.0.2", "prueba", QByteArray(64, '1').constData(), GoodSig));
        QVERIFY(!pontella_verify_signature("0.0.3", "prueba", QByteArray(64, '1').constData(), GoodSig));
        QVERIFY(!pontella_verify_signature("0.0.2", "prueba2", QByteArray(64, '1').constData(), GoodSig));
        QVERIFY(!pontella_verify_signature("0.0.2", "prueba", QByteArray(64, '2').constData(), GoodSig));
        QVERIFY(!pontella_verify_signature("0.0.2", "prueba", QByteArray(64, '1').constData(), QByteArray(GoodSig).toUpper().constData()));
        for (const char *v : {"", "1", "1.2", "1.2.3.4", "1.2.3a", "01.2.3", "-1.2.3", "1.2.99999", " 1.2.3", "1.2.3\n"}) QVERIFY2(pontella_version(v) < 0, v);
        QVERIFY(pontella_version("0.10.0") > pontella_version("0.9.99") && pontella_version("1.0.0") > pontella_version("0.9999.9999"));

        QVERIFY(!Updater("").available());
        const auto publish = [&](const QJsonObject &changes = {}) {
            QJsonObject p{{"nombre", "p.bin"}, {"bytes", pkg.size()}, {"sha256", QString(64, '1')}, {"firma", GoodSig}}, o{{"version", "0.0.2"}};
            for (auto i = changes.begin(); i != changes.end(); ++i) if (i.key() == "version") o["version"] = i.value(); else p[i.key()] = i.value();
            o["paquetes"] = QJsonObject{{"prueba", p}};
            files["/latest/download/actualizar.json"] = QJsonDocument(o).toJson();
        };
        const auto detects = [&](const QString &current = "0.0.1", const QString &system = "prueba") {
            Updater a(system);
            a.m_baseUrl = QString("http://127.0.0.1:%1").arg(web.serverPort());
            a.m_current = current;
            requested.clear();
            // Wait for the answer, however slow the machine is
            QSignalSpy answered(&a, &Updater::checked);
            a.checkNow();
            return answered.wait(10000) && a.state() == Updater::State::Available;
        };
        QVERIFY(!detects());
        {
            // On failure, check again soon, not the next day
            Updater a("prueba");
            a.m_baseUrl = QString("http://127.0.0.1:%1").arg(web.serverPort());
            a.m_current = "0.0.1";
            a.setEnabled(true);
            QTRY_VERIFY(a.m_retry.isActive());
            QCOMPARE(a.m_retry.interval(), 30000);
            publish();
            a.m_retry.start(1);
            QTRY_COMPARE(a.state(), Updater::State::Available);
            QVERIFY(!a.m_retry.isActive());
        }
        QVERIFY(detects());
        QVERIFY(!detects("0.0.2") && !detects("0.1.0"));
        QVERIFY(!detects("0.0.1", "arch"));
        for (const auto &c : QList<QJsonObject>{{{"version", "0.0.9"}}, {{"sha256", QString(64, '2')}}, {{"firma", QString(128, '0')}}, {{"firma", ""}}, {{"nombre", "../p.bin"}}, {{"nombre", ".p"}}, {{"nombre", "a/b"}}, {{"bytes", 0}}, {{"bytes", 1e12}}}) {
            publish(c);
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("signature")); // for ones that reach verification
            const bool ok = detects();
            if (c.contains("nombre") || c.contains("bytes")) qWarning("signature");
            QVERIFY2(!ok, QJsonDocument(c).toJson().constData());
        }
        publish();
        Updater a("prueba");
        a.m_baseUrl = QString("http://127.0.0.1:%1").arg(web.serverPort());
        a.m_current = "0.0.1";
        QStringList installed;
        a.m_installHook = [&](const QString &r) { installed << r; };
        a.setEnabled(true);
        QTRY_COMPARE(a.state(), Updater::State::Available);
        a.install();
        QTRY_COMPARE(a.error(), Updater::Error::Network);
        QCOMPARE(a.state(), Updater::State::Available);
        QVERIFY(requested.contains("/download/v0.0.2/p.bin"));
        files["/download/v0.0.2/p.bin"] = pkg;
        a.install();
        QTRY_COMPARE(a.error(), Updater::Error::Signature); // doesn't match what was signed
        QVERIFY(installed.isEmpty() && !QFile::exists(a.m_file.fileName()));
        a.m_sha = hex(QCryptographicHash::hash(pkg, QCryptographicHash::Sha256));
        files["/download/v0.0.2/p.bin"] = pkg + "x";
        a.install();
        QTRY_VERIFY(a.state() == Updater::State::Available);
        QVERIFY(a.error() != Updater::Error::None && installed.isEmpty());
        files["/download/v0.0.2/p.bin"] = pkg;
        slow = true;
        a.install();
        QTRY_VERIFY(a.received() > 0);
        a.cancel();
        QCOMPARE(a.state(), Updater::State::Available);
        QVERIFY(!QFile::exists(a.m_file.fileName()));
        slow = false;
        a.install();
        QTRY_COMPARE(installed.size(), 1);
        QCOMPARE(a.state(), Updater::State::Installing);
        QCOMPARE(readFile(installed[0]), pkg);
        a.fail(Updater::Error::Install);
        a.setEnabled(false);
        QCOMPARE(a.state(), Updater::State::Idle);

        // By hand it works even when disabled, and always gives an answer. After a session, only when enabled
        QSignalSpy answers(&a, &Updater::checked);
        const auto ask = [&] { answers.clear(); a.checkNow(); return QTest::qWaitFor([&] { return !answers.isEmpty(); }, 3000) ? int(answers[0][0].value<Updater::CheckResult>()) : -1; };
        requested.clear();
        a.checkIfEnabled();
        QTest::qWait(100);
        QVERIFY(requested.isEmpty());
        QCOMPARE(ask(), int(Updater::CheckResult::Found));
        QCOMPARE(a.state(), Updater::State::Available);
        a.setState(Updater::State::Idle);
        a.m_current = "0.0.2";
        QCOMPARE(ask(), int(Updater::CheckResult::UpToDate));
        QCOMPARE(a.state(), Updater::State::Idle);
        files["/latest/download/actualizar.json"] = "not json";
        QCOMPARE(ask(), int(Updater::CheckResult::Failed));
        files.clear();
        QCOMPARE(ask(), int(Updater::CheckResult::Failed));
        QVERIFY(!a.m_retry.isActive());
        a.setEnabled(true);
        QTRY_VERIFY(a.m_retry.isActive());
        publish();
        requested.clear();
        a.checkIfEnabled();
        QTRY_VERIFY(!a.m_retry.isActive());
        QCOMPARE(requested.size(), 1);
    }
    // PONTELLA_WEB=https://...: check that we reach the internet and verify the site's certificate
    void internet()
    {
        if (qEnvironmentVariableIsEmpty("PONTELLA_WEB")) QSKIP("without PONTELLA_WEB");
        Updater a("prueba");
        for (const auto &[base, ok] : {std::pair{qEnvironmentVariable("PONTELLA_WEB"), true}, {QString("https://self-signed.badssl.com"), false}, {QString("https://expired.badssl.com"), false}}) {
            a.m_baseUrl = base;
            auto *q = a.request("/");
            QSignalSpy done(q, &QNetworkReply::finished);
            QVERIFY(done.wait(20000));
            qInfo("%s: %s", qPrintable(base), qPrintable(q->errorString()));
            QCOMPARE(q->error() == QNetworkReply::NoError, ok);
            q->deleteLater();
        }
    }
    // Sending without waiting for writes must not exhaust memory
    void filesBackpressure()
    {
        QTemporaryDir t;
        FileTransfer y(t.path() + "/r");
        const auto n = FileTransfer::encodeId(7);
        y.onMessage('o', n + R"({"n":1,"nombre":"a","bytes":99999999})");
        QVERIFY(y.receiving().active);
        y.onMessage('b', n + QByteArray(1000, 'x'));
        QVERIFY(y.receiving().active);
        y.m_disk->queued = FileTransfer::MaxQueue;
        y.onMessage('b', n + QByteArray(1000, 'x'));
        QVERIFY(!y.receiving().active);
        QCOMPARE(y.notice(), FileTransfer::Notice::WriteError);
    }
    void filesTransfer()
    {
        PeerSide a, b;
        pairPeers(a, b);
        auto e = b.self.peers()[0];
        e.autoAccept = {true, true};
        b.self.save(e);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(a.opened && b.opened);
        QTemporaryDir t;
        const QString ra = t.path() + "/ra", rb = t.path() + "/rb";
        FileTransfer x(ra), y(rb);
        int copied = 0;
        y.clipboardSeq = [&] { return copied; };
        connect(&b.net, &Network::channel, this, [&](Channel *c) { y.setChannel(c, true); connect(c, &Channel::closed, this, [&, c] { y.setChannel(nullptr); c->deleteLater(); }); c->start(); });
        Channel *c = nullptr;
        const auto openCh = [&] { c = a.net.openChannel("archivos", 0); x.setChannel(c); connect(c, &Channel::closed, this, [&, q = c] { x.setChannel(nullptr); q->deleteLater(); }); c->start(); };
        QSignalSpy ready(&y, &FileTransfer::readyFiles);
        using N = FileTransfer::Notice;
        // A small folder copied before the channel opens: sent automatically as soon as possible
        const QString d = t.path() + "/mía";
        QVERIFY(writeFile(d + "/a.txt", "hello") && writeFile(d + "/inside/more/ñ €.bin", QByteArray(700000, 'z')) && writeFile(d + "/empty", ""));
        QDir().mkpath(d + "/none");
        { QFile f(d + "/a.txt"); QVERIFY(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::fromSecsSinceEpoch(1500000000), QFile::FileModificationTime)); }
        x.offer({d, d + "/a.txt"});
        QTest::qWait(200);
        QVERIFY(ready.isEmpty());
        openCh();
        QTRY_COMPARE(ready.size(), 1);
        QStringList r = ready[0][0].toStringList();
        QCOMPARE(r.size(), 2);
        QCOMPARE(readFile(r[0] + "/a.txt"), QByteArray("hello"));
        QCOMPARE(QFileInfo(r[0] + "/a.txt").lastModified().toSecsSinceEpoch(), 1500000000);
        QCOMPARE(readFile(r[0] + "/inside/more/ñ €.bin"), QByteArray(700000, 'z'));
        QCOMPARE(QFileInfo(r[0] + "/empty").size(), 0);
        QVERIFY(QFileInfo(r[0] + "/none").isDir());
        QCOMPARE(readFile(r[1]), QByteArray("hello"));
        QTRY_VERIFY(x.notice() == N::Sent && y.notice() == N::Ready && !y.wasSlow());
#ifdef Q_OS_LINUX
        QCOMPARE(int(QFile::permissions(QFileInfo(r[0]).path()) & (QFile::ReadGroup | QFile::ReadOther | QFile::ExeOther)), 0);
#endif
        for (int i = 0; i < 1200; ++i) QVERIFY(writeFile(t.path() + QString("/many/%1/%2.txt").arg(i % 40).arg(i), QByteArray::number(i)));
        x.offer({t.path() + "/many"});
        QTRY_VERIFY(x.waiting());
        QTest::qWait(200);
        QVERIFY(ready.size() == 1 && !x.sending().active && !y.receiving().active);
        x.sendPending();
        QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 2, 20000);
        for (int i = 0; i < 1200; i += 97) QCOMPARE(readFile(ready[1][0].toStringList()[0] + QString("/%1/%2.txt").arg(i % 40).arg(i)), QByteArray::number(i));
        QTRY_VERIFY(x.notice() == N::Sent);
        // A large one: waits, shows progress, and nothing stalls meanwhile
        const QString big = t.path() + "/big.bin";
        const qint64 len = FileTransfer::AutoMax + 60000001;
        { QFile f(big); QVERIFY(f.open(QIODevice::WriteOnly)); QByteArray m(1 << 20, 0); for (qsizetype i = 0; i < m.size(); ++i) m[i] = char(i * 31 >> 3); for (qint64 q = len; q > 0; q -= m.size()) f.write(m.constData(), qMin<qint64>(q, m.size())); }
        x.offer({big});
        QTRY_VERIFY(x.waiting());
        QCOMPARE(x.pending().bytes, len);
        qint64 prev = 0, worst = 0;
        int updates = 0;
        bool regressed = false;
        connect(&y, &FileTransfer::changed, &x, [&] { if (y.receiving().active) { regressed = regressed || (y.receiving().bytes == len && y.receiving().done < prev); prev = y.receiving().done; ++updates; } });
        QElapsedTimer pulse, total;
        QTimer tick;
        connect(&tick, &QTimer::timeout, this, [&] { worst = qMax(worst, pulse.restart()); });
        pulse.start();
        total.start();
        tick.start(1);
        // Canceled from either side: nothing left behind, and can be sent again
        const int before = entryCount(rb);
        for (const bool senderCancels : {true, false}) {
            x.sendPending();
            QTRY_VERIFY(y.receiving().done > 5 << 20);
            if (senderCancels) x.cancelSend(); else y.cancelReceive();
            QTRY_VERIFY(!x.sending().active && !y.receiving().active && x.notice() == N::Canceled && y.notice() == N::Canceled);
            QTRY_COMPARE(entryCount(rb), before);
            QVERIFY(x.waiting());
            prev = 0;
        }
        x.sendPending();
        QTRY_VERIFY(y.receiving().done > 5 << 20);
        c->m_sock->abort();
        QTRY_VERIFY(x.notice() == N::Dropped && y.notice() == N::Dropped && x.waiting());
        QTRY_COMPARE(entryCount(rb), before);
        openCh();
        QTest::qWait(400);
        QVERIFY(!x.sending().active);
        prev = updates = 0;
        total.restart();
        x.sendPending();
        QTRY_VERIFY(y.receiving().done > 5 << 20);
        x.offer({d}); // copying something else doesn't cancel what was requested: it queues after
        QVERIFY(ready.wait(40000)); // real loop: QTRY sleeps between polls and prevents accurate timing
        const auto elapsed = total.elapsed();
        QCOMPARE(ready.size(), 3);
        qInfo("%lld MB in %lld ms, %d updates, longest stall %lld ms", (long long)(len >> 20), (long long)elapsed, updates, (long long)worst);
        QVERIFY(!regressed && updates && worst < 200);
        {
            QFile f1(big), f2(ready[2][0].toStringList()[0]);
            QVERIFY(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly) && f1.size() == f2.size());
            while (!f1.atEnd()) QVERIFY(f1.read(4 << 20) == f2.read(4 << 20));
        }
        QTRY_COMPARE(ready.size(), 4);
        QCOMPARE(readFile(ready[3][0].toStringList()[0] + "/a.txt"), QByteArray("hello"));
        QTRY_VERIFY(x.notice() == N::Sent);
        // If something was copied on the other side meanwhile, don't overwrite it
        x.offer({big});
        QTRY_VERIFY(x.waiting());
        x.sendPending();
        QTRY_VERIFY(y.receiving().done > 5 << 20);
        ++copied;
        QTRY_VERIFY_WITH_TIMEOUT(y.notice() == N::ReadyAside, 30000);
        QCOMPARE(ready.size(), 4);
        y.pasteAside();
        QCOMPARE(ready.size(), 5);
        // Files that change mid-transfer, and unreadable ones
        const int remaining = entryCount(rb);
        x.offer({big});
        QTRY_VERIFY(x.waiting());
        QVERIFY(QFile::resize(big, 1000));
        x.sendPending();
        QTRY_VERIFY(x.notice() == N::ReadError && y.notice() == N::Canceled && !x.waiting());
        QTRY_COMPARE(entryCount(rb), remaining); // partial files are deleted on another thread
        x.offer({t.path() + "/missing"});
        QTRY_VERIFY(!x.scanning() && x.notice() == N::ReadError);
        y.setEnabled(false);
        x.offer({d});
        QTRY_VERIFY(x.notice() == N::Disabled);
        QCOMPARE(entryCount(rb), remaining);
        y.setEnabled(true);
        QSignalSpy back(&x, &FileTransfer::readyFiles);
        y.offer({d});
        QTRY_COMPARE(back.size(), 1);
        QCOMPARE(readFile(back[0][0].toStringList()[0] + "/a.txt"), QByteArray("hello"));
        QVERIFY(QDir(ra).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1);
        FileTransfer::cleanup(ra);
        QCOMPARE(entryCount(ra), 1);
        a.net.disconnect(this);
        b.net.disconnect(this);
        x.setChannel(nullptr);
        y.setChannel(nullptr);
    }
    // Linux and macOS count bytes: 200 Japanese characters don't fit in a name there
    void longFileNames()
    {
        const QString japanese = QString(200, QChar(u'語')) + ".txt", emoji = QString::fromUtf8("😀").repeated(150) + ".txt";
        for (const auto &name : {japanese, emoji, QString(400, 'a') + ".txt"})
            for (const bool limitBytes : {false, true}) {
                const auto r = FileTransfer::sanitizeName(name, limitBytes);
                QVERIFY(r.size() <= 200 && r.endsWith(".txt"));
                QCOMPARE(QString::fromUtf8(r.toUtf8()), r); // no character split in half
                QVERIFY(!limitBytes || r.toUtf8().size() <= 240);
            }
        QCOMPARE(FileTransfer::sanitizeName(QString(150, QChar(u'語')), false).size(), 150); // only characters count on Windows
        // What arrives can be written here, also when it has to be numbered
        QTemporaryDir t;
        DiskWorker d(t.path());
        QSignalSpy received(&d, &DiskWorker::received);
        const auto j = QJsonDocument(QJsonObject{{"ruta", japanese}, {"largo", 1}}).toJson(QJsonDocument::Compact);
        QByteArray n(4, 0);
        qToLittleEndian(quint32(j.size()), n.data());
        d.startWrite(1, 2);
        d.writeChunk(1, n + j + 'a' + n + j + 'b');
        d.finishWrite(1);
        QCOMPARE(received.size(), 1);
        const auto paths = received[0][1].toStringList();
        QCOMPARE(paths.size(), 2);
        QCOMPARE(readFile(paths[0]), QByteArray("a"));
        QCOMPARE(readFile(paths[1]), QByteArray("b"));
    }
    void systemNotification()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_NOTIFY")) QSKIP("manual only: shows a notification");
        notifySystem(Window::tr("Ready to paste"), Window::tr("You can paste %1 now.").arg(QString::fromUtf8("«Vídeo & <b>fotos</b>»")));
        QTest::qWait(9000);
    }
    // A concealed item reported without its contents still invalidates older content, but re-reading it does not.
    void clipboardPrivate()
    {
        FakeClipboard backend;
        Clipboard clipboard(&backend);
        QSignalSpy other(&clipboard, &Clipboard::otherContent);
        const auto load = [&](const char *revision) {
            auto hidden = std::make_unique<QMimeData>();
            hidden->setData("x-kde-passwordManagerHint", "secret");
            hidden->setData("application/x-pontella-private-revision", QByteArray(revision));
            backend.data = std::move(hidden);
        };
        load("7");
        clipboard.read();
        QCOMPARE(clipboard.changes(), 1);
        QCOMPARE(other.size(), 1);
        QVERIFY(backend.data && backend.data->hasFormat("x-kde-passwordManagerHint"));
        clipboard.read();
        QCOMPARE(clipboard.changes(), 1);
        QCOMPARE(other.size(), 1);
        load("8");
        clipboard.read();
        QCOMPARE(clipboard.changes(), 2);
        QCOMPARE(other.size(), 2);
    }
    // The state that counts is the one at the time of copying, however long reading it takes
    void clipboardCopiedWhileMuted()
    {
        // Answers reads only when told to, and notices copies late, like a backend that polls
        struct SlowClipboard : ClipboardBackend {
            std::unique_ptr<QMimeData> data;
            std::function<void(const QMimeData *)> pending;
            bool hold = false, unnoticed = false;
            void set(std::unique_ptr<QMimeData> m) override { data = std::move(m); Q_EMIT changed(); }
            void read(std::function<void(const QMimeData *)> done) override { if (hold) pending = std::move(done); else done(data.get()); }
            void checkNow() override { if (std::exchange(unnoticed, false)) Q_EMIT changed(); }
            void copy(const QString &t) { auto m = std::make_unique<QMimeData>(); m->setText(t); set(std::move(m)); }
            void answer() { std::exchange(pending, {})(data.get()); }
        } backend;
        Clipboard clipboard(&backend);
        QSignalSpy copied(&clipboard, &Clipboard::copied), files(&clipboard, &Clipboard::files);
        const auto sent = [&] {
            Clipboard::Clip c;
            return !copied.isEmpty() && Clipboard::unpack(copied.last()[0].toByteArray(), &c) ? c.parts[0].data : QByteArray();
        };
        // Sharing is back on before the copy is read, also when it is read again on reconnect
        clipboard.setMuted(true);
        backend.copy("secret");
        clipboard.setMuted(false);
        QTest::qWait(400);
        clipboard.resend();
        QTest::qWait(200);
        QCOMPARE(copied.size(), 0);
        // ...or while the backend is still answering
        clipboard.setMuted(true);
        backend.hold = true;
        backend.copy("slow secret");
        QTRY_VERIFY(backend.pending);
        clipboard.setMuted(false);
        backend.answer();
        QTest::qWait(200);
        QCOMPARE(copied.size(), 0);
        backend.hold = false;
        // ...or before the backend has even noticed it
        clipboard.setMuted(true);
        auto m = std::make_unique<QMimeData>();
        m->setText("unnoticed secret");
        backend.data = std::move(m);
        backend.unnoticed = true;
        clipboard.setMuted(false);
        backend.checkNow(); // the next poll
        QTest::qWait(400);
        QCOMPARE(copied.size(), 0);
        // Images and files too
        clipboard.setMuted(true);
        auto image = std::make_unique<QMimeData>();
        QImage pixels(8, 8, QImage::Format_RGB32);
        pixels.fill(Qt::red);
        image->setImageData(pixels);
        backend.set(std::move(image));
        clipboard.setMuted(false);
        QTest::qWait(400);
        QTemporaryDir t;
        QVERIFY(writeFile(t.path() + "/secret.txt", "secret"));
        clipboard.setMuted(true);
        auto list = std::make_unique<QMimeData>();
        list->setUrls({QUrl::fromLocalFile(t.path() + "/secret.txt")});
        backend.set(std::move(list));
        clipboard.setMuted(false);
        QTest::qWait(400);
        QCOMPARE(copied.size(), 0);
        QCOMPARE(files.size(), 0);
        // What is copied afterwards goes as usual
        backend.copy("this one yes");
        QTRY_COMPARE(sent(), QByteArray("this one yes"));
    }
    void clipboardBetweenSessions()
    {
        PeerSide lender, user;
        pairPeers(lender, user);
        QStringList log;
        QTemporaryDir t;
        FakeClipboard cl, cu;
        std::unique_ptr<Session> sl, su;
        Session::Parts pl, pu;
        pl.monitors = [] { return QList<Monitor>{{0, 0, 640, 480}}; };
        pl.capture = [&] { return std::make_unique<ClipboardCapture>(&cl); };
        pl.hidden = pl.clipboard = pu.clipboard = true;
        pl.receiveDir = t.path() + "/rl";
        pu.receiveDir = t.path() + "/ru";
        pu.target = [&] { auto d = std::make_unique<FakeTarget>(&log); d->clip = &cu; return d; };
        connect(&lender.net, &Network::opened, this, [&] { sl = std::make_unique<Session>(&lender.net, pl); });
        connect(&user.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&user.net, pu); });
        cl.setText("before");
        lender.net.connectTo(user.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(user.requested);
        user.net.link()->reply(true);
        const auto textOf = [](FakeClipboard &c) { return c.data ? c.data->text() : QString(); };
        QTRY_COMPARE(textOf(cu), QString("before"));
        cu.setText("back");
        QTRY_COMPARE(textOf(cl), QString("back"));
        const QString d = t.path() + "/folder";
        QVERIFY(writeFile(d + "/x/y.txt", "one"));
        for (int i = 0; i < 2; ++i) { // second one with different contents: copying it again sends it again
            const auto prev = cu.paths();
            cl.setFiles({d});
            QTRY_VERIFY(cu.paths().size() == 1 && cu.paths() != prev);
            QCOMPARE(readFile(cu.paths()[0] + "/x/y.txt"), QByteArray(i ? "two" : "one"));
            QVERIFY(writeFile(d + "/x/y.txt", "two"));
            QTest::qWait(2100);
        }
        // Disabled on the using side: nothing goes out or in, and the other side knows
        su->setShareClipboard(false);
        QTRY_VERIFY(!sl->peerSharesClipboard());
        cu.setText("my secret");
        cl.setText("from lender");
        QTest::qWait(500);
        QCOMPARE(textOf(cu), QString("my secret"));
        QCOMPARE(textOf(cl), QString("from lender"));
        cl.setFiles({d});
        QTest::qWait(400);
        QCOMPARE(textOf(cu), QString("my secret"));
        // Re-enabling doesn't send what was copied meanwhile, even if the channel reopens
        su->setShareClipboard(true);
        QTRY_VERIFY(sl->peerSharesClipboard());
        Q_EMIT cu.changed();
        QTest::qWait(400);
        QCOMPARE(cl.paths(), QStringList{d});
        cu.setText("this one yes");
        QTRY_COMPARE(textOf(cl), QString("this one yes"));
        // Same on the lending side, which sends whatever it has when the channel opens
        sl->setShareClipboard(false);
        cl.setText("another secret");
        QTest::qWait(400);
        sl->setShareClipboard(true);
        su->m_clipCh->m_sock->abort();
        QTRY_VERIFY(!sl->m_clipCh);
        QTRY_VERIFY(sl->m_clipCh && su->m_clipCh);
        QTest::qWait(700);
        QCOMPARE(textOf(cu), QString("this one yes"));
        cu.setText("end");
        QTRY_COMPARE(textOf(cl), QString("end"));
        lender.net.closeLink();
        QTRY_VERIFY(!user.net.link());
        sl.reset();
        su.reset();
    }
    // The other computer may run any system: don't send people to a Windows setting
    void cameraBlockedMessage()
    {
#ifdef Q_OS_LINUX
        QTemporaryDir t;
        const auto camera = VirtualCamera::create(t.path()); // not opened: no device is touched
        camera->onReport({{"error", "NotAllowedError"}});
        QString state;
        QVERIFY(QMetaObject::invokeMethod(camera.get(), "Estado", Q_RETURN_ARG(QString, state)));
        const auto error = QJsonDocument::fromJson(state.toUtf8()).object()["error"].toString();
        QVERIFY2(!error.isEmpty() && !error.contains("Windows"), qPrintable(error));
#else
        QSKIP("only Linux shows this message");
#endif
    }
    void macIsoKeys()
    {
        // Spanish keyboard: the key left of 1 is evdev 41, the one next to left Shift is 86. An ISO Mac reports 10 and 50
        QCOMPARE(int(Mac::keys[Mac::isoCode(10, true)]), 41);
        QCOMPARE(int(Mac::keys[Mac::isoCode(50, true)]), 86);
        QCOMPARE(Mac::macKey(41, true), 10);
        QCOMPARE(Mac::macKey(86, true), 50);
        QCOMPARE(Mac::macKey(41), 50); // other keyboards keep their codes
        for (int i = 0; i < int(Mac::keys.size()); ++i) if (const int c = Mac::keys[Mac::isoCode(i, true)]) QCOMPARE(Mac::macKey(uint16_t(c), true), i);
    }
    void audioBuffer()
    {
        AudioJitterBuffer c;
        QByteArray t(480 * 4, 0);
        for (int i = 0; i < 960; ++i) reinterpret_cast<qint16 *>(t.data())[i] = 8192;
        std::vector<float> s(960);
        c.pop(s.data(), 480);
        QCOMPARE(s[0], 0.f);
        for (int i = 0; i < 5; ++i) c.push(t); // 50 ms: ready to play
        c.pop(s.data(), 480);
        QCOMPARE(s[0], .25f);
        for (int i = 0; i < 1000; ++i) { c.push(t); c.pop(s.data(), 480); QCOMPARE(s[959], .25f); }
        QCOMPARE(c.stats().underruns, 0);
        for (int i = 0; i < 8; ++i) c.pop(s.data(), 480); // a hiccup
        for (int i = 0; i < 12; ++i) { c.push(t); c.pop(s.data(), 480); }
        QCOMPARE(c.stats().underruns, 1);
        QVERIFY(c.stats().target > 60);
        for (int i = 0; i < 60; ++i) c.push(t); // burst: does not keep the lag
        c.pop(s.data(), 480);
        c.pop(s.data(), 480);
        QVERIFY(c.stats().ms < 260);
    }
    void encode_data()
    {
        QTest::addColumn<QString>("which");
        for (const char *n : {"", "h264_mf", "libopenh264", "libx264"}) QTest::newRow(*n ? n : "default") << QString(n);
    }
    void encode()
    {
        QFETCH(QString, which);
        Encoder enc(1280, 720, 30, 6000000, which);
        if (!enc.valid() && !which.isEmpty()) QSKIP("not available on this machine");
        QVERIFY(enc.valid());
        std::vector<uint8_t> y(1280 * 720), uv(1280 * 360, 128);
        Decoder d(false);
        int out = 0, in = 0, worst = 0;
        for (int i = 0; i < 60; ++i) {
            for (size_t k = 0; k < y.size(); ++k) y[k] = uint8_t(60 + (k / 1280 + size_t(i) * 4) % 100);
            const auto l = enc.encodeNv12(y.data(), 1280, uv.data(), 1280, i == 40);
            ++in;
            for (const auto &t : l) {
                if (!out) QVERIFY(t.keyframe);
                if (out == 40) QVERIFY(t.keyframe);
                bool error;
                const auto *a = d.decode(t.data, &error);
                QVERIFY(!error && a);
                QVERIFY(qAbs(a->data[0][700 * a->linesize[0] + 5] - (60 + (700 + out * 4) % 100)) < 25);
                ++out;
            }
            worst = qMax(worst, in - out);
            QTest::qWait(5);
        }
        qInfo("%s: buffers %d frames", qPrintable(enc.name()), worst);
        QVERIFY(worst <= 1);
    }
#ifdef Q_OS_LINUX
    void cursor()
    {
        PwVideo::Cursor p;
        p.visible = true;
        p.w = p.h = 2;
        p.dx = p.dy = 1;
        p.bitmap = {255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 128, 0, 0, 200, 255}; // red; nothing; half-black; blue
        const QSize t(4, 3);
        const auto at = [&](int x, int y) { p.x = x; p.y = y; std::vector<uint8_t> q(4 * 3 * 4, 100); PwVideo::drawCursor(q, t, p); return q; };
        auto q = at(1, 1);
        QVERIFY(q[0] == 0 && q[2] == 255 && q[4] == 100 && q[16] == 49 && q[20] == 200 && q[22] == 0);
        q = at(0, 0); // only the corner peeks in
        QVERIFY(q[0] == 200 && q[4] == 100 && q[16] == 100);
        for (const auto &f : {QPoint(3, 2), QPoint(4, 3), QPoint(-1, -1), QPoint(90, -90)}) at(f.x(), f.y());
    }
#ifdef PONTELLA_HYPRLAND
    void hyprlandDetection()
    {
        QTemporaryDir d;
        const bool hadRuntime = qEnvironmentVariableIsSet("XDG_RUNTIME_DIR");
        const QByteArray oldRuntime = qgetenv("XDG_RUNTIME_DIR");
        const bool hadSig = qEnvironmentVariableIsSet("HYPRLAND_INSTANCE_SIGNATURE");
        const QByteArray oldSig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
        const auto restore = qScopeGuard([&] {
            if (hadRuntime) qputenv("XDG_RUNTIME_DIR", oldRuntime); else qunsetenv("XDG_RUNTIME_DIR");
            if (hadSig) qputenv("HYPRLAND_INSTANCE_SIGNATURE", oldSig); else qunsetenv("HYPRLAND_INSTANCE_SIGNATURE");
        });
        const QByteArray sig = QDir(d.path()).dirName().toUtf8();
        qputenv("XDG_RUNTIME_DIR", d.path().toUtf8());
        qputenv("HYPRLAND_INSTANCE_SIGNATURE", sig);
        QVERIFY(!hasHyprland());
        const QString dir = d.path() + "/hypr/" + QString::fromUtf8(sig);
        QVERIFY(QDir().mkpath(dir));
        QFile file(dir + "/.socket.sock");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(!hasHyprland());
        QVERIFY(file.remove());
        QLocalServer server;
        QVERIFY(server.listen(dir + "/.socket.sock"));
        QVERIFY(hasHyprland());
        qputenv("HYPRLAND_INSTANCE_SIGNATURE", "../hypr/" + sig);
        QVERIFY(!hasHyprland());
    }
    void hyprlandOutputValidation()
    {
        HyprOutputCheck missing;
        missing.name = QStringLiteral("Pontella-1");
        missing.requestedWidth = 1280;
        missing.requestedHeight = 720;
        const QString missingError = QCoreApplication::translate("HyprTarget", "Hyprland did not create display %1.").arg(missing.name);
        QCOMPARE(hyprlandOutputError(missing), missingError);

        HyprOutputCheck zero = missing;
        zero.present = true;
        const QString zeroError = QCoreApplication::translate("HyprTarget", "Display %1 has an invalid resolution (%2x%3).")
            .arg(zero.name).arg(0).arg(0);
        QCOMPARE(hyprlandOutputError(zero), zeroError);
        QVERIFY(zeroError != missingError);

        HyprOutputCheck wrong = missing;
        wrong.present = true;
        wrong.width = 800;
        wrong.height = 600;
        const QString wrongError = QCoreApplication::translate("HyprTarget", "Hyprland configured display %1 at %2x%3 instead of the requested %4x%5.")
            .arg(wrong.name).arg(wrong.width).arg(wrong.height).arg(wrong.requestedWidth).arg(wrong.requestedHeight);
        QCOMPARE(hyprlandOutputError(wrong), wrongError);
        QVERIFY(wrongError != zeroError);
        QVERIFY(wrongError != missingError);

        HyprOutputCheck disabled = missing;
        disabled.present = true;
        disabled.width = 1280;
        disabled.height = 720;
        disabled.disabled = true;
        QCOMPARE(hyprlandOutputError(disabled),
                 QCoreApplication::translate("HyprTarget", "Display %1 is still disabled in Hyprland.").arg(disabled.name));

        HyprOutputCheck ok = missing;
        ok.present = true;
        ok.width = 1280;
        ok.height = 720;
        QVERIFY(hyprlandOutputError(ok).isEmpty());
    }
    void hyprlandDisabledOrphan()
    {
        if (qgetenv("PONTELLA_HYPRLAND_LIVE") != "1")
            QSKIP("manual only: creates, disables and removes a Hyprland display");
        if (!hasHyprland()) QSKIP("needs a live Hyprland session");
        const auto hyprctl = [](const QStringList &args) -> QByteArray {
            QProcess p;
            p.start("hyprctl", args);
            if (!p.waitForFinished(4000)) { p.kill(); return {}; }
            return p.readAllStandardOutput();
        };
        const auto monitorsAll = [&] {
            QList<QJsonObject> l;
            const auto doc = QJsonDocument::fromJson(hyprctl({"monitors", "all", "-j"}));
            for (const auto &v : doc.array()) l << v.toObject();
            return l;
        };
        const auto find = [&](const QList<QJsonObject> &l, const QString &name) {
            for (const auto &o : l) if (o["name"].toString() == name) return o;
            return QJsonObject();
        };
        const auto removeOutput = [&](const QString &name) {
            const auto o = find(monitorsAll(), name);
            if (o.isEmpty()) return;
            if (o["disabled"].toBool()) {
                const int w = o["width"].toInt() > 0 ? o["width"].toInt() : 640;
                const int h = o["height"].toInt() > 0 ? o["height"].toInt() : 480;
                hyprctl({"eval", QStringLiteral("hl.monitor({ output = \"%1\", disabled = false, mode = \"%2x%3@60\", position = \"0x0\", scale = 1, transform = 0 })").arg(name).arg(w).arg(h)});
                QTest::qWait(200);
            }
            hyprctl({"output", "remove", name});
        };
        const auto initial = monitorsAll();
        QVERIFY2(!initial.isEmpty(), "Cannot check existing outputs");
        for (const auto &o : initial) if (o["name"].toString().startsWith("Pontella-")) QSKIP("live session already has Pontella outputs");
        QCOMPARE(hyprctl({"output", "create", "headless", "Pontella-1"}).trimmed(), QByteArray("ok"));
        auto cleanup = qScopeGuard([&] { removeOutput("Pontella-1"); });
        QCOMPARE(hyprctl({"eval", "hl.monitor({ output = \"Pontella-1\", disabled = true })"}).trimmed(), QByteArray("ok"));
        QTRY_VERIFY_WITH_TIMEOUT((find(monitorsAll(), "Pontella-1").value("disabled").toBool()), 3000);
        qInfo("orphan: Pontella-1 created disabled");
        QTemporaryDir dir;
        auto target = createHyprTarget(dir.path());
        QVERIFY(target);
        QString err;
        // An existing disabled output belongs to the test, not to the new target.
        QVERIFY(!target->open({Monitor{0, 0, 1280, 720}}, &err));
        QVERIFY(err.contains("Pontella-1"));
        QVERIFY(find(monitorsAll(), "Pontella-1").value("disabled").toBool());
        removeOutput("Pontella-1");
        const auto gone = [&] {
            const auto outputs = monitorsAll();
            return !outputs.isEmpty() && find(outputs, "Pontella-1").isEmpty();
        };
        QTRY_VERIFY_WITH_TIMEOUT(gone(), 3000);
        cleanup.dismiss();
        err.clear();
        QVERIFY2(target->open({Monitor{0, 0, 1280, 720}}, &err), qPrintable(err));
        const auto opened = find(monitorsAll(), "Pontella-1");
        QVERIFY(!opened.isEmpty());
        QVERIFY(!opened["disabled"].toBool());
        QCOMPARE(opened["width"].toInt(), 1280);
        QCOMPARE(opened["height"].toInt(), 720);
        QSignalSpy packets(target.get(), &Target::packet);
        target->startVideo(0);
        QTRY_VERIFY_WITH_TIMEOUT(!packets.isEmpty(), 10000);
        QVERIFY(packets.first().at(1).toBool());
        // Request a fresh keyframe even if the desktop has not changed.
        packets.clear();
        target->startVideo(0);
        QTRY_VERIFY_WITH_TIMEOUT(std::any_of(packets.cbegin(), packets.cend(),
            [](const QList<QVariant> &packet) { return packet.at(1).toBool(); }), 10000);
        qInfo("orphan: fresh Pontella-1 is %dx%d and delivered %lld video packets",
              opened["width"].toInt(), opened["height"].toInt(), (long long)packets.size());
        target->close();
        QTRY_VERIFY_WITH_TIMEOUT(gone(), 3000);
    }
#endif
#endif
#ifdef Q_OS_WIN
    void winKeys()
    {
        // What Windows reports for each key and what must be sent to press it are the same
        QSet<quint16> all;
        for (quint16 c = 1; c < 250; ++c) {
            const auto t = fromEvdev(c);
            if (!t.vk && !t.scan) continue;
            all << c;
            QCOMPARE(toEvdev(t.vk, t.scan, t.ext), c);
        }
        for (const quint16 c : {1, 16, 28, 29, 39, 42, 54, 57, 58, 69, 70, 86, 88, 96, 97, 98, 99, 100, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 113, 114, 115, 119, 125, 126, 127, 163, 164, 165}) QVERIFY2(all.contains(c), qPrintable(QString::number(c)));
    }
    void winVirtualCamera_data()
    {
        QTest::addColumn<bool>("yuy2");
        QTest::newRow("NV12") << false;
        QTest::newRow("YUY2") << true;
    }
    void winVirtualCamera()
    {
        // The same DLL Windows loads, read directly: neither registered nor exposing any camera
        QFETCH(bool, yuy2);
        using Microsoft::WRL::ComPtr;
        const HMODULE m = LoadLibraryW(L"pontella-camara.dll");
        QVERIFY(m);
        const auto getClass = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(REFCLSID, REFIID, LPVOID *)>(GetProcAddress(m, "DllGetClassObject"));
        QVERIFY(getClass);
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        QVERIFY(SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)));
        qputenv("PONTELLA_CAMERA", "test");
        const auto cam = VirtualCamera::create({});
        QVERIFY(cam && cam->open());
        QSignalSpy needed(cam.get(), &VirtualCamera::needed);
        QTest::qWait(700);
        QVERIFY(needed.isEmpty() && !cam->inUse());
        for (int round = 0; round < 2; ++round) {
            ComPtr<IClassFactory> f;
            ComPtr<IMFActivate> a;
            ComPtr<IMFMediaSource> s;
            ComPtr<IMFSourceReader> r;
            ComPtr<IMFMediaType> t;
            QVERIFY(SUCCEEDED(getClass(CameraClsid, IID_PPV_ARGS(&f))) && SUCCEEDED(f->CreateInstance(nullptr, IID_PPV_ARGS(&a))) && SUCCEEDED(a->ActivateObject(IID_PPV_ARGS(&s))));
            QCOMPARE(MFCreateSourceReaderFromMediaSource(s.Get(), nullptr, &r), S_OK);
            QCOMPARE(r->GetNativeMediaType(0, yuy2, &t), S_OK);
            QCOMPARE(r->SetCurrentMediaType(0, nullptr, t.Get()), S_OK);
            std::atomic<bool> stop = false;
            std::atomic<int> count = 0, luma = -1, chroma = -1;
            std::thread reader([&] {
                while (!stop) {
                    DWORD q = 0;
                    LONGLONG h = 0;
                    ComPtr<IMFSample> x;
                    ComPtr<IMFMediaBuffer> b;
                    BYTE *p = nullptr;
                    DWORD n = 0;
                    if (FAILED(r->ReadSample(0, 0, nullptr, &q, &h, &x))) break;
                    if (!x || FAILED(x->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&p, nullptr, &n))) continue;
                    if (n == DWORD(1280 * 720 * (yuy2 ? 4 : 3) / 2)) { luma = yuy2 ? p[(300 * 1280 + 640) * 2] : p[300 * 1280 + 640]; chroma = yuy2 ? p[(300 * 1280 + 640) * 2 + 1] : p[1280 * 720 + 150 * 1280 + 640]; ++count; }
                    b->Unlock();
                }
            });
            const auto guard = qScopeGuard([&] { stop = true; if (reader.joinable()) reader.join(); });
            QTRY_VERIFY_WITH_TIMEOUT(cam->inUse() && count > 0, 5000);
            QCOMPARE(int(luma), 16);
            Encoder c(1280, 720, 30, 6000000, "libopenh264"); // Windows's uses the same work queues as the reader, and stalls it
            QVERIFY(c.valid());
            const std::vector<uint8_t> y(1280 * 720, 180), uv(1280 * 360, 90);
            const int before = count;
            QElapsedTimer clock;
            clock.start();
            for (int i = 0; i < 40; ++i) { for (const auto &z : c.encodeNv12(y.data(), 1280, uv.data(), 1280, i == 0)) cam->pushFrame(z.data); QTest::qWait(25); }
            QTRY_VERIFY(qAbs(luma - 180) < 4 && qAbs(chroma - 90) < 4);
            qInfo("%.0f fps", (count - before) * 1000. / double(clock.elapsed()));
            stop = true;
            reader.join();
            QCOMPARE(needed.size(), round * 2 + 1);
            r.Reset();
            s->Shutdown();
            QTRY_VERIFY_WITH_TIMEOUT(!cam->inUse(), 3500);
            QCOMPARE(needed.size(), round * 2 + 2);
        }
        qunsetenv("PONTELLA_CAMERA");
        MFShutdown();
    }
    // PONTELLA_ROTATE=1: actually rotates the primary monitor and checks the copy comes out upright. VM only
    void winRotation()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_ROTATE")) QSKIP("manual only: rotates the screen");
        const auto m = Capture::monitors()[0];
        const auto n = reinterpret_cast<const wchar_t *>(m.name.utf16());
        DEVMODEW prev{};
        prev.dmSize = sizeof prev;
        QVERIFY(EnumDisplaySettingsExW(n, ENUM_CURRENT_SETTINGS, &prev, 0));
        const auto restore = qScopeGuard([&] { ChangeDisplaySettingsExW(n, &prev, nullptr, 0, nullptr); });
        WinVideo v(m.name);
        Decoder dec(false);
        QImage seen;
        connect(&v, &WinVideo::packet, this, [&](bool, const QByteArray &h) { bool error; if (const auto *a = dec.decode(h, &error)) seen = QImage(a->data[0], a->width, a->height, a->linesize[0], QImage::Format_Grayscale8).copy(); });
        v.setActive(true);
        for (const DWORD g : {DMDO_DEFAULT, DMDO_90, DMDO_180, DMDO_270}) {
            DEVMODEW d = prev;
            d.dmDisplayOrientation = g;
            if (g % 2 != prev.dmDisplayOrientation % 2) std::swap(d.dmPelsWidth, d.dmPelsHeight);
            d.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT;
            const auto r = ChangeDisplaySettingsExW(n, &d, nullptr, 0, nullptr);
            if (r != DISP_CHANGE_SUCCESSFUL) { qWarning("rotation %lu: refused (%ld)", g, r); continue; }
            QTest::qWait(3000);
            const int w = int(d.dmPelsWidth), h = int(d.dmPelsHeight);
            HDC p = GetDC(nullptr), c = CreateCompatibleDC(p);
            QImage expected(w, h, QImage::Format_RGB32);
            BITMAPINFO b{};
            b.bmiHeader = {sizeof b.bmiHeader, w, -h, 1, 32, BI_RGB};
            const HBITMAP bm = CreateCompatibleBitmap(p, w, h), old = HBITMAP(SelectObject(c, bm));
            BitBlt(c, 0, 0, w, h, p, m.x, m.y, SRCCOPY);
            SelectObject(c, old);
            GetDIBits(c, bm, 0, UINT(h), expected.bits(), &b, DIB_RGB_COLORS);
            DeleteObject(bm);
            DeleteDC(c);
            ReleaseDC(nullptr, p);
            QCOMPARE(seen.size(), QSize(w, h));
            const auto diff = [&](const QImage &q) { const auto s = expected.convertToFormat(QImage::Format_Grayscale8).scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), t = q.scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); int l = 0; for (int i = 0; i < 1024; ++i) l += qAbs(qGray(s.pixel(i % 32, i / 32)) * 219 / 255 + 16 - qGray(t.pixel(i % 32, i / 32))); return l / 1024.; };
            const double upright = diff(seen), flipped = diff(seen.transformed(QTransform().rotate(180)));
            qInfo("rotation %lu: %dx%d, diff %.1f; upside down %.1f", g, w, h, upright, flipped);
            QVERIFY(upright < 12 && flipped > upright * 3);
        }
    }
    void winCapture()
    {
        // What is actually shown on the first unrotated monitor: encodes and measures without saving
        DISPLAY_DEVICEW d{};
        d.cb = sizeof d;
        QString n;
        QSize t;
        for (DWORD i = 0; n.isEmpty() && EnumDisplayDevicesW(nullptr, i, &d, 0); ++i) {
            DEVMODEW m{};
            m.dmSize = sizeof m;
            if ((d.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && EnumDisplaySettingsExW(d.DeviceName, ENUM_CURRENT_SETTINGS, &m, 0) && m.dmDisplayOrientation == DMDO_DEFAULT) { n = QString::fromWCharArray(d.DeviceName); t = QSize(int(m.dmPelsWidth), int(m.dmPelsHeight)); }
        }
        if (n.isEmpty()) QSKIP("no monitor");
        WinVideo v(n, t);
        int keyframes = 0, deltas = 0, errors = 0, decoded = 0;
        Decoder dec(false);
        connect(&v, &WinVideo::packet, this, [&](bool kf, const QByteArray &h) {
            ++(kf ? keyframes : deltas);
            bool error;
            if (const auto *a = dec.decode(h, &error)) { ++decoded; QCOMPARE(QSize(a->width, a->height), t); }
            errors += error;
        });
        v.setActive(true);
        for (int i = 0; i < 100 && !keyframes; ++i) QTest::qWait(50);
        if (!keyframes) QSKIP("Windows won't allow screen capture right now");
        const int before = keyframes;
        v.setActive(true); // what is requested on packet loss
        QTRY_VERIFY_WITH_TIMEOUT(keyframes > before, 3000);
        QTest::qWait(1000);
        v.setPaused(true);
        QTest::qWait(200);
        const int count = keyframes + deltas;
        QTest::qWait(500);
        QCOMPARE(keyframes + deltas, count);
        QVERIFY(!errors && decoded);
        qInfo("%dx%d: %d keyframes and %d delta frames", t.width(), t.height(), keyframes, deltas);
    }
#endif
    void encodeScreen_data()
    {
        QTest::addColumn<QString>("which");
        for (const char *n : {"", "h264_vaapi", "libx264", "h264_nvenc", "h264_amf", "h264_qsv", "h264_mf", "libopenh264"}) QTest::newRow(*n ? n : "default") << QString(n);
    }
    void encodeScreen()
    {
        QFETCH(QString, which);
        Encoder enc(1920, 1080, Encoder::Screen{}, which);
        if (!enc.valid() && !which.isEmpty()) QSKIP("not available on this machine");
        QVERIFY(enc.valid());
        std::vector<uint32_t> p(1920 * 1080);
        Decoder d(false);
        qint64 total = 0, worst = 0, bytes = 0;
        for (int i = 0; i < 40; ++i) {
            for (int y = 0; y < 1080; ++y) for (int c = 0; c < 1920; ++c) p[size_t(y * 1920 + c)] = y < 200 ? 0xffc04020 : ((c + i * 8) / 24 + y / 24) % 2 ? 0xffffffff : 0xff202020;
            QElapsedTimer t;
            t.start();
            const auto l = enc.encodeBgrx(reinterpret_cast<const uint8_t *>(p.data()), 1920 * 4, i == 20);
            total += t.nsecsElapsed();
            worst = qMax(worst, t.nsecsElapsed());
            QCOMPARE(l.size(), 1); // none stays buffered
            if (i == 20) QVERIFY(l[0].keyframe);
            bytes += l[0].data.size();
            bool error;
            const auto *a = d.decode(l[0].data, &error);
            QVERIFY(!error);
            if (!a) continue;
            // #c04020 in limited-range BT.601
            QVERIFY(qAbs(a->data[0][100 * a->linesize[0] + 900] - 101) < 4);
            QVERIFY(qAbs(a->data[1][50 * a->linesize[1] + 450] - 95) < 4 && qAbs(a->data[2][50 * a->linesize[2] + 450] - 186) < 4);
        }
        qInfo("%s: %.1f ms/frame, worst %.1f, %lld KB avg", qPrintable(enc.name()), total / 40e6, worst / 1e6, (long long)bytes / 40960);
    }
    void remoteMonitors()
    {
        const QList<Monitor> l{{0, 0, 1920, 1080}, {-1080, -200, 1080, 1920}};
        QCOMPARE(Monitor::fromJson(Monitor::toJson(l)), l);
        QVERIFY(Monitor::fromJson(Monitor::toJson({{0, 0, 99999, 1080}})).isEmpty());
        QVERIFY(Monitor::fromJson(Monitor::toJson(QList<Monitor>(5, {0, 0, 640, 480}))).isEmpty());
    }
    void decode_data()
    {
        QTest::addColumn<bool>("hw");
        QTest::newRow("cpu") << false;
        QTest::newRow("gpu") << true;
    }
    // Every frame in must come out immediately: buffering one would add screen latency
    void decode()
    {
        QFETCH(bool, hw);
        QFile f(QFINDTESTDATA("color.h264"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        auto d = f.readAll();
        QList<QByteArray> l;
        for (qsizetype i = d.indexOf(QByteArray("\0\0\1\x41", 4)); !d.isEmpty(); i = d.indexOf(QByteArray("\0\0\1\x41", 4), 4)) { l << d.left(i < 0 ? d.size() : i); d.remove(0, l.last().size()); }
        QVERIFY(l.size() > 5);
        Decoder dec(hw);
        for (const auto &t : l) {
            bool error;
            const auto *a = dec.decode(t, &error);
            QVERIFY(!error);
            QVERIFY(a);
            QCOMPARE(a->width, 640);
            QCOMPARE(a->height, 480);
            QVERIFY(qAbs(a->data[0][0] - 92) < 6); // luma of #C04020
        }
        if (hw && !dec.usesHardware()) QSKIP("hardware decoding not available here");
        bool error;
        dec.decode("garbage", &error);
        dec.decode(QByteArray(2000, 'z'), &error);
    }
    void sessionShare_data()
    {
        QTest::addColumn<bool>("lenderCalls");
        QTest::newRow("lender calls") << true;
        QTest::newRow("user calls") << false;
    }
    void sessionShare()
    {
        QFETCH(bool, lenderCalls);
        PeerSide lender, user;
        pairPeers(lender, user);
        QStringList log;
        NullCapture *input = nullptr;
        std::unique_ptr<Session> sl, su;
        Session::Parts pl, pu;
        pl.monitors = [] { return QList<Monitor>{{0, 0, 640, 480}, {640, 0, 640, 480}}; };
        pl.capture = [&] { auto c = std::make_unique<NullCapture>(); input = c.get(); return c; };
        pl.hidden = true;
        pu.target = [&] { return std::make_unique<FakeTarget>(&log); };
        QByteArray speakerOut;
        FakeMicrophone *mic = nullptr;
        FakeCamera *cam = nullptr;
        FakeVirtualAudio *vaudio = nullptr;
        FakeVirtualCamera *vcam = nullptr;
        pl.speakers = [&] { return std::make_unique<FakeSpeakers>(&speakerOut); };
        pl.microphone = [&] { auto c = std::make_unique<FakeMicrophone>(); mic = c.get(); return c; };
        pl.camera = [&] { auto c = std::make_unique<FakeCamera>(); cam = c.get(); return c; };
        pu.virtualAudio = [&] { auto c = std::make_unique<FakeVirtualAudio>(); vaudio = c.get(); return c; };
        pu.virtualCamera = [&] { auto c = std::make_unique<FakeVirtualCamera>(); vcam = c.get(); return c; };
        connect(&lender.net, &Network::opened, this, [&] { sl = std::make_unique<Session>(&lender.net, pl); });
        connect(&user.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&user.net, pu); });
        auto &caller = lenderCalls ? lender : user, &callee = lenderCalls ? user : lender;
        caller.net.connectTo(callee.self.fingerprint(), lenderCalls ? Role::Lend : Role::Use);
        QTRY_VERIFY(callee.requested);
        callee.net.link()->reply(true);
        QTRY_VERIFY(log.contains("start 0") && log.contains("start 1"));
        QCOMPARE(log[0], QString("open 2"));
        // Frame arrives and only then does control switch
        QTRY_VERIFY(sl->remoteControl());
        QTRY_VERIFY(sl->displays()[1]->stats().size == QSize(640, 480));
        QTRY_VERIFY(log.contains("control 1"));
        log.clear();
        Q_EMIT input->mouseMoved(5, -7);
        Q_EMIT input->mouseButton(272, true);
        Q_EMIT input->mouseButton(272, false);
        Q_EMIT input->mouseWheel(-120, 0);
        Q_EMIT input->keyEvent(30, true);
        Q_EMIT input->keyEvent(30, false);
        input->switchControl(false);
        QTRY_COMPARE(log.size(), 7);
        QCOMPARE(log, QStringList({"move 5 -7", "button 272 1", "button 272 0", "wheel -120 0", "key 30 1", "key 30 0", "control 0"}));
        QTRY_VERIFY(mic && cam && vaudio && vcam);
        QVERIFY(!mic->open && !cam->on);
        QTRY_VERIFY(([&] { Q_EMIT vaudio->audioOut("music"); QTest::qWait(20); return speakerOut.contains("music"); })());
        vaudio->inUse = true;
        Q_EMIT vaudio->micActive(true);
        QTRY_COMPARE(vaudio->heard, QByteArray("hello"));
        QVERIFY(sl->micActive());
        vcam->used = true;
        Q_EMIT vcam->needed(true);
        QTRY_COMPARE(vcam->seen, QByteArray("frame"));
        QVERIFY(vcam->info["nueva"].toBool() && sl->cameraActive());
        Q_EMIT vcam->setControls({{"zoom", 2}});
        QTRY_COMPARE(cam->applied["zoom"].toInt(), 2);
        Q_EMIT vaudio->micActive(false);
        QTRY_VERIFY(!mic->open);
        // If the camera connection drops, it turns off; when it returns, it's still needed and turns on
        for (auto *c : su->findChildren<Channel *>()) if (c->type() == "camara") c->findChild<QSslSocket *>()->abort();
        QTRY_VERIFY(!cam->on);
        QTRY_VERIFY(cam->on);
        // If a monitor's video drops, it comes back on its own
        log.clear();
        for (auto *c : su->findChildren<Channel *>()) if (c->number() == 1) c->findChild<QSslSocket *>()->abort();
        QTRY_VERIFY(log.contains("start 1"));
        QVERIFY(!log.contains("start 0"));
        // The using side cannot send keys to the lending side
        user.net.link()->sendSession('k', QByteArray("\x1e\0\1", 3));
        QTest::qWait(100);
        QVERIFY(lender.net.link());
        user.net.closeLink();
        QTRY_VERIFY(!lender.net.link());
        sl.reset();
        su.reset();
        QCOMPARE(log.last(), QString("close"));
    }
    void videoReconnectAfterPause()
    {
        PeerSide lender, user;
        pairPeers(lender, user);
        QStringList log;
        QPointer<FakeTarget> target;
        std::unique_ptr<Session> sl, su;
        Session::Parts pl, pu;
        pl.monitors = [] { return QList<Monitor>{{0, 0, 640, 480}}; };
        pl.capture = [] { return std::make_unique<NullCapture>(); };
        pl.hidden = true;
        pu.target = [&] { auto p = std::make_unique<FakeTarget>(&log); target = p.get(); return p; };
        connect(&lender.net, &Network::opened, this, [&] { sl = std::make_unique<Session>(&lender.net, pl); });
        connect(&user.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&user.net, pu); });
        lender.net.connectTo(user.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(user.requested);
        user.net.link()->reply(true);
        QTRY_VERIFY(su && target && log.contains("start 0"));
        // A large frame backs up the video channel and pauses the target to bound latency.
        Q_EMIT target->packet(0, true, QByteArray(3 << 20, 'x'));
        QVERIFY(log.contains("pause 0 1"));
        QPointer<Channel> video;
        for (auto *c : su->findChildren<Channel *>()) if (c->type() == "video" && c->number() == 0) video = c;
        QVERIFY(video);
        video->findChild<QSslSocket *>()->abort();
        // The resume timer dies with the channel, so reopening it has to unpause the target explicitly.
        QTRY_VERIFY(log.contains("pause 0 0"));
        QTRY_VERIFY(log.filter("start 0").size() >= 2);
        user.net.closeLink();
        QTRY_VERIFY(!lender.net.link());
        sl.reset();
        su.reset();
    }
    // On the using side, its owner is in charge: via its toggles, and just by touching their mouse or keyboard
    void ownerHasPriority()
    {
        PeerSide lender, user;
        pairPeers(lender, user);
        QStringList log;
        NullCapture *input = nullptr;
        FakeLocalInput *local = nullptr;
        std::unique_ptr<Session> sl, su;
        Session::Parts pl, pu;
        pl.monitors = [] { return QList<Monitor>{{0, 0, 640, 480}}; };
        pl.capture = [&] { auto c = std::make_unique<NullCapture>(); input = c.get(); return c; };
        pl.hidden = true;
        pu.target = [&] { return std::make_unique<FakeTarget>(&log); };
        pu.localInput = [&] { auto m = std::make_unique<FakeLocalInput>(); local = m.get(); return m; };
        connect(&lender.net, &Network::opened, this, [&] { sl = std::make_unique<Session>(&lender.net, pl); });
        connect(&user.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&user.net, pu); });
        lender.net.connectTo(user.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(user.requested);
        user.net.link()->reply(true);
        QTRY_VERIFY(log.contains("control 1") && local && su->watchesLocalInput());
        const auto sendAll = [&] { Q_EMIT input->mouseMoved(1, 1); Q_EMIT input->mouseButton(273, true); Q_EMIT input->mouseButton(273, false); Q_EMIT input->mouseWheel(120, 0); Q_EMIT input->keyEvent(31, true); Q_EMIT input->keyEvent(31, false); };
        const QStringList mouse{"move 1 1", "button 273 1", "button 273 0", "wheel 120 0"}, keys{"key 31 1", "key 31 0"};
        // Held keys are released, nothing else arrives; later releases are ignored too
        log.clear();
        Q_EMIT input->keyEvent(42, true);
        Q_EMIT input->keyEvent(30, true);
        Q_EMIT input->mouseButton(272, true);
        QTRY_COMPARE(log, QStringList({"key 42 1", "key 30 1", "button 272 1"}));
        log.clear();
        Q_EMIT local->used();
        QVERIFY(su->localInputActive());
        QCOMPARE(log, QStringList({"button 272 0", "key 30 0", "key 42 0"}));
        QTRY_VERIFY(!sl->peerAllowsMouse() && !sl->peerAllowsKeyboard());
        log.clear();
        sendAll();
        Q_EMIT input->keyEvent(30, false);
        Q_EMIT input->keyEvent(42, false);
        Q_EMIT input->mouseButton(272, false);
        // If the other side switches away and back, the pointer doesn't jump while the owner is using it
        input->switchControl(false);
        QTRY_COMPARE(log, QStringList({"control 0"}));
        input->switchControl(true);
        QTest::qWait(Session::LocalGraceMs / 2);
        Q_EMIT local->used(); // and keeps using it: timer resets from here
        QTest::qWait(Session::LocalGraceMs * 2 / 3);
        QVERIFY(su->localInputActive());
        QCOMPARE(log, QStringList({"control 0"}));
        QTRY_VERIFY(!su->localInputActive());
        QCOMPARE(log, QStringList({"control 0", "control 1"}));
        QTRY_VERIFY(sl->peerAllowsMouse() && sl->peerAllowsKeyboard());
        log.clear();
        sendAll();
        QTRY_COMPARE(log, mouse + keys);
        // Toggles on using and lending sides: independent, and video continues
        const auto check = [&](Session &s, bool m, bool k) {
            s.allowInput(m, k);
            QTest::qWait(60);
            log.removeIf([](const QString &x) { return x.startsWith("control"); });
            log.clear();
            sendAll();
            QTest::qWait(60);
            return log == (m ? mouse : QStringList()) + (k ? keys : QStringList());
        };
        for (auto *s : {su.get(), sl.get()}) {
            QVERIFY(check(*s, false, true));
            QCOMPARE(sl->peerAllowsMouse(), s == sl.get());
            QVERIFY(check(*s, true, false));
            QVERIFY(check(*s, false, false));
            QVERIFY(user.net.link() && sl->remoteControl());
            QVERIFY(check(*s, true, true));
        }
        // Disabling keyboard mid-press releases the key on the other peer
        log.clear();
        Q_EMIT input->keyEvent(29, true);
        sl->allowInput(true, false);
        QTRY_COMPARE(log, QStringList({"key 29 1", "key 29 0"}));
        // While mouse is touched, still doesn't send even when allowed
        Q_EMIT local->used();
        sl->allowInput(true, true);
        QVERIFY(check(*su, true, true) == false && log.isEmpty());
        user.net.closeLink();
        QTRY_VERIFY(!lender.net.link());
    }
    void unsupportedReported()
    {
        PeerSide a, b;
        pairPeers(a, b);
        b.net.setCapabilities(true, false);
        a.net.connectTo(b.self.fingerprint(), Role::Lend); // b would have to use
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::Unsupported});
        QVERIFY(!b.requested);
    }
    void channelWithoutSessionRejected()
    {
        PeerSide a, b;
        pairPeers(a, b);
        QSignalSpy incoming(&b.net, &Network::channel);
        Channel c(&a.self, "127.0.0.1", b.net.port(), b.self.fingerprint(), "video", 0, nullptr);
        QSignalSpy closed(&c, &Channel::closed), ready(&c, &Channel::ready);
        c.start();
        QTRY_COMPARE(closed.size(), 1);
        QCOMPARE(ready.size() + incoming.size(), 0);
    }
    void reconnectNoPrompt()
    {
        PeerSide a, b;
        pairPeers(a, b);
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(b.requested);
        b.net.link()->reply(true);
        QTRY_VERIFY(a.opened && b.opened);
        a.net.link()->m_sock->abort();
        QTRY_VERIFY(!a.net.link() && !b.net.link());
        a.opened = b.opened = b.requested = false;
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(a.opened && b.opened);
        QVERIFY(!b.requested);
        QVERIFY(!b.self.peers()[0].autoAccept[0]);
        // If disconnected on purpose, it asks again next time
        b.net.closeLink();
        QTRY_VERIFY(!a.net.link());
        a.net.connectTo(b.self.fingerprint(), Role::Use);
        QTRY_VERIFY(b.requested);
    }
    // Between two machines: PONTELLA_SERVE=port on one and PONTELLA_PEER=port on the other, linked by an SSH tunnel
    // or without a tunnel, with PONTELLA_LAN=1 on the server and PONTELLA_ADDRESS=ip on the other
    void betweenMachines()
    {
        const int serve = qEnvironmentVariableIntValue("PONTELLA_SERVE"), peer = qEnvironmentVariableIntValue("PONTELLA_PEER");
        if (!serve && !peer) QSKIP("manual only, with two machines");
        PeerSide a;
        if (serve) { a.net.m_server.close(); QVERIFY(a.net.listen(quint16(serve), !qEnvironmentVariableIsSet("PONTELLA_LAN"))); }
        else a.net.pair(qEnvironmentVariable("PONTELLA_ADDRESS", "127.0.0.1"), quint16(peer));
        QTRY_VERIFY_WITH_TIMEOUT(!a.code.isEmpty(), 25000);
        qInfo("code %s with %s (%s)", qPrintable(a.code), qPrintable(a.net.link()->peer().name), qPrintable(a.net.link()->peer().system));
        a.net.link()->confirmCode();
        QTRY_VERIFY(a.paired);
        QSignalSpy ms(&a.net, &Network::latency);
        if (serve) { QTRY_VERIFY(a.requested); a.net.link()->reply(true); }
        else {
            auto e = a.self.peers()[0]; // the tunnel port, not the announced one
            e.port = quint16(peer);
            a.self.save(e);
            a.net.connectTo(e.fingerprint, Role::Lend, Monitor::toMode(qEnvironmentVariable("PONTELLA_MODE")));
        }
        QTRY_VERIFY(a.opened);
        QCOMPARE(a.net.link()->role(), serve ? Role::Use : Role::Lend);
        // PONTELLA_REAL=seconds: real displays, with windows off-screen and without touching the lender's keyboard
        if (const int real = qEnvironmentVariableIntValue("PONTELLA_REAL")) {
            Session::Parts p;
            QString err;
            NullCapture *input = nullptr;
            const bool visible = qEnvironmentVariableIsSet("PONTELLA_VISIBLE");
            if (!visible) p.capture = [&] { auto c = std::make_unique<NullCapture>(); input = c.get(); return c; };
            // PONTELLA_PHOTO=file.png: saves in grayscale what is shown on the first screen at 8 s
            Decoder photo(false);
            QElapsedTimer since;
            since.start();
            p.target = [&] {
#ifdef Q_OS_MACOS
                auto d = visible ? Target::create(a.dir.path()) : Mac::targetWithoutInput();
#else
                auto d = Target::create(a.dir.path());
#endif
                if (d && qEnvironmentVariableIsSet("PONTELLA_PHOTO")) connect(d.get(), &Target::packet, this, [&, done = false](int n, bool, const QByteArray &h) mutable {
                    bool error;
                    const auto *f = n || done ? nullptr : photo.decode(h, &error);
                    if (f && since.elapsed() > 8000) done = QImage(f->data[0], f->width, f->height, f->linesize[0], QImage::Format_Grayscale8).save(qEnvironmentVariable("PONTELLA_PHOTO"));
                });
                return d;
            };
            // PONTELLA_MONITORS=1920x1080,1280x1024: the monitors being lent, in a row, even if not real
            if (const auto l = qEnvironmentVariable("PONTELLA_MONITORS"); !l.isEmpty()) p.monitors = [l] {
                QList<Monitor> r;
                int x = 0;
                for (const auto &q : l.split(',')) { r << Monitor{x, 0, q.section('x', 0, 0).toInt(), q.section('x', 1, 1).toInt()}; x += r.last().w; }
                return r;
            };
            p.hidden = !visible;
            // PONTELLA_ALL=fake: simulated devices, and with QT_QPA_PLATFORM=offscreen the real clipboard isn't touched either
            // PONTELLA_ALL=1: also real camera, mic, speakers and clipboard. Measures only; saves nothing
            const bool all = qEnvironmentVariableIsSet("PONTELLA_ALL");
            MeterSpeakers *meter = nullptr;
            std::unique_ptr<QMimeData> prevClip; // whatever the user had copied, to restore it
            const auto restoreClip = qScopeGuard([&] { if (prevClip) { QGuiApplication::clipboard()->setMimeData(prevClip.release()); QTest::qWait(200); } });
            if (all) {
                QFile marker(a.dir.path() + "/sonido-elegido"); // don't change the default devices
                QVERIFY(marker.open(QIODevice::WriteOnly));
                QString id;
                for (const auto &c : Camera::list()) if (c.name.contains("HD 2MP")) id = c.id;
                p.speakers = &AudioOutput::create;
                p.microphone = &AudioInput::create;
                p.camera = [id] { return id.isEmpty() ? nullptr : Camera::create(id); };
                p.virtualAudio = [&] { return VirtualAudio::create(a.dir.path()); };
                p.virtualCamera = [&] { return VirtualCamera::create(a.dir.path()); };
                if (qEnvironmentVariable("PONTELLA_ALL") == "fake") {
                    p.speakers = [&] { auto c = std::make_unique<MeterSpeakers>(); meter = c.get(); return c; };
                    p.microphone = [] { return std::make_unique<ToneMicrophone>(); };
                    p.camera = [] { return std::make_unique<PatternCamera>(); };
                }
                p.clipboard = true;
                if (peer) {
                    prevClip = std::make_unique<QMimeData>();
                    const auto *m = QGuiApplication::clipboard()->mimeData();
                    if (m && m->hasImage()) prevClip->setImageData(m->imageData());
                    if (m) for (const auto &f : m->formats()) prevClip->setData(f, m->data(f));
                    QGuiApplication::clipboard()->setText(QString::fromUtf8("from PC: ñ €"));
                }
            }
            // PONTELLA_LAYOUT=file: saved layout that is used and updated
            const QString layoutFile = qEnvironmentVariable("PONTELLA_LAYOUT"), own = a.dir.path() + "/sitio.json";
            if (!layoutFile.isEmpty()) QFile::copy(layoutFile, own);
            const auto saveLayout = qScopeGuard([&] { if (!layoutFile.isEmpty() && QFile::exists(own)) { QFile::remove(layoutFile); QFile::copy(own, layoutFile); } });
            if (serve) p.localInput = &LocalInput::create;
            Session s(&a.net, p);
            connect(&s, &Session::changed, this, [&, prev = 3, local = false]() mutable {
                if (std::exchange(local, s.localInputActive()) != local) qInfo("%s", local ? "owner in charge" : "peer in charge again");
                if (const int now = (s.peerAllowsMouse() ? 1 : 0) + (s.peerAllowsKeyboard() ? 2 : 0); std::exchange(prev, now) != now) qInfo("peer allows: mouse %d, keyboard %d", now & 1, now >> 1);
            });
            connect(&s, &Session::failed, this, [&](const QString &t) { err = t; });
            if (serve) { QVERIFY(waitUntil([&] { return !a.reasons.isEmpty() || !err.isEmpty(); }, real * 1000 + 45000)); QCOMPARE(err, QString()); }
            else if (qEnvironmentVariableIsSet("PONTELLA_IDLE")) { // with real capture, but control stays here: to test devices and clipboard from outside
                QTRY_VERIFY_WITH_TIMEOUT(s.remoteControl(), 15000);
                s.switchControl(false);
                QTest::qWait(real * 1000);
            }
            else if (visible) testVisible(s, real);
            else {
                QTRY_VERIFY_WITH_TIMEOUT(s.remoteControl(), 15000);
                for (int i = 0; i < real; ++i) {
                    // Mouse in circles so there is something moving to show
                    for (int j = 0; j < 100; ++j) { Q_EMIT input->mouseMoved(j < 50 ? 6 : -6, j % 50 < 25 ? 6 : -6); QTest::qWait(10); }
                    for (auto *v : s.displays()) { const auto m = v->stats(); qInfo("%s: %dx%d, %d fps, %.1f ms, %s, center #%06x", qPrintable(v->title()), m.size.width(), m.size.height(), m.frames, m.ms, m.hw ? "gpu" : "cpu", m.center & 0xffffff); }
                }
                if (QGuiApplication::platformName() != "offscreen") for (auto *v : s.displays()) QVERIFY(v->stats().size.isValid());
                if (meter) qInfo("speakers: %.1f s audio, rms %.0f", meter->count / 96000, std::sqrt(meter->sum / qMax(1., meter->count)));
                if (all) {
                    auto *cb = QGuiApplication::clipboard();
                    qInfo("camera on: %d, mic open: %d", s.cameraActive(), s.micActive()); // should already be off
                    QTRY_COMPARE_WITH_TIMEOUT(cb->text(), QString::fromUtf8("from laptop: ñ €"), 5000);
                    QTemporaryDir t;
                    QDir().mkpath(t.path() + "/test folder/empty");
                    QVERIFY(writeFile(t.path() + "/test folder/deeper/test copy.bin", QByteArray(120 << 20, 'x')));
                    auto *m = new QMimeData;
                    m->setUrls({QUrl::fromLocalFile(t.path() + "/test folder")});
                    cb->setMimeData(m);
                    QTRY_VERIFY_WITH_TIMEOUT(s.fileTransfer()->waiting(), 5000); // ignore whatever fires on its own
                    QElapsedTimer took;
                    took.start();
                    s.fileTransfer()->sendPending();
                    QVERIFY(waitUntil([&] { return s.fileTransfer()->notice() == FileTransfer::Notice::Sent; }, 30000));
                    qInfo("120 MB folder sent in %lld ms", (long long)took.elapsed());
                    // And one back, if someone copies there
                    const auto back = [&] { const auto u = cb->mimeData() ? cb->mimeData()->urls() : QList<QUrl>(); return u.isEmpty() ? QString() : u[0].toLocalFile(); };
                    for (int i = 0; i < 100 && !back().endsWith("back"); ++i) QTest::qWait(100);
                    qInfo("back: %s, \"%s\"", qPrintable(QFileInfo(back()).fileName()), readFile(back() + "/inside/ñ.txt").constData());
                }
                Q_EMIT input->mouseButton(272, true);
                Q_EMIT input->mouseButton(272, false);
                QTest::qWait(500);
                for (const quint16 c : {30, 39}) { Q_EMIT input->keyEvent(c, true); QTest::qWait(60); Q_EMIT input->keyEvent(c, false); } // A and Ñ
                Q_EMIT input->mouseWheel(-120, 0);
                QTest::qWait(700);
                input->switchControl(false); // the pointer must return to a screen on the other peer
                QTest::qWait(1000);
            }
            if (!a.reasons.isEmpty()) return;
        }
        QTRY_VERIFY(ms.size() >= 2);
        qInfo("latency %.1f ms", ms.last()[0].toDouble());
        if (peer) a.net.closeLink();
        QTRY_COMPARE(a.reasons, QList{Link::CloseReason::User});
    }
    // PONTELLA_DEVICES=1: turns on the real camera and mic for a few seconds and plays a soft tone. Measures only: saves nothing
    void devices()
    {
        const auto what = qEnvironmentVariable("PONTELLA_DEVICES");
        if (what.isEmpty()) QSKIP("manual only: opens real camera and microphone");
        if (what == "virtual") { // virtual camera, session after session: some versions of v4l2loopback don't release it cleanly
            for (int i = 0; i < 5; ++i) {
                QTemporaryDir t;
                QVERIFY2(VirtualCamera::create(t.path()), qPrintable(QString("attempt %1").arg(i + 1)));
                QTest::qWait(300);
            }
            return;
        }
        if (what == "camera") {
            QString id;
            for (const auto &c : Camera::list()) {
                qInfo("available camera: %s", qPrintable(c.name));
                if (c.name.contains(qEnvironmentVariable("PONTELLA_WHICH", "HD 2MP"))) id = c.id;
            }
            QVERIFY(!id.isEmpty());
            auto cam = Camera::create(id);
            Decoder d(false);
            QJsonObject rep;
            int frames = 0, bad = 0, luma = 0;
            qint64 first = 0, last = 0, maxGap = 0;
            QSize size;
            QElapsedTimer t;
            connect(cam.get(), &Camera::report, this, [&](const QJsonObject &o) { rep = o; });
            connect(cam.get(), &Camera::frame, this, [&](bool, const QByteArray &h) {
                bool error = false;
                const auto *a = d.decode(h, &error);
                if (error || !a) { ++bad; return; }
                if (!frames++) first = t.elapsed(); else maxGap = qMax(maxGap, t.elapsed() - last);
                last = t.elapsed();
                size = {a->width, a->height};
                luma = a->data[0][a->height / 2 * a->linesize[0] + a->width / 2];
            });
            t.start();
            cam->setActive(true);
            QTest::qWait(5000);
            cam->setActive(false);
            const int end = frames;
            qInfo("camera: %dx%d, first at %lld ms, %d frames (%.1f/s), %d bad, max gap %lld ms, luma %d", size.width(), size.height(), (long long)first, frames, (frames - 1) * 1000. / qMax<qint64>(1, last - first), bad, (long long)maxGap, luma);
            qInfo("controls: %s", QJsonDocument(rep).toJson(QJsonDocument::Compact).constData());
            QTest::qWait(700);
            QCOMPARE(frames, end);
            QVERIFY(frames > 40 && !bad);
            return;
        }
        auto mic = AudioInput::create();
        auto spk = AudioOutput::create();
        // Mic with tone during second half
        int chunks = 0;
        double rms[2] = {}, sum = 0;
        int count = 0;
        connect(mic.get(), &AudioInput::chunk, this, [&](const QByteArray &p) {
            ++chunks;
            const auto *m = reinterpret_cast<const qint16 *>(p.constData());
            for (int i = 0; i < p.size() / 2; ++i) sum += double(m[i]) * m[i];
            count += int(p.size() / 2);
        });
        mic->setOpen(true);
        QTest::qWait(2500);
        rms[0] = count ? std::sqrt(sum / count) : 0;
        sum = count = 0;
        QElapsedTimer tone;
        tone.start();
        for (int k = 0; k < 150; ++k) {
            QByteArray p(480 * 4, 0);
            auto *m = reinterpret_cast<qint16 *>(p.data());
            for (int i = 0; i < 480; ++i) {
                const double sec = (k * 480 + i) / 48000.;
                m[i * 2] = m[i * 2 + 1] = qint16(1600 * std::sin(6.283185307 * 440 * sec) * std::min({1., sec * 10, (1.5 - sec) * 10}));
            }
            spk->play(p);
            while (tone.elapsed() < (k + 1) * 10) QTest::qWait(1);
        }
        QTest::qWait(300);
        rms[1] = count ? std::sqrt(sum / count) : 0;
        mic->setOpen(false);
        const int openChunks = chunks;
        qInfo("microphone: %d chunks of 20 ms, rms silent %.1f and with tone %.1f (of 32768)", chunks, rms[0], rms[1]);
        QTest::qWait(300);
        QCOMPARE(chunks, openChunks);
        QVERIFY(chunks > 150);
    }
    // PONTELLA_VISIBLE=seconds: takes over this PC's real screens, keyboard and mouse; the other peer is fake
    void visible()
    {
        const int seconds = qEnvironmentVariableIntValue("PONTELLA_VISIBLE");
        if (!seconds || !Capture::available()) QSKIP("manual only: takes over real screens");
        PeerSide lender, user;
        pairPeers(lender, user);
        QStringList log;
        Session::Parts pu;
        pu.target = [&] { return std::make_unique<FakeTarget>(&log, true); };
        std::unique_ptr<Session> su;
        connect(&user.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&user.net, pu); });
        lender.net.connectTo(user.self.fingerprint(), Role::Lend);
        QTRY_VERIFY(user.requested);
        user.net.link()->reply(true);
        QTRY_VERIFY(lender.opened);
        {
            Session s(&lender.net, {});
            testVisible(s, seconds);
        }
        if (QTest::currentTestFailed()) return;
        lender.net.closeLink();
        QTest::qWait(200);
        int dx = 0, dy = 0;
        for (const auto &h : log) if (h.startsWith("move")) { dx += h.section(' ', 1, 1).toInt(); dy += h.section(' ', 2, 2).toInt(); }
        qInfo("motion: %lld events, sum %d,%d", (long long)log.filter("move").size(), dx, dy);
        QVERIFY(log.filter("move").size() > seconds * 30);
        QVERIFY(qAbs(dx) < 40 && qAbs(dy) < 40); // goes and comes back: nothing lost along the way
        for (const char *q : {"button 272 1", "button 272 0", "key 30 1", "key 30 0", "wheel -120 0"}) QCOMPARE(log.count(QString(q)), 1);
        QCOMPARE(log.filter("control 0").size(), 4);
        QHash<QString, int> down;
        for (const auto &h : log) if (h.startsWith("key") || h.startsWith("button")) down[h.section(' ', 0, 1)] += h.endsWith('1') ? 1 : -1;
        for (const int n : down) QCOMPARE(n, 0);
    }
    void layouts()
    {
        QCOMPARE(Monitor::fit({1920, 1080}, {1920, 1080}), QRect(0, 0, 1920, 1080));
        QCOMPARE(Monitor::fit({1920, 1080}, {1919, 1079}), QRect(0, 0, 1919, 1079));
        QCOMPARE(Monitor::fit({1280, 800}, {1920, 1080}), QRect(96, 0, 1728, 1080));
        QCOMPARE(Monitor::fit({1080, 1920}, {1920, 1080}), QRect(656, 0, 607, 1080));
        QCOMPARE(Monitor::fit({}, {1920, 1080}), QRect(0, 0, 1920, 1080));
        // The other's second monitor, to the right of its 1920 one, goes right of the 1366 laptop; and left goes left
        const Monitor self{0, 0, 1366, 768, "eDP-1"};
        const QRect r(100, 50, 1366, 768);
        const auto place = [&](Monitor m, QList<QRect> local) { return Layouts::placeBeside({Monitor{0, 0, 1366, 768, "eDP-1"}, m}, r, local); };
        QCOMPARE(place({1366, -200, 1920, 1080}, {r}), (QList<QPoint>{{1466, -150}}));
        QCOMPARE(place({-1920, 0, 1920, 1080}, {r}), (QList<QPoint>{{-1820, 50}}));
        QCOMPARE(place({0, 768, 1920, 1080}, {r}), (QList<QPoint>{{100, 818}}));
        QCOMPARE(place({1366, 5000, 1920, 1080}, {r}), (QList<QPoint>{{1466, 718}}));
        QCOMPARE(place({1366, 0, 1920, 1080}, {r, QRect(1466, 50, 1000, 700)}), (QList<QPoint>{{2466, 50}}));
        QVERIFY(Layouts::signature({self}) != Layouts::signature({Monitor{0, 0, 1366, 768}}));
        PointerFence f;
        int n = -1;
        QVERIFY(!f.active());
        f.setBounds({QRectF(0, 0, 100, 100), QRectF(100, 0, 100, 50)});
        QCOMPARE(f.move(-500, 0, &n), QPointF(0, 50));
        QCOMPARE(n, 0);
        QCOMPARE(f.move(150, -10, &n), QPointF(150, 40));
        QCOMPARE(n, 1);
        QCOMPARE(f.move(0, 500, &n).y(), 49.);
    }
    void hyprlandCapturePolicy()
    {
        const QSize size(1280, 720);
        QVERIFY(!hyprWaitForDamage(1, size, size, false));
        QVERIFY(!hyprWaitForDamage(2, {}, size, false));
        QVERIFY(hyprWaitForDamage(2, size, size, false));
        QVERIFY(!hyprWaitForDamage(2, size, size, true));
        QVERIFY(!hyprWaitForDamage(2, size, {640, 480}, false));
    }
    void hyprlandLayout()
    {
        // Extending: new displays start right of the local desktop, keeping their relative offsets
        const QList<Monitor> peers{Monitor{0, 0, 1280, 720}, Monitor{1280, -200, 1920, 1080}};
        const QList<QRect> local{QRect(0, 0, 1600, 1000)};
        const auto placed = extendPositions(peers, local);
        QCOMPARE(placed, (QList<QPoint>{{1600, 200}, {2880, 0}}));
        const QRect virtualRect(placed[0], QSize(1280, 720));
        QCOMPARE(virtualRect.left(), local[0].right() + 1);
        QVERIFY(!virtualRect.intersects(local[0])); // zero overlap, touching edges
        // The whole bounding box of local monitors counts, including negative coordinates
        const QList<QRect> desktop{QRect(-1600, 100, 1000, 800), QRect(0, 50, 1600, 1000)};
        QCOMPARE(extendPositions({Monitor{500, 200, 640, 480}}, desktop), (QList<QPoint>{{1600, 50}}));
        QVERIFY(extendPositions({Monitor{0, 0, 640, 480, "eDP-2"}}, desktop).isEmpty());
        // Mirror/Mixed: the first monitor already exists and is not placed again; unnamed ones go beside it
        const Monitor mirror{0, 0, 1600, 1000, "eDP-2"};
        const Monitor extra{1600, 0, 1280, 720};
        QCOMPARE(Layouts::placeBeside({mirror, extra}, QRect(0, 0, 1600, 1000), {QRect(0, 0, 1600, 1000)}), (QList<QPoint>{{1600, 0}}));
        QCOMPARE(Layouts::placeBeside({mirror, extra}, QRect(0, 0, 1600, 1000), {QRect(0, 0, 1600, 1000), QRect(1600, 0, 800, 600)}), (QList<QPoint>{{2400, 0}}));
        // PointerFence keeps the pointer inside the mirrored rectangles, including an offset one
        HyprPointerFence f;
        int n = -1;
        f.setBounds({QRectF(1600, 0, 1600, 1000)});
        QVERIFY(f.active());
        QCOMPARE(f.move(-4000, -4000, &n), QPointF(1600, 0));
        QCOMPARE(n, 0);
        QCOMPARE(f.move(9000, 9000, &n), QPointF(3199, 999));
        f.setBounds({QRectF(0, 0, 1600, 1000), QRectF(1600, 0, 1280, 720)});
        QCOMPARE(f.move(-4000, 0, &n), QPointF(0, 500));
        QCOMPARE(n, 0);
        QCOMPARE(f.move(1600, 0, &n), QPointF(1600, 500));
        QCOMPARE(n, 1);
        QCOMPARE(f.move(5000, 5000, &n), QPointF(2879, 719));
        QCOMPARE(n, 1);
        f.setBounds({});
        QVERIFY(!f.active());
        // Empty rectangles keep slot indices stable and are ignored by the fence
        f.setBounds({QRectF(), QRectF(1600, 0, 360, 640)});
        QVERIFY(f.active());
        QCOMPARE(f.move(-4000, -4000, &n), QPointF(1600, 0));
        QCOMPARE(n, 1);
        QCOMPARE(f.move(9000, 9000, &n), QPointF(1959, 639));
        QCOMPARE(n, 1);
        f.center();
        QCOMPARE(f.move(0, 0, &n), QPointF(1780, 320));
        QCOMPARE(n, 1);
        f.setBounds({QRectF(), QRectF()});
        QVERIFY(!f.active());
        QCOMPARE(f.move(10, 20, &n), QPointF(10, 20));
        QCOMPARE(n, -1);
        QVERIFY(hyprOwnsOutput("Pontella-1", 0, 0));
        QVERIFY(!hyprOwnsOutput("Pontella-1", 4, 5));
        QVERIFY(!hyprOwnsOutput("Pontella-1", -1, -1));
        QVERIFY(!hyprOwnsOutput("HDMI-A-1", 1, 1));
        QVERIFY(isPontellaOutput("Pontella-1"));
        QVERIFY(isPontellaOutput("Pontella-4"));
        QVERIFY(!isPontellaOutput("Pontella-5"));
        QVERIFY(!isPontellaOutput("Pontella-01"));
        QVERIFY(!isPontellaOutput("Pontella-work"));
        QVERIFY(!isPontellaOutput(kOutputPrefix));
        QVERIFY(!isPontellaOutput(QStringLiteral("XPontella-1")));
        QVERIFY(!isPontellaOutput(QStringLiteral("pontella-1")));
        QVERIFY(!isPontellaOutput(QStringLiteral("Pontella2-1")));
        QVERIFY(!isPontellaOutput(QStringLiteral("eDP-2")));
        QVERIFY(!isPontellaOutput(QString()));
        // Logical geometry divides by scale first, then swaps axes for odd transforms
        QCOMPARE(logicalMonitorSize(2560, 1600, 1.6, 0), QSize(1600, 1000));
        QCOMPARE(logicalMonitorSize(2560, 1600, 1.6, 2), QSize(1600, 1000));
        QCOMPARE(logicalMonitorSize(2560, 1600, 1.6, 1), QSize(1000, 1600));
        QCOMPARE(logicalMonitorSize(2560, 1600, 1.6, 3), QSize(1000, 1600));
        QCOMPARE(logicalMonitorSize(1280, 720, 2, 1), QSize(360, 640));
        QCOMPARE(logicalMonitorSize(1280, 720, 2, 3), QSize(360, 640));
        QCOMPARE(logicalMonitorSize(640, 480, 0, 0), QSize(640, 480));
    }
    void modes_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<int>("lent");
        QTest::addColumn<int>("local");
        QTest::addColumn<bool>("lenderCalls");
        QTest::addColumn<QStringList>("opens");
        for (const bool q : {true, false}) {
            const auto row = [q](const char *n) -> auto & { return QTest::addRow("%s%s", n, q ? "" : "Reverse"); };
            row("extend") << 0 << 2 << 1 << q << QStringList{"create 640x480 at 0", "create 800x600 at 640"};
            row("mirrorOne") << 1 << 2 << 1 << q << QStringList{"P0 500x400 at 0"};
            row("mirrorTwo") << 1 << 2 << 3 << q << QStringList{"P0 500x400 at 0", "P1 500x400 at 500"};
            row("mixed") << 2 << 2 << 2 << q << QStringList{"P0 500x400 at 0", "create 800x600 at 500"};
            row("mixedOne") << 2 << 1 << 1 << q << QStringList{"P0 500x400 at 0"};
            row("noDisplay") << 1 << 1 << 0 << q << QStringList{};
        }
    }
    void modes()
    {
        QFETCH(int, mode);
        QFETCH(int, lent);
        QFETCH(int, local);
        QFETCH(bool, lenderCalls);
        QFETCH(QStringList, opens);
        PeerSide p, u;
        pairPeers(p, u);
        QStringList log;
        QString err;
        NullCapture *input = nullptr;
        Session::Parts pp, pu;
        pp.monitors = [&] { return QList<Monitor>{{0, 0, 640, 480, "A"}, {640, 0, 800, 600, "B"}}.first(lent); };
        pp.capture = [&] { auto c = std::make_unique<NullCapture>(); input = c.get(); return c; };
        pp.hidden = true;
        pu.monitors = [&] { QList<Monitor> l; for (int i = 0; i < local; ++i) l << Monitor{i * 500, 0, 500, 400, QString("P%1").arg(i)}; return l; };
        pu.target = [&] { return std::make_unique<FakeTarget>(&log); };
        std::unique_ptr<Session> sp, su;
        connect(&p.net, &Network::opened, this, [&] { sp = std::make_unique<Session>(&p.net, pp); });
        connect(&u.net, &Network::opened, this, [&] { su = std::make_unique<Session>(&u.net, pu); connect(su.get(), &Session::failed, this, [&](const QString &t) { err = t; }); });
        auto &caller = lenderCalls ? p : u, &callee = lenderCalls ? u : p;
        caller.net.connectTo(callee.self.fingerprint(), lenderCalls ? Role::Lend : Role::Use, Mode(mode));
        QTRY_VERIFY(callee.requested);
        QCOMPARE(callee.net.link()->mode(), Mode(mode));
        callee.net.link()->reply(true);
        if (opens.isEmpty()) { QTRY_VERIFY(err.contains("Try Extend")); QTRY_VERIFY(!p.net.link()); return; }
        QTRY_VERIFY(sp && sp->remoteControl());
        QCOMPARE(log.mid(0, opens.size() + 1), QStringList{QString("open %1").arg(opens.size())} + opens);
        QCOMPARE(sp->monitorCount(), opens.size());
        QCOMPARE(sp->displays().size(), opens.size());
        for (int i = 0; i < opens.size(); ++i) QTRY_VERIFY(log.contains(QString("start %1").arg(i)));
        // The 500x400 image is displayed at 600x480: the mouse moves slower, losing nothing along the way
        for (int i = 0; i < 6; ++i) Q_EMIT input->mouseMoved(1, -1);
        const auto sumX = [&] { int x = 0; for (const auto &h : log) if (h.startsWith("move")) x += h.section(' ', 1, 1).toInt(); return x; };
        QTRY_VERIFY(sumX() >= (mode ? 4 : 6));
        QTest::qWait(50);
        QVERIFY(sumX() == 6 || (mode && sumX() < 6));
        QTest::qWait(500);
        QVERIFY(u.net.link() && p.net.link());
        QCOMPARE(log.filter(QRegularExpression("^start ")).size(), opens.size());
        p.net.closeLink();
    }
private:
    // What is shown, in both themes and both sizes: nothing overflows horizontally. With PONTELLA_SCREENSHOTS, also screenshots
    static QStringList tabOrder(Window &v)
    {
        QStringList l;
        for (auto *w = v.nextInFocusChain(); w != &v; w = w->nextInFocusChain()) if (w->isVisible() && w->isEnabled() && w->focusPolicy() & Qt::TabFocus) l << (w->accessibleName().isEmpty() ? w->property("text").toString() : w->accessibleName());
        return l;
    }
    void snapshot(Window &v, const QString &name, const QString &lang = {})
    {
        const auto dir = qEnvironmentVariable("PONTELLA_SCREENSHOTS");
        if (!dir.isEmpty()) v.m_addresses->setText(Window::tr("This computer") + " · 192.0.2.10");
        for (const QSize t : {QSize(480, 480), QSize(680, 520), QSize(960, 600)}) {
            v.resize(t);
            QTest::qWait(30);
            // Changing columns reparents controls. The scroll area can fit before
            // the next layout pass assigns the labels and buttons their heights.
            const auto isTextControl = [&v](QWidget *w) {
                return w->isVisible() && w->parentWidget() != &v && (qobject_cast<QLabel *>(w) || qobject_cast<QAbstractButton *>(w));
            };
            const auto layoutError = [&]() -> QString {
                for (auto *r : v.findChildren<QScrollArea *>()) if (r->isVisible() && r->widget()->width() > r->viewport()->width())
                    return QString("%1 in %2").arg(r->widget()->width()).arg(r->viewport()->width());
                for (auto *w : v.findChildren<QWidget *>()) if (isTextControl(w)) {
                    if (!w->parentWidget()->rect().contains(w->geometry())) return QString("overflows \"%1\"").arg(w->accessibleName());
                    const int required = w->hasHeightForWidth() ? w->heightForWidth(w->width()) : 0;
                    if (w->height() < required)
                        return QString("clipped \"%1\" (%2 px high, needs %3 at width %4)").arg(w->property("text").toString()).arg(w->height()).arg(required).arg(w->width());
                }
                return {};
            };
            QString error;
            const bool fits = QTest::qWaitFor([&] {
                error = layoutError();
                return error.isEmpty();
            }, 2000);
            QVERIFY2(fits, qPrintable(QString("%1 at %2: %3").arg(name).arg(t.width()).arg(error)));
            if (lang.isEmpty()) for (auto *w : v.findChildren<QWidget *>()) if (isTextControl(w))
                QVERIFY2(!(w->property("text").toString() + w->accessibleName()).contains(QRegularExpression("[áéíóúñ¿¡«»]")), qPrintable(QString("%1: untranslated \"%2\"").arg(name, w->property("text").toString())));
            if (!dir.isEmpty()) for (const bool dark : {false, true}) { v.applyTheme(dark); QTest::qWait(10); v.grab().save(QString("%1/%2-%3-%4.png").arg(dir, name, dark ? "dark" : "light").arg(t.width())); }
        }
    }
private Q_SLOTS:
    void languageChoice()
    {
        QCOMPARE(Language::choose({}), QString());
        QCOMPARE(Language::choose({"it-IT"}), QString());
        QCOMPARE(Language::choose({"en-US", "es-ES"}), QString());
        QCOMPARE(Language::choose({"en-GB", "de-DE"}), QString());
        QCOMPARE(Language::choose({"es-ES"}), QString("es"));
        QCOMPARE(Language::choose({"es-MX"}), QString("es"));
        QCOMPARE(Language::choose({"it-IT", "es-ES"}), QString("es"));
        QCOMPARE(Language::choose({"fr-FR", "es-ES"}), QString("fr"));
        QCOMPARE(Language::choose({"fr-CA"}), QString("fr"));
        QCOMPARE(Language::choose({"pt-BR"}), QString("pt_BR"));
        QCOMPARE(Language::choose({"pt-PT"}), QString("pt_BR"));
        QCOMPARE(Language::choose({"pt"}), QString("pt_BR"));
        QCOMPARE(Language::choose({"zh-Hant-TW"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-Hant-HK"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-Hant"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-TW"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh_TW"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-HK"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-MO"}), QString("zh_TW"));
        QCOMPARE(Language::choose({"zh-Hans-CN"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh-Hans-SG"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh-Hans"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh-CN"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh_CN"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh-SG"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"zh"}), QString("zh_CN"));
        QCOMPARE(Language::choose({"ja-JP"}), QString("ja"));
        QCOMPARE(Language::choose({"ja"}), QString("ja"));
        QCOMPARE(Language::choose({"de-DE"}), QString("de"));
        QCOMPARE(Language::choose({"de-AT"}), QString("de"));
        QCOMPARE(Language::choose({"de-CH"}), QString("de"));
        QCOMPARE(Language::choose({"ru-RU"}), QString("ru"));
        QCOMPARE(Language::choose({"ru"}), QString("ru"));
        QCOMPARE(Language::choose({"pl-PL", "de-DE", "fr-FR"}), QString("de"));
        QCOMPARE(Language::choose({"", "ja-JP"}), QString("ja"));
        for (const char *code : Language::All) {
            QTranslator t;
            QVERIFY2(t.load(QStringLiteral(":/i18n/pontella_%1.qm").arg(QLatin1String(code))), code);
            QVERIFY2(!t.translate("Window", "Connect").isEmpty(), code);
        }
    }
    void languageMenu()
    {
        const QLocale prevLocale;
        const auto restore = qScopeGuard([prevLocale] { delete qApp->findChild<QTranslator *>("language"); QLocale::setDefault(prevLocale); });
        PeerSide a;
        Window v(&a.self, &a.net, {});
        QSignalSpy chosen(&v, &Window::languageChosen);
        const auto l = v.m_languages->actions();
        QCOMPARE(l.size(), qsizetype(std::size(Language::All)) + 3); // plus automatic, the separator and English
        QVERIFY(l[0]->isChecked());
        for (const auto &n : Language::Names) {
            const auto it = std::find_if(l.begin(), l.end(), [&](QAction *x) { return x->text() == QString::fromUtf8(n.name); });
            QVERIFY(it != l.end());
            (*it)->trigger();
            QVERIFY((*it)->isChecked() && !l[0]->isChecked());
            QCOMPARE(a.self.language(), QString(n.code));
            QString error;
            Identity reopened(a.self.dir());
            QVERIFY(reopened.prepare(&error));
            QCOMPARE(reopened.language(), QString(n.code));
            Language::apply(a.self.language());
            QCOMPARE(Window::tr("Connect") == QString("Connect"), QString(n.code) == "en");
            QCOMPARE(qApp->findChildren<QTranslator *>("language").size(), QString(n.code) == "en" ? 0 : 1);
        }
        QCOMPARE(chosen.size(), int(std::size(Language::Names)));
        l.last()->trigger();
        QCOMPARE(chosen.size(), int(std::size(Language::Names))); // already chosen
        l[0]->trigger();
        QVERIFY(a.self.language().isEmpty() && chosen.size() == int(std::size(Language::Names)) + 1);
        v.m_pages->setCurrentIndex(Window::Message);
        QVERIFY(!v.m_languages->isEnabled());
        v.m_pages->setCurrentIndex(Window::Home);
        QVERIFY(v.m_languages->isEnabled());
    }
    void translations()
    {
        const QDir i18nDir(QFileInfo(QFINDTESTDATA("color.h264")).dir().filePath("../i18n"));
        const auto extract = [](const QString &s, const QRegularExpression &re) {
            QStringList out;
            for (auto it = re.globalMatch(s); it.hasNext();) out << it.next().captured(0);
            return out;
        };
        const QRegularExpression placeholderRe(QStringLiteral("%\\d+")), htmlRe(QStringLiteral("<[^>]+>"));
        QSet<QPair<QString, QString>> baseline;
        for (const char *raw : Language::All) {
            const QString code = QString::fromLatin1(raw);
            QFile f(i18nDir.filePath(QStringLiteral("pontella_%1.ts").arg(code)));
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
            QTranslator qm;
            QVERIFY2(qm.load(QStringLiteral(":/i18n/pontella_%1.qm").arg(code)), raw);
            QXmlStreamReader xml(&f);
            QString ctx, src, trText, trType;
            bool inMessage = false;
            QSet<QPair<QString, QString>> seen;
            while (!xml.atEnd()) {
                xml.readNext();
                if (xml.isStartElement()) {
                    const auto name = xml.name();
                    if (name == u"name" && !inMessage) ctx = xml.readElementText();
                    else if (name == u"message") { inMessage = true; src.clear(); trText.clear(); trType.clear(); }
                    else if (name == u"source" && inMessage) src = xml.readElementText();
                    else if (name == u"translation" && inMessage) {
                        trType = xml.attributes().value("type").toString();
                        trText = xml.readElementText();
                    }
                } else if (xml.isEndElement() && xml.name() == u"message") {
                    inMessage = false;
                    const QByteArray label = QStringLiteral("%1 [%2] %3").arg(code, ctx, src).toUtf8();
                    QVERIFY2(trType.isEmpty(), label.constData());
                    QVERIFY2(!trText.trimmed().isEmpty(), label.constData());
                    QStringList sp = extract(src, placeholderRe), tp = extract(trText, placeholderRe);
                    sp.sort();
                    tp.sort();
                    QVERIFY2(sp == tp, label.constData());
                    QVERIFY2(extract(src, htmlRe) == extract(trText, htmlRe), label.constData());
                    QVERIFY2(src.count('\n') == trText.count('\n'), label.constData());
                    const bool srcEllipsis = src.endsWith(QChar(0x2026)) || src.endsWith("...");
                    const bool trEllipsis = trText.endsWith(QChar(0x2026)) || trText.endsWith("...");
                    QVERIFY2(srcEllipsis == trEllipsis, label.constData());
                    const bool srcColon = src.trimmed().endsWith(':');
                    const bool trColon = trText.trimmed().endsWith(':') || trText.trimmed().endsWith(QChar(0xff1a));
                    QVERIFY2(srcColon == trColon, label.constData());
                    if (ctx == "Desk" && src.contains(" · ")) QVERIFY2(trText.contains(" · "), label.constData());
                    QVERIFY2(!qm.translate(ctx.toUtf8().constData(), src.toUtf8().constData()).isEmpty(), label.constData());
                    seen.insert({ctx, src});
                }
            }
            QVERIFY2(!xml.hasError(), qPrintable(code + ": " + xml.errorString()));
            if (baseline.isEmpty()) baseline = seen;
            else QCOMPARE(seen, baseline);
        }
        QVERIFY(baseline.size() >= 280);
    }

#ifdef Q_OS_MACOS
    // Two endpoints over loopback. Inspect Core Graphics events in memory.
    void macVirtualSession()
    {
        if (qEnvironmentVariableIntValue("PONTELLA_VIRTUAL_MAC") != 1)
            QSKIP("opt in: create two temporary displays");
        QVERIFY(QGuiApplication::platformName() == "cocoa");
        QVERIFY(Mac::hasVirtualDisplays() && Mac::canControl() && Mac::canRecord());
        PeerSide user, lender;
        pairPeers(user, lender);
        const auto activeDisplays = [] {
            CGDirectDisplayID ids[32];
            uint32_t n = 0;
            QSet<quint32> r;
            if (CGGetActiveDisplayList(32, ids, &n) == kCGErrorSuccess)
                for (uint32_t i = 0; i < n; ++i) r.insert(ids[i]);
            return r;
        };
        const auto before = activeDisplays();
        QVERIFY(!before.isEmpty());
        const auto primary = CGMainDisplayID();
        struct Event {
            CGEventType type;
            CGEventFlags flags;
            QPointF position;
            int key;
        };
        QList<Event> events;
        bool useTestCursor = false;
        QPointF testCursor;
        NullCapture *input = nullptr;
        FakeLocalInput *local = nullptr;
        Session::Parts pu, pl;
        pu.hidden = pl.hidden = true;
        pu.localInput = [&] { auto p = std::make_unique<FakeLocalInput>(); local = p.get(); return p; };
        pu.target = [&] {
            return Mac::targetWithoutInput([&](CGEventRef e) {
                events << Event{CGEventGetType(e), CGEventGetFlags(e), QPointF::fromCGPoint(CGEventGetLocation(e)),
                                int(CGEventGetIntegerValueField(e, kCGKeyboardEventKeycode))};
            }, [&] {
                if (useTestCursor) return testCursor;
                CGPoint p{};
                if (auto *ev = CGEventCreate(nullptr)) { p = CGEventGetLocation(ev); CFRelease(ev); }
                return QPointF::fromCGPoint(p);
            });
        };
        pl.monitors = [] { return QList<Monitor>{{0, 0, 800, 600}, {800, 0, 1024, 768}}; };
        pl.capture = [&] { auto c = std::make_unique<NullCapture>(); input = c.get(); return c; };
        std::unique_ptr<Session> su, sl;
        QString error;
        connect(&lender.net, &Network::opened, this, [&] { sl = std::make_unique<Session>(&lender.net, pl); });
        connect(&user.net, &Network::opened, this, [&] {
            su = std::make_unique<Session>(&user.net, pu);
            connect(su.get(), &Session::failed, this, [&](const QString &e) { error = e; });
        });
        user.net.connectTo(lender.self.fingerprint(), Role::Use, Mode::Extend);
        QTRY_VERIFY(lender.requested);
        lender.net.link()->reply(true);
        QTRY_VERIFY_WITH_TIMEOUT(!error.isEmpty() || (sl && sl->monitorCount() == 2 && sl->remoteControl() && !events.isEmpty()
                                 && !sl->displays()[1]->videoSize().isEmpty()), 18000);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(CGMainDisplayID(), primary);
        QCOMPARE(sl->displays()[0]->videoSize(), QSize(800, 600));
        QCOMPARE(sl->displays()[1]->videoSize(), QSize(1024, 768));
        const auto added = activeDisplays() - before;
        QCOMPARE(added.size(), 2);
        const auto displayAt = [&](const QPointF &p) {
            for (const auto i : added) if (CGRectContainsPoint(CGDisplayBounds(i), p.toCGPoint())) return i;
            return quint32(0);
        };
        QCOMPARE(events.first().type, kCGEventMouseMoved);
        const auto first = displayAt(events.first().position);
        QVERIFY(first);
        events.clear();
        Q_EMIT input->mouseMoved(600, 0);
        Q_EMIT input->keyEvent(42, true);
        Q_EMIT input->keyEvent(30, true);
        Q_EMIT input->mouseButton(0x110, true);
        Q_EMIT input->mouseMoved(10, -5);
        input->switchControl(false);
        QTRY_COMPARE(events.size(), 8);
        const auto second = displayAt(events[0].position);
        QVERIFY(second && second != first);
        QCOMPARE(events[1].type, kCGEventFlagsChanged);
        QCOMPARE(events[1].key, 56);
        QVERIFY(events[1].flags & kCGEventFlagMaskShift);
        QCOMPARE(events[2].type, kCGEventKeyDown);
        QCOMPARE(events[2].key, 0);
        QVERIFY(events[2].flags & kCGEventFlagMaskShift);
        QCOMPARE(events[3].type, kCGEventLeftMouseDown);
        QCOMPARE(events[4].type, kCGEventLeftMouseDragged);
        QCOMPARE(events[4].position - events[0].position, QPointF(10, -5));
        QCOMPARE(events[5].type, kCGEventKeyUp);
        QCOMPARE(events[5].key, 0);
        QVERIFY(events[5].flags & kCGEventFlagMaskShift);
        QCOMPARE(events[6].type, kCGEventFlagsChanged);
        QCOMPARE(events[6].key, 56);
        constexpr CGEventFlags modifiers = kCGEventFlagMaskControl | kCGEventFlagMaskShift |
            kCGEventFlagMaskAlternate | kCGEventFlagMaskCommand;
        QCOMPARE(events[6].flags & modifiers, CGEventFlags(0));
        QCOMPARE(events[7].type, kCGEventLeftMouseUp);
        QCOMPARE(events[7].flags & modifiers, CGEventFlags(0));
        events.clear();
        // The owner moves the real pointer while local input pauses remote control; returning resumes from there.
        const auto movedId = *std::find_if(added.cbegin(), added.cend(), [&](quint32 id) { return id != first; });
        const auto movedBounds = CGDisplayBounds(movedId), firstBounds = CGDisplayBounds(first);
        QVERIFY(local);
        useTestCursor = true;
        testCursor = QPointF(CGRectGetMidX(movedBounds), CGRectGetMidY(movedBounds));
        input->switchControl(true);
        // sl knows immediately; wait until the Mac target has actually received control and emitted its first move.
        QTRY_VERIFY(su->remoteControl());
        QTRY_VERIFY(!events.isEmpty());
        QCOMPARE(events.last().type, kCGEventMouseMoved);
        QCOMPARE(events.last().position, testCursor);
        QCOMPARE(displayAt(events.last().position), movedId);
        events.clear();
        // Both mouse and keyboard privileges are withdrawn by local activity, as happens in a real session.
        Q_EMIT local->used();
        QVERIFY(su->localInputActive());
        // The owner moves to the other shared display only after local priority has begun.
        testCursor = QPointF(CGRectGetMidX(firstBounds), CGRectGetMidY(firstBounds));
        Q_EMIT input->keyEvent(31, true);
        Q_EMIT input->keyEvent(31, false);
        QTest::qWait(100);
        QVERIFY(events.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(!su->localInputActive(), Session::LocalGraceMs + 1500);
        QTRY_COMPARE(events.size(), 1);
        QCOMPARE(events.first().type, kCGEventMouseMoved);
        QCOMPARE(events.first().position, testCursor);
        QCOMPARE(displayAt(events.first().position), first);
        events.clear();
        // Posted moves are asynchronous: the real cursor reported by macOS can still be on the old display.
        testCursor = QPointF(CGRectGetMidX(firstBounds), CGRectGetMidY(firstBounds));
        Q_EMIT input->mouseMoved(600, 0);
        QTRY_COMPARE(events.size(), 1);
        QCOMPARE(events.first().type, kCGEventMouseMoved);
        QCOMPARE(displayAt(events.first().position), movedId);
        const auto crossed = events.first().position;
        events.clear();
        Q_EMIT input->mouseWheel(120, 0);
        Q_EMIT input->mouseButton(0x110, true);
        Q_EMIT input->mouseButton(0x110, false);
        QTRY_COMPARE(events.size(), 3);
        QCOMPARE(events[0].type, kCGEventScrollWheel);
        QCOMPARE(events[1].type, kCGEventLeftMouseDown);
        QCOMPARE(events[2].type, kCGEventLeftMouseUp);
        QCOMPARE(events[1].position, crossed);
        QCOMPARE(displayAt(events[1].position), movedId);
        events.clear();
        // In Extend mode the owner may stay on the Mac's own screen, outside every shared virtual display.
        const auto ownBounds = CGDisplayBounds(primary);
        testCursor = QPointF(CGRectGetMidX(ownBounds), CGRectGetMidY(ownBounds));
        Q_EMIT local->used();
        QVERIFY(su->localInputActive());
        QTest::qWait(100);
        QVERIFY(events.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(!su->localInputActive(), Session::LocalGraceMs + 1500);
        QTest::qWait(100);
        QVERIFY(events.isEmpty());
        // A wheel has no position of its own, so it must first return to the last remote point.
        Q_EMIT input->mouseWheel(120, 0);
        QTRY_COMPARE(events.size(), 2);
        QCOMPARE(events[0].type, kCGEventMouseMoved);
        QCOMPARE(events[0].position, crossed);
        QCOMPARE(events[1].type, kCGEventScrollWheel);
        events.clear();
        // Restore a cursor over a shared display for the pointer-while-keyboard-disabled checks below.
        testCursor = QPointF(CGRectGetMidX(movedBounds), CGRectGetMidY(movedBounds));
        su->allowInput(false, true);
        input->switchControl(true);
        Q_EMIT input->mouseMoved(20, 10);
        Q_EMIT input->keyEvent(31, true);
        Q_EMIT input->keyEvent(31, false);
        QTRY_COMPARE(events.size(), 2);
        QCOMPARE(events[0].type, kCGEventKeyDown);
        QCOMPARE(events[1].type, kCGEventKeyUp);
        su->allowInput(true, false);
        QTRY_COMPARE(events.size(), 3);
        QCOMPARE(events.last().type, kCGEventMouseMoved);
        QCOMPARE(events.last().position, testCursor);
        QCOMPARE(displayAt(events.last().position), movedId);
        events.clear();
        Q_EMIT input->keyEvent(30, true);
        Q_EMIT input->keyEvent(30, false);
        Q_EMIT input->mouseWheel(120, 0);
        Q_EMIT input->mouseButton(0x111, true);
        QTRY_COMPARE(events.size(), 2);
        QCOMPARE(events[0].type, kCGEventScrollWheel);
        QCOMPARE(events[1].type, kCGEventRightMouseDown);
        QCOMPARE(displayAt(events[1].position), movedId);
        su->allowInput(false, true);
        QTRY_COMPARE(events.size(), 3);
        QCOMPARE(events.last().type, kCGEventRightMouseUp);
        Q_EMIT input->keyEvent(29, true);
        QTRY_COMPARE(events.size(), 4);
        QCOMPARE(events.last().type, kCGEventFlagsChanged);
        QVERIFY(events.last().flags & kCGEventFlagMaskControl);
        Q_EMIT input->keyEvent(103, true);
        QTRY_COMPARE(events.size(), 5);
        QCOMPARE(events.last().type, kCGEventKeyDown);
        QCOMPARE(events.last().key, Mac::macKey(103));
        QVERIFY(events.last().flags & kCGEventFlagMaskNumericPad);
        QVERIFY(events.last().flags & kCGEventFlagMaskSecondaryFn);
        QVERIFY(events.last().flags & kCGEventFlagMaskControl);
        Q_EMIT input->keyEvent(103, false);
        QTRY_COMPARE(events.size(), 6);
        QCOMPARE(events.last().type, kCGEventKeyUp);
        QVERIFY(events.last().flags & kCGEventFlagMaskSecondaryFn);
        user.net.closeLink();
        QTRY_VERIFY(!lender.net.link());
        su.reset();
        sl.reset();
        QCOMPARE(events.size(), 7);
        QCOMPARE(events.last().type, kCGEventFlagsChanged);
        QCOMPARE(events.last().key, 59);
        QCOMPARE(events.last().flags & modifiers, CGEventFlags(0));
        QTRY_VERIFY_WITH_TIMEOUT(activeDisplays() == before, 6000);
        QCOMPARE(CGMainDisplayID(), primary);
    }

    // Permission prompts must precede connecting and saving auto-accept.
    void macPermissions()
    {
        PeerSide user, lender;
        pairPeers(user, lender);
        Session::Parts parts;
        parts.monitors = [] { return QList<Monitor>{{0, 0, 1280, 720, "test"}}; };
        Window a(&user.self, &user.net, parts);
        Window::MacPermissions status{false, true};
        a.m_queryPermissions = [&] { return status; };
        a.show();
        a.openSetup(lender.self.fingerprint());
        QCOMPARE(a.chosenRole(), Role::Use);
        a.m_connectBtn->click();
        QPointer<QDialog> d = a.findChild<QDialog *>("macPermissions");
        QVERIFY(d && d->isVisible());
        QVERIFY(!user.net.link() && !lender.net.link());
        const auto enabled = [&](const char *text) {
            for (auto *b : d->findChildren<QPushButton *>())
                if (b->text() == Window::tr(text)) return b->isEnabled();
            return false;
        };
        QVERIFY(enabled("Allow screen recording"));
        QVERIFY(!enabled("Accessibility allowed"));
        d->reject();
        QTRY_VERIFY(!d);
        // Lending requires neither of those permissions.
        a.m_dirRadio[1]->click();
        a.m_connectBtn->click();
        QTRY_VERIFY(lender.requested);
        QVERIFY(!a.findChild<QDialog *>("macPermissions"));
        user.net.closeLink();
        QTRY_VERIFY(!lender.net.link());
        status = {true, false};
        lender.net.connectTo(user.self.fingerprint(), Role::Lend, Mode::Mirror);
        QTRY_VERIFY(user.requested && a.m_yesBtn->isEnabled());
        a.m_rememberCheck->setChecked(true);
        a.m_yesBtn->click();
        d = a.findChild<QDialog *>("macPermissions");
        QVERIFY(d && d->isVisible() && enabled("Allow accessibility"));
        QVERIFY(!a.m_rememberCheck->isChecked() && !user.self.autoAccept(lender.self.fingerprint(), Role::Use));
        QVERIFY(!a.m_session && !lender.opened);
        d->reject();
        QTRY_VERIFY(!d);
        a.m_noBtn->click();
        QTRY_VERIFY(!user.net.link() && !lender.net.link());
    }

    void macReceiver_data()
    {
        QTest::addColumn<QString>("lang");
        QTest::newRow("en") << QString();
        for (const char *code : Language::All) QTest::newRow(code) << QString::fromLatin1(code);
    }

    // Real channels over loopback with synthetic audio and video.
    void macReceiver()
    {
        QFETCH(QString, lang);
        const QLocale prevLocale;
        if (!lang.isEmpty()) Language::apply(lang);
        const auto removeTranslator = qScopeGuard([prevLocale] { delete qApp->findChild<QTranslator *>(); QLocale::setDefault(prevLocale); });
        const QString prefix = (lang.isEmpty() ? QString() : lang + "-") + "mac-";
        PeerSide user, lender;
        user.self.m_name = "MacBook";
        lender.self.m_name = "Studio";
        pairPeers(user, lender);
        QStringList log;
        QByteArray music;
        QPointer<PatternCamera> camera;
        QPointer<FakeMicrophone> mic;
        QPointer<FakeTarget> target;
        Session::Parts pu, pl;
        pu.monitors = pl.monitors = [] { return QList<Monitor>{{0, 0, 640, 480, "monitor"}}; };
        pu.target = [&] { auto p = std::make_unique<FakeTarget>(&log); target = p.get(); return p; };
        pu.virtualCamera = [] { return VirtualCamera::create({}); };
        pl.hidden = true;
        pl.capture = [] { return std::make_unique<NullCapture>(); };
        pl.speakers = [&] { return std::make_unique<FakeSpeakers>(&music); };
        pl.microphone = [&] { auto p = std::make_unique<FakeMicrophone>(); mic = p.get(); return p; };
        Window a(&user.self, &user.net, pu), b(&lender.self, &lender.net, pl);
        a.m_queryPermissions = [] { return Window::MacPermissions{true, true}; };
        // Avoid enumerating physical cameras during window construction.
        b.m_parts.camera = [&] { auto p = std::make_unique<PatternCamera>(); camera = p.get(); return p; };
        a.show();
        a.openSetup(lender.self.fingerprint());
        QCOMPARE(a.chosenRole(), Role::Use);
        QCOMPARE(a.chosenMode(), Mode::Mirror);
        a.m_connectBtn->click();
        QTRY_VERIFY(lender.requested);
        lender.net.link()->reply(true);
        QTRY_VERIFY(target && camera && mic && b.m_session && b.m_session->remoteControl());
        QVERIFY(a.m_remoteDevices->isVisible() && a.m_cameraBtn->isVisible());
        QVERIFY(!a.m_inUseBox->isVisible() && !camera->t.isActive() && !mic->open);
        QTRY_VERIFY(([&] { Q_EMIT target->systemAudio("pcm"); QTest::qWait(20); return music.contains("pcm"); })());
        snapshot(a, prefix + "receiver", lang);
        const auto findViewer = []() -> DisplayWindow * {
            for (auto *w : qGuiApp->topLevelWindows())
                if (w->isVisible()) if (auto *p = qobject_cast<DisplayWindow *>(w)) return p;
            return nullptr;
        };
        a.m_cameraBtn->click();
        QPointer<DisplayWindow> viewer = findViewer();
        QVERIFY(viewer && a.m_camRow->isVisible());
        QTRY_VERIFY(viewer && viewer->videoSize() == QSize(1280, 720));
        QVERIFY(camera->t.isActive());
        snapshot(a, prefix + "camera", lang);
        QVERIFY(viewer->close());
        QTRY_VERIFY(!camera->t.isActive() && !viewer && !a.m_camRow->isVisible());
        a.m_cameraBtn->click();
        QTRY_VERIFY(camera->t.isActive());
        Q_EMIT camera->report({{"error", "test"}});
        QTRY_VERIFY(!camera->t.isActive() && a.m_cameraWarning->isVisible());
        snapshot(a, prefix + "warning", lang);
        a.m_cameraBtn->click();
        QTRY_VERIFY(camera->t.isActive() && !a.m_cameraWarning->isVisible());
        a.m_cameraBtn->click();
        QTRY_VERIFY(!camera->t.isActive());
        a.m_cameraBtn->click();
        QTRY_VERIFY(camera->t.isActive() && !mic->open);
        viewer = findViewer();
        QVERIFY(viewer && a.close());
        QTRY_VERIFY(!user.net.link() && !lender.net.link());
        QTRY_VERIFY(!target && !camera && !mic && !viewer);
        QVERIFY(log.contains("close"));
    }
#endif
    void windowsAfterDrop()
    {
        PeerSide a, b;
        pairPeers(a, b);
        QStringList log;
        Session::Parts p;
        p.monitors = [] { return QList<Monitor>{{0, 0, 640, 480, "own"}}; };
        p.capture = [] { return std::make_unique<NullCapture>(); };
        p.target = [&] { return std::make_unique<FakeTarget>(&log); };
        p.hidden = true;
        QTemporaryDir t;
        p.receiveDir = t.path();
        p.clipboard = true;
        FakeClipboard ca, cb;
        p.capture = [&] { return std::make_unique<ClipboardCapture>(&ca); };
        p.target = [&] { auto d = std::make_unique<FakeTarget>(&log); d->clip = &cb; return d; };
        QTcpServer web;
        int checks = 0;
        QVERIFY(web.listen(QHostAddress::LocalHost));
        connect(&web, &QTcpServer::newConnection, this, [&] {
            auto *s = web.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, this, [&checks, s] { s->readAll(); ++checks; s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 2\r\n\r\n{}"); s->disconnectFromHost(); });
        });
        Updater upd("prueba");
        upd.m_baseUrl = QString("http://127.0.0.1:%1").arg(web.serverPort());
        upd.setEnabled(true);
        QTRY_COMPARE(checks, 1);
        Window va(&a.self, &a.net, p, &upd), vb(&b.self, &b.net, p);
        va.show();
        QVERIFY(va.m_checkNow->isEnabled());
        va.dialPeer(b.self.fingerprint(), Role::Lend, Mode::Mirror);
        QTRY_VERIFY(b.requested);
        b.net.link()->reply(true);
        QTRY_VERIFY(va.m_session && va.m_session->remoteControl());
        QCOMPARE(va.m_pages->currentIndex(), int(Window::Connected));
        QVERIFY(!va.m_checkNow->isEnabled());
        va.m_keyboardCheck->click(); // disabled items stay disabled after reconnecting
        vb.m_clipCheck->click();
        log.clear();
        b.requested = false;
        a.net.link()->m_sock->abort();
        QTRY_VERIFY(va.m_pages->currentIndex() == Window::Message && va.m_kind == Window::Kind::Dropped);
        QVERIFY(va.m_retryBar->isVisible() && !va.m_yesBtn->isVisible() && va.m_dropClock.isValid());
        QTRY_VERIFY(log.contains("close") && log.contains("open 1") && log.contains("own 640x480 at 0"));
        QTRY_VERIFY(va.m_session && va.m_session->remoteControl());
        QVERIFY(!b.requested && !va.m_dropClock.isValid());
        QVERIFY(!va.m_keyboardCheck->isChecked() && va.m_mouseCheck->isChecked() && va.m_clipCheck->isChecked() && !vb.m_clipCheck->isChecked() && !vb.m_session->shareClipboard());
        QTRY_VERIFY(!va.m_session->peerSharesClipboard());
        QCOMPARE(va.m_pages->currentIndex(), int(Window::Connected));
        QCOMPARE(checks, 1); // reconnecting is not the end of the session
        // With the other peer closed, retries can be canceled
        b.net.m_server.close();
        a.net.link()->m_sock->abort();
        QTRY_VERIFY(va.m_kind == Window::Kind::Dropped && va.m_pages->currentIndex() == Window::Message);
        QTest::qWait(400);
        QVERIFY(va.m_retryBar->value() > 0);
        va.m_noBtn->click();
        QTRY_COMPARE(va.m_pages->currentIndex(), int(Window::Home));
        QTest::qWait(900);
        QVERIFY(!a.net.link() && va.m_pages->currentIndex() == Window::Home);
        QTRY_COMPARE(checks, 2);
        QVERIFY(va.m_checkNow->isEnabled());
        va.dialPeer(b.self.fingerprint(), Role::Lend, Mode::Mirror);
        QTRY_VERIFY(va.m_kind == Window::Kind::Failed);
        QCOMPARE(va.m_msgText->text(), Window::reasonText(Link::CloseReason::Dropped, b.self.name()));
        QVERIFY(va.m_yesBtn->isVisible() && va.m_noBtn->isVisible());
        va.m_yesBtn->click();
        QCOMPARE(va.m_kind, Window::Kind::Calling);
        QTRY_VERIFY(va.m_kind == Window::Kind::Failed);
    }
    void windows_data()
    {
        QTest::addColumn<QString>("nameA");
        QTest::addColumn<QString>("nameB");
        QTest::addColumn<QString>("lang");
        QTest::newRow("normal") << "Ana's laptop" << "Living room PC" << "";
        QTest::newRow("long") << "LAPTOP-WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" << "The <b>big</b> & old computer in the office" << "";
        QTest::newRow("es") << "Portátil de Ana" << "PC del salón" << "es";
        QTest::newRow("es-long") << "PORTATIL-WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" << "<b>El & ordenador</b> grande del despacho" << "es";
        QTest::newRow("pt_BR") << "Notebook da Ana" << "PC da sala" << "pt_BR";
        QTest::newRow("zh_CN") << "小安的笔记本" << "客厅台式机" << "zh_CN";
        QTest::newRow("zh_TW") << "小安的筆電" << "客廳桌機" << "zh_TW";
        QTest::newRow("ja") << "アンのノート PC" << "リビングの PC" << "ja";
        QTest::newRow("de") << "Anas Laptop" << "Wohnzimmer-PC" << "de";
        QTest::newRow("de-long") << "LAPTOP-WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" << "Der <b>große</b> & sehr alte Computer im Büro" << "de";
        QTest::newRow("fr") << "Portable d'Ana" << "PC du salon" << "fr";
        QTest::newRow("ru") << "Ноутбук Анны" << "Компьютер в гостиной" << "ru";
        QTest::newRow("ru-long") << "НОУТБУК-ЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩЩ" << "<b>Большой</b> & старый компьютер в офисе" << "ru";
    }
    void windows()
    {
#ifdef Q_OS_WIN
        QApplication::setFont(QFont("Segoe UI", 9)); // the real one: without a screen, Qt picks a narrower one
#endif
        QFETCH(QString, nameA);
        QFETCH(QString, nameB);
        QFETCH(QString, lang);
        const QString prefix = QString(QTest::currentDataTag()) == "normal" ? "" : QString(QTest::currentDataTag()) + "-";
        const bool isShort = !prefix.contains("long");
        const QLocale prevLocale;
        if (!lang.isEmpty()) Language::apply(lang);
        const auto removeTr = qScopeGuard([prevLocale] { delete qApp->findChild<QTranslator *>(); QLocale::setDefault(prevLocale); });
        if (lang.isEmpty()) QCOMPARE(Window::tr("Connect"), QString("Connect"));
        else QVERIFY(Window::tr("Connect") != QString("Connect"));
        const auto snap = [&](Window &v, const QString &name) { snapshot(v, name, lang); };
        const auto t = [](const char *x) { return Window::tr(x); };
        PeerSide a, b;
        a.self.m_name = nameA;
        b.self.m_name = nameB;
        QStringList log;
        int monCount = 2;
        FakeVirtualCamera *camera = nullptr;
        FakeVirtualAudio *audio = nullptr;
        FakeLocalInput *local = nullptr;
        Session::Parts parts;
        parts.localInput = [&] { auto m = std::make_unique<FakeLocalInput>(); local = m.get(); return m; };
        parts.monitors = [&] { QList<Monitor> l; for (int i = 0; i < monCount; ++i) l << Monitor{i * 640, 0, 640, 480, QString("own%1").arg(i)}; return l; };
        parts.capture = [] { return std::make_unique<NullCapture>(); };
        parts.target = [&] { return std::make_unique<FakeTarget>(&log); };
        parts.virtualCamera = [&] { auto c = std::make_unique<FakeVirtualCamera>(); camera = c.get(); return c; };
        parts.virtualAudio = [&] { auto s = std::make_unique<FakeVirtualAudio>(); audio = s.get(); return s; };
        parts.hidden = parts.clipboard = true;
        FakeClipboard ca, cb;
        QTemporaryDir copied;
        QStringList notices;
        parts.notify = [&](const QString &title, const QString &x) { notices << title + "|" + x; };
        parts.receiveDir = copied.path() + "/received";
        parts.target = [&] { auto d = std::make_unique<FakeTarget>(&log); d->clip = &ca; return d; };
        parts.capture = [&] { return std::make_unique<ClipboardCapture>(&cb); };
        Updater upd("prueba");
        Window va(&a.self, &a.net, parts, &upd), vb(&b.self, &b.net, parts);
        // Fake devices, set afterwards so it doesn't inspect real ones
        vb.m_parts.camera = [] { return std::make_unique<FakeCamera>(); };
        vb.m_parts.microphone = [] { return std::make_unique<FakeMicrophone>(); };
        for (auto *v : {&va, &vb}) {
            v->m_camCombo->addItems({"Logitech C920", "Integrated camera with a rather long name (04f2:b6d9)"});
            v->m_camCombo->setCurrentIndex(isShort ? 0 : 1);
            v->m_camBox->show();
            v->m_addressTimer.stop();
            v->show();
        }
        QVERIFY(va.m_empty->isVisible() && !va.m_pairedBox->isVisible());
        snap(va, prefix + "6-empty");
        const auto see = [&](PeerSide &on, const QByteArray &fp, const QString &name, quint16 port) { on.net.record(QJsonDocument(QJsonObject{{"pontella", 1}, {"id", Network::idOf(fp)}, {"nombre", name}, {"sistema", "linux"}, {"puerto", port}}).toJson(), QHostAddress("127.0.0.1")); };
        see(a, b.self.fingerprint(), nameB, b.net.port());
        QVERIFY(!va.m_empty->isVisible() && va.m_nearbyBox->isVisible());
        QVERIFY(!va.m_updateRow.box->isVisible());
        upd.m_version = "0.3.0";
        upd.m_totalBytes = 100;
        upd.setState(Updater::State::Available);
        QVERIFY(va.m_updateRow.box->isVisible() && va.m_updateRow.button->isVisible());
        snap(va, prefix + "0-update");
        upd.m_received = 40;
        upd.setState(Updater::State::Downloading);
        QCOMPARE(va.m_updateRow.bar->value(), 400);
        snap(va, prefix + "0-downloading");
        upd.setState(Updater::State::Installing);
        QVERIFY(!va.m_pairBtn->isEnabled() && !va.m_updateRow.button->isVisible() && a.net.m_busy);
        snap(va, prefix + "0-installing");
        upd.fail(Updater::Error::Install);
        QVERIFY(va.m_pairBtn->isEnabled() && !a.net.m_busy);
        snap(va, prefix + "0-failed");
        upd.setState(Updater::State::Idle);
        QVERIFY(!va.m_updateRow.box->isVisible());
        Q_EMIT upd.checked(Updater::CheckResult::UpToDate);
        QVERIFY(va.m_banner->isVisible() && va.m_bannerTimer.isActive());
        snap(va, prefix + "0-up-to-date");
        va.m_bannerTimer.start(1);
        QTRY_VERIFY(!va.m_banner->isVisible());
        Q_EMIT upd.checked(Updater::CheckResult::Failed);
        QVERIFY(va.m_banner->isVisible() && !va.m_bannerTimer.isActive());
        va.showHome();
        const auto clickBtn = [](Window &v, const QString &label, const QString &acc = {}) { for (auto *q : v.findChildren<QPushButton *>()) if (q->isVisible() && q->text() == label && (acc.isEmpty() || q->accessibleName() == acc)) { if (!QTest::qWaitFor([q] { return q->isEnabled(); }, 2000)) return false; q->click(); return true; } return false; };
        // Manual address only pairs, and reports bad input without leaving the screen
        QVERIFY(clickBtn(va, t("Pair by IP")));
        QVERIFY(va.m_addrEdit->isVisible());
        va.m_addrEdit->setText("not an ip");
        QVERIFY(clickBtn(va, t("Pair"), t("Pair with that IP address")));
        QVERIFY(va.m_banner->isVisible() && !a.net.link());
        snap(va, prefix + "1b-home-banner");
        va.m_addrEdit->clear();
        QVERIFY(clickBtn(va, t("Pair by IP")));
        QVERIFY(!va.m_addrEdit->isVisible());
        QVERIFY(clickBtn(va, t("Pair"), t("Pair with “%1”").arg(Identity::sanitize(nameB))));
        QVERIFY(va.m_pages->currentIndex() == Window::Message && va.m_kind == Window::Kind::Calling);
        QTRY_VERIFY(!a.code.isEmpty() && !b.code.isEmpty());
        QCOMPARE(va.m_codeLabel->text(), vb.m_codeLabel->text());
        // A stray Enter accepts nothing
        QVERIFY(va.focusWidget() == va.m_noBtn);
        QVERIFY(vb.focusWidget() == vb.m_noBtn);
        QCOMPARE(va.m_msgText->textFormat(), Qt::PlainText);
        snap(va, prefix + "3-pair");
        QVERIFY(clickBtn(va, t("Yes, it matches")));
        QVERIFY(!va.m_yesBtn->isEnabled());
        snap(va, prefix + "3b-waiting");
        QVERIFY(clickBtn(vb, t("Yes, it matches")));
        QTRY_VERIFY(a.paired && b.paired);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        see(a, QByteArray(32, 'x'), isShort ? lang == "es" ? "Portátil del estudio" : "Studio laptop" : nameA, 1234);
        a.self.save({QByteArray(32, 'y'), isShort ? lang == "es" ? "Sobremesa de Marta" : "Marta's desktop" : nameB, "windows", "127.0.0.1", 1});
        snap(va, prefix + "1-home");
        {
            const QString first = a.self.peers()[0].name, second = a.self.peers()[1].name, third = a.net.discovered()[0].id == Network::idOf(QByteArray(32, 'x')) ? a.net.discovered()[0].name : a.net.discovered()[1].name;
            const QStringList list{first, second, third};
            const QStringList actions{t("Forget “%1”").arg(first), t("Connect to “%1”").arg(first)};
            QCOMPARE(tabOrder(va), QStringList(t("Camera you lend")) + list + QStringList(t("Pair by IP")) + actions);
            va.resize(480, 480);
            QTRY_COMPARE(tabOrder(va), QStringList(t("Camera you lend")) + list + actions + QStringList(t("Pair by IP")));
            va.resize(960, 600);
            // A discovery refresh keeps both the selection and keyboard focus.
            const auto secondKey = "p" + QString::fromLatin1(a.self.peers()[1].fingerprint.toHex());
            for (auto *q : va.findChildren<QPushButton *>()) if (q->isVisible() && q->property("key").toString() == secondKey) {
                q->setFocus();
                q->click();
            }
            va.rebuildLists();
            QTRY_VERIFY(va.focusWidget() && va.focusWidget()->isVisible() && va.focusWidget()->accessibleName() == second);
            QCOMPARE(va.m_homeName->text(), second);
            QCOMPARE(va.m_homeKey, secondKey);
            QCOMPARE(va.focusWidget()->property("key").toString(), secondKey);
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        Q_EMIT QGuiApplication::styleHints()->colorSchemeChanged(Qt::ColorScheme::Light);
        QCOMPARE(colors().bg.name(), QString("#f4f7fb"));
        Q_EMIT QGuiApplication::styleHints()->colorSchemeChanged(Qt::ColorScheme::Dark);
        QCOMPARE(colors().bg.name(), QString("#111926"));
#endif
        QVERIFY(clickBtn(va, t("Forget"), t("Forget “%1”").arg(a.self.peers()[1].name)));
        QVERIFY(va.focusWidget() == va.m_noBtn);
        QCOMPARE(a.self.peers().size(), 2);
        snap(va, prefix + "8-forget");
        QVERIFY(clickBtn(va, t("Forget")));
        QCOMPARE(a.self.peers().size(), 1);
        QCOMPARE(va.m_pages->currentIndex(), int(Window::Home));

        const auto connectPeer = [&] { return clickBtn(va, t("Connect"), t("Connect to “%1”").arg(a.self.peers()[0].name)); };
        a.net.setCapabilities(true, false);
        QVERIFY(connectPeer());
        QVERIFY(va.m_dirRadio[1]->isVisible() && va.m_dirRadio[1]->isChecked() && !va.m_dirRadio[0]->isVisible());
        QVERIFY(clickBtn(va, t("← Back")));
        a.net.setCapabilities(true, true);
        QVERIFY(connectPeer());
        QVERIFY(va.m_dirRadio[0]->isChecked() && va.m_modeRadio[0]->isChecked() && va.m_modeRadio[0]->isVisible() && !va.m_lastUsed->isVisible());
        QCOMPARE(tabOrder(va), (QStringList{t("Back"), t("Use its monitors"), t("Lend it mine"), t("Extend"), t("Mirror"), t("Mirror and extend"), t("Connect now")}));
        const char *const modeNames[] = {"extend", "mirror", "mixed"};
        for (const int d : {0, 1}) for (int m = 0; m < 3; ++m) {
            va.m_dirRadio[d]->click();
            va.m_modeRadio[m]->click();
            QVERIFY(va.m_dirRadio[d]->isChecked() && va.m_modeRadio[m]->isChecked());
            const auto first = d ? a.self.peers().first().name : a.self.name();
            const auto second = d ? a.self.name() : a.self.peers().first().name;
            const auto displays = m == 0 ? "2" : m == 2 && d ? "1, 2" : "1";
            QVERIFY(va.m_desk->accessibleDescription().startsWith(first + " · 1 / " + second + " · " + displays + ". "));
            snap(va, prefix + "2-" + (d ? "lend-" : "use-") + modeNames[m]);
        }
        monCount = 1;
        va.refreshDesk();
        QVERIFY(va.m_explain->text().contains(t("You only have one monitor: it shows the screen of %1 and there is none left to extend it.").arg(t("“%1”").arg(a.self.peers()[0].name))));
        snap(va, prefix + "2-lend-mixed-1");
        monCount = 4;
        va.refreshDesk();
        snap(va, prefix + "2-lend-mixed-4");
        va.m_dirRadio[0]->click();
        snap(va, prefix + "2-use-mixed-4");
        // Four local monitors tell us nothing about the remote count.
        QVERIFY(va.m_desk->accessibleDescription().contains(a.self.name() + " · 1 / " + a.self.peers().first().name + " · 1. "));
        monCount = 2;
        // Check the initial state before a slow event loop can also deliver the unlock timeout.
        bool blockedOnRequest = false;
        connect(&b.net, &Network::requested, &vb, [&] {
            blockedOnRequest = !vb.m_yesBtn->isEnabled() && vb.m_acceptDelay.isActive();
        }, Qt::SingleShotConnection);
        QVERIFY(clickBtn(va, t("Connect now")));
        QCOMPARE(va.m_kind, Window::Kind::Calling);
        snap(va, prefix + "7c-calling");
        QTRY_VERIFY(b.requested);
        QCOMPARE(b.net.link()->mode(), Mode::Mixed);
        QCOMPARE(b.net.link()->role(), Role::Lend);
        QVERIFY(a.self.peers().first().role.isEmpty()); // still waiting for acceptance
        QVERIFY(vb.focusWidget() == vb.m_noBtn);
        QVERIFY(blockedOnRequest);
        QTRY_VERIFY(vb.m_yesBtn->isEnabled());
        snap(vb, prefix + "4-request");
        vb.m_rememberCheck->setChecked(true);
        QVERIFY(clickBtn(vb, t("Accept")));
        QTRY_VERIFY(a.opened && b.opened);
        QVERIFY(b.self.autoAccept(a.self.fingerprint(), Role::Lend) && !b.self.autoAccept(a.self.fingerprint(), Role::Use));
        QVERIFY(b.self.peers().first().role.isEmpty()); // receiving a call does not set an outgoing preference
        // Selection is remembered, including after connecting and reopening the app
        { Identity other(a.dir.path()); QString e; QVERIFY(other.prepare(&e)); QCOMPARE(other.peers()[0].mode, Mode::Mixed); QCOMPARE(other.peers()[0].role, QString("usar")); }
        QTRY_VERIFY(log.contains("start 0") && log.contains("start 1"));
        QVERIFY(!va.m_inUseBox->isVisible() && !vb.m_inUseBox->isVisible());
        QTRY_VERIFY(vb.m_session->remoteControl());
        QVERIFY(!vb.m_switchBtn->isVisible() && !va.m_switchBtn->isVisible());
        snap(va, prefix + "5-use");
        QVERIFY(va.m_mouseCheck->isVisible() && va.m_mouseCheck->isChecked() && va.m_keyboardCheck->isChecked());
        va.m_mouseCheck->click();
        QVERIFY(!va.m_session->allowMouse() && va.m_session->allowKeyboard());
        QTRY_VERIFY(!vb.m_session->peerAllowsMouse() && vb.m_session->peerAllowsKeyboard());
        va.m_keyboardCheck->click();
        QTRY_VERIFY(!vb.m_session->peerAllowsKeyboard());
        vb.m_clipCheck->click();
        QTRY_VERIFY(!va.m_session->peerSharesClipboard() && va.m_clipNote->isVisible());
        snap(vb, prefix + "5-lend-off");
        snap(va, prefix + "5-use-noclip");
        vb.m_clipCheck->click();
        QTRY_VERIFY(va.m_session->peerSharesClipboard() && !va.m_clipNote->isVisible() && !vb.m_clipNote->isVisible());
        {
            QVERIFY(!va.m_filesBox->isVisible());
            const QString first = copied.path() + (lang == "es" ? "/Vídeo de las vacaciones.mkv" : "/Holiday video.mkv"), second = copied.path() + (isShort ? "/Photos" : "/" + QString(120, 'W'));
            QVERIFY(writeFile(first, "x") && QFile::resize(first, 130 << 20) && writeFile(second + "/a.txt", "hello"));
            // Each send pauses at 100 MB until allowed to continue: on a fast machine it would finish before being checked
            struct Brake { std::atomic<int> released = 0; int sendNum = 0; quint32 id = 0; qint64 read = 0; };
            const auto brake = std::make_shared<Brake>();
            auto *disk = va.m_session->fileTransfer()->m_disk;
            const auto hold = connect(disk, &DiskWorker::chunkRead, disk, [brake](quint32 id, const QByteArray &d, bool) {
                if (id != brake->id) { brake->id = id; brake->read = 0; ++brake->sendNum; }
                brake->read += d.size();
                while (brake->read >= 100 << 20 && brake->sendNum > brake->released) QThread::msleep(5);
            }, Qt::DirectConnection);
            const auto release = qScopeGuard([&] { disconnect(hold); brake->released = 1000; }); // also if something fails: the thread must finish
            ca.setFiles({first, second});
            QTRY_VERIFY(va.m_pendingRow.button->isVisible());
            QVERIFY(!vb.m_filesBox->isVisible());
            snap(va, prefix + "9-pending");
            QVERIFY(clickBtn(va, t("Send")));
            QTRY_VERIFY(va.m_sendingRow.bar->value() > 50 && vb.m_recvRow.bar->value() > 50);
            QVERIFY(va.m_sendingRow.box->isVisible() && !va.m_pendingRow.box->isVisible() && vb.m_recvRow.box->isVisible());
            QVERIFY(clickBtn(vb, t("Cancel")));
            brake->released = 1;
            QTRY_VERIFY(!vb.m_recvRow.box->isVisible() && va.m_noticeRow.box->isVisible() && va.m_pendingRow.box->isVisible());
            snap(va, prefix + "9-canceled");
            QVERIFY(clickBtn(va, t("Send")));
            QTRY_VERIFY(vb.m_session->fileTransfer()->receiving().done > 50 << 20); // the bar may still hold progress from the canceled transfer
            // Paused progress for screenshots
            for (auto *v : {&va, &vb}) {
                auto *q = v->m_session->fileTransfer();
                q->blockSignals(true);
                const auto s = q->m_sending, r = q->m_receiving;
                auto &x = s.active ? q->m_sending : q->m_receiving;
                x.done = 74 << 20;
                x.bytesPerSec = 48 << 20;
                v->refreshFiles();
                snap(*v, prefix + (s.active ? "9-sending" : "9-receiving"));
                q->m_sending = s;
                q->m_receiving = r;
                q->blockSignals(false);
            }
            const int seq = vb.m_session->fileTransfer()->clipboardSeq();
            cb.setText("something else");
            QTRY_VERIFY(vb.m_session->fileTransfer()->clipboardSeq() != seq); // takes a moment to report it
            brake->released = 2;
            QTRY_VERIFY_WITH_TIMEOUT(vb.m_noticeRow.button->isVisible(), 30000);
            snap(vb, prefix + "9-aside");
            QVERIFY(clickBtn(vb, t("Put on clipboard")));
            QCOMPARE(cb.paths().size(), 2);
            QVERIFY(vb.m_noticeRow.box->isVisible() && !vb.m_noticeRow.button->isVisible());
            QTRY_VERIFY(va.m_session->fileTransfer()->notice() == FileTransfer::Notice::Sent || !va.m_noticeRow.box->isVisible());
            snap(vb, prefix + "9-ready");
            notices.clear();
            auto *q = vb.m_session->fileTransfer();
            q->m_slow = false;
            vb.notifyFiles();
            QVERIFY(notices.isEmpty());
            q->m_slow = true;
            vb.notifyFiles();
            QCOMPARE(notices.size(), 1);
            QVERIFY(notices[0].startsWith(t("Ready to paste") + "|"));
        }
        va.m_mouseCheck->click();
        va.m_keyboardCheck->click();
        Q_EMIT local->used();
        QCOMPARE(va.m_controlLabel->text(), t("You're in control: the other computer can't move anything."));
        snap(va, prefix + "5-use-local");
        QTRY_VERIFY(!va.m_session->localInputActive());
        QTRY_VERIFY(vb.m_session->peerAllowsMouse());
        // Retries until its channel is open
        QTRY_VERIFY((Q_EMIT camera->needed(true), vb.m_camRow->isVisible() && va.m_camRow->isVisible() && !vb.m_micRow->isVisible()));
        QTRY_VERIFY((Q_EMIT audio->micActive(true), vb.m_micRow->isVisible() && va.m_micRow->isVisible()));
        snap(va, prefix + "5-use-camera");
        vb.m_session->switchControl(false);
        QTRY_VERIFY(vb.m_switchBtn->isVisible());
        snap(vb, prefix + "5-lend");
        vb.m_switchBtn->click();
        QTRY_VERIFY(vb.m_session->remoteControl() && !vb.m_switchBtn->isVisible());
        Q_EMIT camera->needed(false);
        Q_EMIT audio->micActive(false);
        QTRY_VERIFY(!vb.m_inUseBox->isVisible() && !va.m_inUseBox->isVisible());
        QVERIFY(clickBtn(vb, t("Disconnect")));
        QTRY_VERIFY(!a.net.link());
        QTRY_COMPARE(va.m_pages->currentIndex(), 0);
        QTRY_COMPARE(vb.m_pages->currentIndex(), 0);
        snap(vb, prefix + "8-permission");
        QVERIFY(clickBtn(vb, t("Ask again")));
        QVERIFY(!b.self.autoAccept(a.self.fingerprint(), Role::Lend));
        QVERIFY(!clickBtn(vb, t("Ask again")));
        QVERIFY(va.m_changeMode->isVisible());
        QCOMPARE(va.m_homeDesk->accessibleDescription(), a.self.name() + " · 1 / " + a.self.peers().first().name + " · 1, 2");
        snap(va, prefix + "1c-repeat");
        QVERIFY(clickBtn(va, t("Change mode")));
        QVERIFY(va.m_modeRadio[2]->isChecked() && va.m_dirRadio[0]->isChecked() && va.m_lastUsed->isVisible());
        QVERIFY(va.m_desk->accessibleDescription().startsWith(va.m_homeDesk->accessibleDescription() + ". "));
        snap(va, prefix + "2-use-mixed-known");
        QVERIFY(clickBtn(va, t("← Back")));
        a.net.setCapabilities(true, false);
        QVERIFY(!va.canRepeat(a.self.peers().first()));
        a.net.setCapabilities(true, true);
        b.requested = false;
        QVERIFY(connectPeer());
        QCOMPARE(va.m_pages->currentIndex(), int(Window::Message));
        QCOMPARE(va.m_lastMode, Mode::Mixed);
        QCOMPARE(va.m_lastRole, Role::Use);
        QTRY_VERIFY(b.requested);
        vb.m_noBtn->click();
        QTRY_VERIFY(!a.net.link() && !b.net.link());
        va.showHome();
        // Rejecting a different direction and mode keeps the last successful choice, also on disk.
        QVERIFY(clickBtn(va, t("Change mode")));
        va.m_dirRadio[1]->click();
        va.m_modeRadio[1]->click();
        b.requested = false;
        QVERIFY(clickBtn(va, t("Connect now")));
        QTRY_VERIFY(b.requested);
        QCOMPARE(b.net.link()->role(), Role::Use);
        QCOMPARE(b.net.link()->mode(), Mode::Mirror);
        vb.m_noBtn->click();
        QTRY_VERIFY(!a.net.link() && !b.net.link());
        va.showHome();
        QCOMPARE(a.self.peers().first().role, toText(Role::Use));
        QCOMPARE(a.self.peers().first().mode, Mode::Mixed);
        {
            Identity restored(a.dir.path());
            QString error;
            QVERIFY(restored.prepare(&error));
            QCOMPARE(restored.peers().first().role, toText(Role::Use));
            QCOMPARE(restored.peers().first().mode, Mode::Mixed);
        }
        // Ones that depend on network failure, manually
        va.m_dialingName = a.self.peers()[0].name;
        va.m_lastPeer = a.self.peers()[0].fingerprint;
        va.m_forSession = true;
        va.m_dropClock.start();
        va.onClosed(Link::CloseReason::Dropped);
        va.m_retryTimer.stop();
        va.m_progressTimer.stop();
        va.m_retryBar->setValue(13000);
        snap(va, prefix + "7-reconnecting");
        va.m_dropClock.invalidate();
        va.onClosed(Link::CloseReason::Dropped);
        QCOMPARE(va.m_kind, Window::Kind::Failed);
        snap(va, prefix + "7b-error");
        QVERIFY(clickBtn(va, t("Back to start")));
        QCOMPARE(va.m_pages->currentIndex(), int(Window::Home));
    }
};
int main(int c, char **v)
{
    QApplication a(c, v);
    Tests p;
    const int r = QTest::qExec(&p, c, v);
    fflush(nullptr);
    _Exit(r); // same reason as in main.cpp
}
#include "tests.moc"
