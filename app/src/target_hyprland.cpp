// Virtual displays, keyboard, mouse and clipboard on Hyprland.
#include "clipboard.h"
#include "frame_encoder.h"
#include "hyprland.h"
#include "target_linux.h"
#include "wlr-screencopy.h"
#include "wlr-virtual-keyboard.h"
#include "wlr-virtual-pointer.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QMap>
#include <QScreen>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <linux/memfd.h>
#include <map>
#include <mutex>
#include <poll.h>
#include <set>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

// Hyprland IPC. Hyprland 0.57 rejects "keyword monitor" and needs the Lua eval fallback
QString hyprSocketPath()
{
    const auto sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty() || sig.contains('/') || sig == "." || sig == "..") return {};
    const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.startsWith('/')) return {};
    const QString path = runtime + "/hypr/" + sig + "/.socket.sock";
    struct stat st{};
    if (::lstat(path.toUtf8().constData(), &st) || !S_ISSOCK(st.st_mode) || st.st_uid != geteuid()) return {};
    return path;
}

QString hyprIpc(const QByteArray &cmd)
{
    constexpr int timeoutMs = 1500;
    constexpr int maxReply = 1 << 20;
    const QString path = hyprSocketPath();
    if (path.isEmpty()) return {};
    QLocalSocket s;
    s.connectToServer(path);
    if (!s.waitForConnected(timeoutMs)) return {};
    ucred peer{};
    socklen_t len = sizeof(peer);
    if (::getsockopt(int(s.socketDescriptor()), SOL_SOCKET, SO_PEERCRED, &peer, &len) || peer.uid != geteuid()) return {};
    s.setReadBufferSize(maxReply + 1);
    s.write(cmd);
    s.flush();
    const qintptr sd = s.socketDescriptor();
    if (sd >= 0) ::shutdown(int(sd), SHUT_WR);
    QByteArray out;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs && out.size() <= maxReply) {
        if (s.state() == QLocalSocket::UnconnectedState) break;
        if (s.bytesAvailable() > 0) {
            out += s.readAll();
            continue;
        }
        const int left = int(timeoutMs - timer.elapsed());
        if (left <= 0) break;
        if (!s.waitForReadyRead(left)) {
            if (s.bytesAvailable() > 0) out += s.readAll();
            break;
        }
        out += s.readAll();
    }
    if (s.bytesAvailable() > 0) out += s.readAll();
    s.disconnectFromServer();
    return out.size() <= maxReply ? QString::fromUtf8(out) : QString();
}

namespace {
struct HyprMonitor {
    QString name;
    int id = -1;
    int width = 0, height = 0;
    double refresh = 0;
    int x = 0, y = 0;
    double scale = 1;
    int transform = 0;
    bool disabled = false;
    QSize logical() const { return logicalMonitorSize(width, height, scale, transform); }
    QSize captureSize() const
    {
        if (transform % 2) return QSize(height, width);
        return QSize(width, height);
    }
};

bool hyprMonitors(QList<HyprMonitor> *out, bool all = false)
{
    if (out) out->clear();
    if (hyprSocketPath().isEmpty()) return false;
    const auto text = hyprIpc(all ? QByteArrayLiteral("j/monitors all") : QByteArrayLiteral("j/monitors"));
    const auto doc = QJsonDocument::fromJson(text.toUtf8());
    if (!doc.isArray()) return false;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        HyprMonitor m;
        m.name = o["name"].toString();
        m.id = o["id"].toInt(-1);
        m.width = o["width"].toInt();
        m.height = o["height"].toInt();
        m.refresh = o["refreshRate"].toDouble();
        m.x = o["x"].toInt();
        m.y = o["y"].toInt();
        m.scale = o["scale"].toDouble(1);
        m.transform = o["transform"].toInt();
        m.disabled = o["disabled"].toBool(false);
        if (m.scale <= 0) m.scale = 1;
        if (!m.name.isEmpty() && out) out->append(m);
    }
    return true;
}

QList<HyprMonitor> fetchMonitors()
{
    QList<HyprMonitor> all, l;
    if (!hyprMonitors(&all)) return l;
    for (const auto &m : all) if (!m.disabled && m.width > 0 && m.height > 0) l << m;
    return l;
}

const HyprMonitor *findMonitor(const QList<HyprMonitor> &l, const QString &name)
{
    for (const auto &m : l) if (m.name == name) return &m;
    return nullptr;
}

bool fetchCursorPos(QPointF *out)
{
    const auto text = hyprIpc("j/cursorpos");
    const auto o = QJsonDocument::fromJson(text.toUtf8()).object();
    if (!o.contains("x") || !o.contains("y")) return false;
    *out = QPointF(o["x"].toDouble(), o["y"].toDouble());
    return true;
}

QString luaQuote(const QString &s)
{
    QString e = s;
    e.replace('\\', "\\\\").replace('"', "\\\"");
    return "\"" + e + "\"";
}

QString hyprRefresh(double refresh)
{
    QString s = QString::number(refresh, 'f', 5);
    while (s.contains('.') && s.endsWith('0')) s.chop(1);
    if (s.endsWith('.')) s.chop(1);
    return s;
}

bool probeHyprEval()
{
    return hyprIpc(QByteArrayLiteral("eval return 1")).trimmed() == QStringLiteral("ok");
}

bool setHyprMonitor(const QString &output, int w, int h, double refresh, int x, int y, double scale, int transform, bool evalAvailable, QString *error = nullptr)
{
    if (output.isEmpty() || !std::all_of(output.cbegin(), output.cend(), [](QChar c) {
        return c.isLetterOrNumber() || c == '-' || c == '_' || c == '.';
    })) {
        if (error) *error = QStringLiteral("invalid connector name");
        return false;
    }
    const QString keyword = QStringLiteral("keyword monitor %1,%2x%3@%4,%5x%6,%7,%8")
        .arg(output).arg(w).arg(h).arg(hyprRefresh(refresh)).arg(x).arg(y)
        .arg(QString::number(scale, 'g', 10)).arg(transform);
    const QString response = hyprIpc(keyword.toUtf8()).trimmed();
    if (response == QStringLiteral("ok")) return true;
    if (!response.contains(QStringLiteral("unknown request"), Qt::CaseInsensitive)) {
        if (error) *error = response.isEmpty() ? QStringLiteral("no response") : response;
        return false;
    }
    // Hyprland 0.57 answers "unknown request" to keyword monitor, so use its Lua interface as a fallback
    if (!evalAvailable) {
        if (error) *error = QStringLiteral("keyword monitor is not supported and Lua eval is unavailable");
        return false;
    }
    const QString cmd = QStringLiteral("eval hl.monitor({ output = %1, mode = \"%2x%3@%4\", position = \"%5x%6\", scale = %7, transform = %8 })")
        .arg(luaQuote(output)).arg(w).arg(h).arg(hyprRefresh(refresh)).arg(x).arg(y)
        .arg(QString::number(scale, 'g', 10)).arg(transform);
    const QString fallback = hyprIpc(cmd.toUtf8()).trimmed();
    if (fallback == QStringLiteral("ok")) return true;
    if (error) *error = fallback.isEmpty() ? QStringLiteral("no response") : fallback;
    return false;
}

void removeOutputIpc(const QString &name)
{
    if (!name.isEmpty()) hyprIpc(QStringLiteral("output remove %1").arg(name).toUtf8());
}

// Remove a headless output created by Pontella. Hyprland refuses "output remove" for a disabled
// output, so re-enable that owned output just long enough to remove it. Never touches other names.
bool removeCreatedOutput(const QString &name, int id, int timeoutMs)
{
    if (!isPontellaOutput(name) || id < 0) return false;
    if (hyprSocketPath().isEmpty()) return true; // compositor gone, so is the output
    QList<HyprMonitor> ms;
    if (!hyprMonitors(&ms, true)) return false; // ownership cannot be checked
    const auto *owned = findMonitor(ms, name);
    if (!owned) return true;
    if (!hyprOwnsOutput(name, id, owned->id)) return false;
    if (owned->disabled) {
        const auto *m = owned;
        const int w = m->width > 0 ? m->width : 640;
        const int h = m->height > 0 ? m->height : 480;
        const double refresh = m->refresh > 0 ? m->refresh : 60.0;
        const QString lua = QStringLiteral("eval hl.monitor({ output = %1, disabled = false, mode = \"%2x%3@%4\", position = \"%5x%6\", scale = %7, transform = %8 })")
            .arg(luaQuote(name)).arg(w).arg(h).arg(hyprRefresh(refresh)).arg(m->x).arg(m->y)
            .arg(QString::number(m->scale, 'g', 10)).arg(m->transform);
        hyprIpc(lua.toUtf8());
        QElapsedTimer enableTimer;
        enableTimer.start();
        while (enableTimer.elapsed() < 500) {
            QList<HyprMonitor> now;
            if (hyprMonitors(&now, true)) {
                const auto *cur = findMonitor(now, name);
                if (!cur || !cur->disabled) break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    if (!hyprMonitors(&ms, true)) return false;
    const auto *current = findMonitor(ms, name);
    if (!current) return true;
    if (!hyprOwnsOutput(name, id, current->id)) return false;
    removeOutputIpc(name);
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (!hyprMonitors(&ms, true)) return false;
        const auto *remaining = findMonitor(ms, name);
        if (!remaining) return true;
        if (!hyprOwnsOutput(name, id, remaining->id)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}

uint32_t monotonicMs()
{
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Command {
    enum Type { StartVideo, StopVideo, Paused, RetryFrame, Rel, Abs, Button, Key, Wheel, CenterSlot } type = Rel;
    unsigned mouseGeneration = 0;
    int n = 0;
    bool on = false;
    double x = 0, y = 0;
    int a = 0, b = 0, c = 0, d = 0;
    QString name;
};

struct WaylandWorker;
struct OutputInfo {
    WaylandWorker *worker = nullptr;
    wl_output *out = nullptr;
    QString name;
};

// Runs the codec on its own thread so encoding never stalls the Wayland event loop (input stays responsive)
struct EncodeWorker {
    explicit EncodeWorker(FrameEncoder *encoder) : m_encoder(encoder)
    {
        m_thread = std::thread([this] { run(); });
    }
    ~EncodeWorker() { stop(); }
    // Called from the Wayland thread, never concurrently.
    void push(const std::vector<uint8_t> &pixels, QSize size, bool keyframe)
    {
        {
            std::lock_guard lk(m_mutex);
            if (m_stop) return;
            if (!m_hasPending) {
                m_writeIndex = m_busyIndex == 0 ? 1 : 0;
                m_hasPending = true;
            }
            auto &buf = m_buffers[m_writeIndex];
            buf.assign(pixels.begin(), pixels.end());
            m_size = size;
            m_keyframe = m_keyframe || keyframe;
        }
        m_cv.notify_one();
    }
    // Drops the frame that has not started encoding yet, if any.
    void clearPending()
    {
        std::lock_guard lk(m_mutex);
        m_hasPending = false;
        m_keyframe = false;
    }
    void stop()
    {
        {
            std::lock_guard lk(m_mutex);
            m_stop = true;
            m_hasPending = false;
        }
        m_cv.notify_one();
        if (m_thread.joinable()) m_thread.join();
    }
private:
    void run()
    {
        for (;;) {
            int index = 0;
            QSize size;
            bool keyframe = false;
            {
                std::unique_lock lk(m_mutex);
                m_cv.wait(lk, [this] { return m_stop || m_hasPending; });
                if (m_stop) return;
                index = m_writeIndex;
                m_busyIndex = index;
                m_hasPending = false;
                size = m_size;
                keyframe = std::exchange(m_keyframe, false);
            }
            m_encoder->pushBgrx(m_buffers[index], size, keyframe);
            {
                std::lock_guard lk(m_mutex);
                m_busyIndex = -1;
            }
        }
    }
    FrameEncoder *m_encoder = nullptr;
    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::vector<uint8_t> m_buffers[2];
    QSize m_size;
    int m_writeIndex = 0, m_busyIndex = -1;
    bool m_hasPending = false, m_keyframe = false, m_stop = false;
};

struct WorkerSlot {
    WaylandWorker *worker = nullptr;
    int index = 0; // target slot index
    int workerIndex = 0;
    QString outputName;
    bool mirror = false;
    wl_output *output = nullptr;
    zwlr_virtual_pointer_v1 *boundPointer = nullptr;
    FrameEncoder *encoder = nullptr;
    std::unique_ptr<EncodeWorker> encode;
    bool active = false;
    bool paused = false;
    bool keyframe = false;
    bool lost = false;
    bool retryPending = false;
    bool hadFrameFailure = false;
    bool waitingForSize = false;
    bool sizeConfirmed = false;
    int expectedW = 0, expectedH = 0;
    int lastFrameW = 0, lastFrameH = 0;
    zwlr_screencopy_frame_v1 *frame = nullptr;
    bool frameCopied = false;
    bool frameHasBuffer = false;
    uint32_t frameFlags = 0;
    int frameW = 0, frameH = 0, frameStride = 0;
    struct Buffer {
        wl_buffer *buffer = nullptr;
        void *data = nullptr;
        size_t size = 0;
    } buffers[2];
    int bufW = 0, bufH = 0, bufStride = 0;
    bool haveBuffers = false;
    int nextBuffer = 0;
    int activeBuffer = -1;
    std::vector<uint8_t> pixels;
};

struct WorkerSpec {
    QString outputName;
    FrameEncoder *encoder = nullptr;
    bool mirror = false;
    int slotIndex = 0; // target slot index
    int expectedW = 0, expectedH = 0;
};

// Own Wayland connection on its own thread/event queue. Never touches Qt objects other than queued signals.
struct WaylandWorker {
    explicit WaylandWorker(QObject *owner, const QList<WorkerSpec> &specs, int generation);
    ~WaylandWorker();
    bool ok() const { return m_ok; }
    QString error() const { return m_initError; }
    void enqueue(Command c);

    QObject *m_owner = nullptr;
    int m_generation = 0;
    std::vector<std::unique_ptr<WorkerSlot>> m_slots;
    std::thread m_thread;
    int m_wakeFd = -1;

    std::atomic<unsigned> mouseGeneration{0};
    std::deque<Command> m_cmds;
    std::mutex m_cmdMutex;
    std::atomic<bool> m_stop{false};
    std::mutex m_initMutex;
    std::condition_variable m_initCv;
    bool m_initDone = false;
    bool m_ok = false;
    QString m_initError;

    wl_display *m_display = nullptr;
    wl_event_queue *m_queue = nullptr;
    wl_registry *m_registry = nullptr;
    wl_shm *m_shm = nullptr;
    wl_seat *m_seat = nullptr;
    wl_keyboard *m_keyboard = nullptr;
    zwlr_screencopy_manager_v1 *m_screencopyMgr = nullptr;
    zwlr_virtual_pointer_manager_v1 *m_vptrMgr = nullptr;
    uint32_t m_vptrVersion = 0;
    zwp_virtual_keyboard_manager_v1 *m_vkMgr = nullptr;
    zwp_virtual_keyboard_v1 *m_vk = nullptr;
    zwlr_virtual_pointer_v1 *m_unbound = nullptr;
    std::vector<std::unique_ptr<OutputInfo>> m_outputInfos;
    QHash<QString, wl_output*> m_outputsByName;
    QByteArray m_keymapData;
    bool m_hasKeymap = false;
    std::map<uint32_t, uint32_t> m_modifierKeys; // evdev key -> modifier mask
    uint32_t m_depressed = 0, m_latched = 0, m_locked = 0, m_group = 0;
    bool m_ready = false;
    bool m_displayOk = true;
    std::atomic<bool> m_lostReported{false};
    std::set<uint32_t> m_heldKeys, m_heldButtons;

    template<class T> void setQueue(T *p)
    {
        if (p) wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(p), m_queue);
    }
    WorkerSlot *slot(int n)
    {
        for (auto &sp : m_slots) if (sp->index == n) return sp.get();
        return nullptr;
    }
    void wake()
    {
        if (m_wakeFd >= 0) {
            const uint64_t one = 1;
            const ssize_t r = ::write(m_wakeFd, &one, sizeof one);
            (void)r;
        }
    }
    void drainWake()
    {
        uint64_t v = 0;
        while (::read(m_wakeFd, &v, sizeof v) > 0) {}
    }
    void reportLost(const QString &reason)
    {
        if (m_lostReported.exchange(true)) return;
        if (m_owner) QMetaObject::invokeMethod(m_owner, "onWorkerLostForGeneration", Qt::QueuedConnection,
            Q_ARG(int, m_generation), Q_ARG(QString, reason));
    }
    void run();
    bool initialize(QString *err);
    void eventLoop();
    bool flushOut();
    void cleanup();
    void releaseHeldInputs();
    bool sendKeymap();
    void onGlobal(wl_registry *reg, uint32_t name, const char *iface, uint32_t version);
    void onKeymap(uint32_t format, int32_t fd, uint32_t size);
    void parseModifierKeys(const QByteArray &data);
    void updateModifiersFor(uint32_t evdev, bool pressed, bool wasHeld);
    void processCommands();
    void cancelFrame(WorkerSlot *s);
    void requestFrame(WorkerSlot *s);
    void onFrameBuffer(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t width, uint32_t height, uint32_t stride);
    void onFrameFlags(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t flags);
    void onFrameReady(WorkerSlot *s, zwlr_screencopy_frame_v1 *f);
    void onFrameFailed(WorkerSlot *s, zwlr_screencopy_frame_v1 *f);
    void failFrame(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, const QString &why);
    bool allocateBuffers(WorkerSlot &s, int w, int h, int stride);
    void destroyBuffers(WorkerSlot &s);
};

WaylandWorker::WaylandWorker(QObject *owner, const QList<WorkerSpec> &specs, int generation) : m_owner(owner), m_generation(generation)
{
    m_wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (m_wakeFd < 0) {
        m_ok = false;
        m_initError = QStringLiteral("Could not create the event channel.");
        m_initDone = true;
        return;
    }
    int index = 0;
    for (const auto &sp : specs) {
        auto s = std::make_unique<WorkerSlot>();
        s->worker = this;
        s->index = sp.slotIndex;
        s->workerIndex = index++;
        s->outputName = sp.outputName;
        s->encoder = sp.encoder;
        s->mirror = sp.mirror;
        s->expectedW = sp.expectedW;
        s->expectedH = sp.expectedH;
        s->encode = std::make_unique<EncodeWorker>(sp.encoder);
        m_slots.push_back(std::move(s));
    }
    m_thread = std::thread([this] { run(); });
    std::unique_lock lk(m_initMutex);
    m_initCv.wait(lk, [this] { return m_initDone; });
    lk.unlock();
    if (!m_ok && m_thread.joinable()) m_thread.join();
}

WaylandWorker::~WaylandWorker()
{
    if (m_thread.joinable()) {
        m_stop.store(true);
        wake();
        m_thread.join();
    }
    if (m_wakeFd >= 0) {
        ::close(m_wakeFd);
        m_wakeFd = -1;
    }
}

void WaylandWorker::enqueue(Command c)
{
    {
        std::lock_guard lk(m_cmdMutex);
        c.mouseGeneration = mouseGeneration.load();
        m_cmds.push_back(std::move(c));
    }
    wake();
}

void WaylandWorker::run()
{
    QString err;
    const bool success = initialize(&err);
    {
        std::lock_guard lk(m_initMutex);
        m_ok = success;
        m_initError = err;
        m_initDone = true;
    }
    m_initCv.notify_all();
    if (!success) {
        cleanup();
        return;
    }
    eventLoop();
    cleanup();
}

void WaylandWorker::onGlobal(wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    if (!std::strcmp(iface, wl_shm_interface.name)) {
        if (!m_shm) {
            m_shm = static_cast<wl_shm*>(wl_registry_bind(reg, name, &wl_shm_interface, 1));
            setQueue(m_shm);
            static const wl_shm_listener shmListener = {[](void *, wl_shm *, uint32_t) {}};
            if (m_shm) wl_shm_add_listener(m_shm, &shmListener, this);
        }
    } else if (!std::strcmp(iface, wl_seat_interface.name)) {
        if (!m_seat) {
            m_seat = static_cast<wl_seat*>(wl_registry_bind(reg, name, &wl_seat_interface, std::min<uint32_t>(version, 7)));
            setQueue(m_seat);
            static const wl_seat_listener seatListener = {
                [](void *, wl_seat *, uint32_t) {},
                [](void *, wl_seat *, const char *) {}
            };
            if (m_seat) wl_seat_add_listener(m_seat, &seatListener, this);
        }
    } else if (!std::strcmp(iface, wl_output_interface.name)) {
        static const wl_output_listener outputListener = {
            [](void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t) {},
            [](void *, wl_output *, uint32_t, int32_t, int32_t, int32_t) {},
            [](void *, wl_output *) {},
            [](void *, wl_output *, int32_t) {},
            [](void *data, wl_output *out, const char *outputName) {
                auto *info = static_cast<OutputInfo*>(data);
                info->name = QString::fromUtf8(outputName);
                info->worker->m_outputsByName.insert(info->name, out);
            },
            [](void *, wl_output *, const char *) {}
        };
        auto info = std::make_unique<OutputInfo>();
        info->worker = this;
        info->out = static_cast<wl_output*>(wl_registry_bind(reg, name, &wl_output_interface, std::min<uint32_t>(version, 4)));
        setQueue(info->out);
        if (info->out) wl_output_add_listener(info->out, &outputListener, info.get());
        m_outputInfos.push_back(std::move(info));
    } else if (!std::strcmp(iface, zwlr_screencopy_manager_v1_interface.name)) {
        if (!m_screencopyMgr) {
            m_screencopyMgr = static_cast<zwlr_screencopy_manager_v1*>(wl_registry_bind(reg, name, &zwlr_screencopy_manager_v1_interface, std::min<uint32_t>(version, 2)));
            setQueue(m_screencopyMgr);
        }
    } else if (!std::strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name)) {
        if (!m_vptrMgr) {
            m_vptrVersion = std::min<uint32_t>(version, 2);
            m_vptrMgr = static_cast<zwlr_virtual_pointer_manager_v1*>(wl_registry_bind(reg, name, &zwlr_virtual_pointer_manager_v1_interface, m_vptrVersion));
            setQueue(m_vptrMgr);
        }
    } else if (!std::strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name)) {
        if (!m_vkMgr) {
            m_vkMgr = static_cast<zwp_virtual_keyboard_manager_v1*>(wl_registry_bind(reg, name, &zwp_virtual_keyboard_manager_v1_interface, std::min<uint32_t>(version, 1)));
            setQueue(m_vkMgr);
        }
    }
}

bool WaylandWorker::initialize(QString *err)
{
    const auto fail = [err](const QString &msg) {
        if (err) *err = msg;
        return false;
    };
    m_display = wl_display_connect(nullptr);
    if (!m_display) return fail(QStringLiteral("Could not connect to Hyprland's Wayland server."));
    m_queue = wl_display_create_queue(m_display);
    if (!m_queue) return fail(QStringLiteral("Could not create a Wayland event queue."));
    m_registry = wl_display_get_registry(m_display);
    if (!m_registry) return fail(QStringLiteral("Could not reach Hyprland's Wayland registry."));
    setQueue(m_registry);
    static const wl_registry_listener regListener = {
        [](void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
            static_cast<WaylandWorker*>(data)->onGlobal(reg, name, iface, version);
        },
        [](void *, wl_registry *, uint32_t) {}
    };
    wl_registry_add_listener(m_registry, &regListener, this);
    if (wl_display_roundtrip_queue(m_display, m_queue) < 0) {
        m_displayOk = false;
        return fail(QStringLiteral("The connection to Hyprland was lost while setting up."));
    }
    if (!m_shm || !m_seat) return fail(QStringLiteral("Hyprland does not expose the required Wayland interfaces."));

    m_keyboard = wl_seat_get_keyboard(m_seat);
    if (!m_keyboard) return fail(QStringLiteral("Hyprland did not provide a keyboard."));
    setQueue(m_keyboard);
    static const wl_keyboard_listener keyboardListener = {
        [](void *data, wl_keyboard *, uint32_t format, int32_t fd, uint32_t size) {
            static_cast<WaylandWorker*>(data)->onKeymap(format, fd, size);
        },
        [](void *, wl_keyboard *, uint32_t, wl_surface *, wl_array *) {},
        [](void *, wl_keyboard *, uint32_t, wl_surface *) {},
        [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t) {},
        [](void *, wl_keyboard *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {},
        [](void *, wl_keyboard *, int32_t, int32_t) {}
    };
    wl_keyboard_add_listener(m_keyboard, &keyboardListener, this);

    const auto outputsReady = [this] {
        for (const auto &sp : m_slots) if (!m_outputsByName.contains(sp->outputName)) return false;
        return true;
    };
    for (int i = 0; i < 8 && (!m_hasKeymap || !outputsReady()); ++i) {
        if (wl_display_roundtrip_queue(m_display, m_queue) < 0) {
            m_displayOk = false;
            return fail(QStringLiteral("The connection to Hyprland was lost while setting up."));
        }
    }
    if (!m_screencopyMgr) return fail(QStringLiteral("Hyprland does not support screen capture."));
    if (!m_vptrMgr || m_vptrVersion < 2) return fail(QStringLiteral("Hyprland does not support virtual pointers on outputs."));
    if (!m_vkMgr) return fail(QStringLiteral("Hyprland does not support virtual keyboards."));
    if (!m_hasKeymap || m_keymapData.isEmpty()) return fail(QStringLiteral("Hyprland did not provide a keyboard map."));
    if (!outputsReady()) {
        QString missing;
        for (const auto &sp : m_slots) if (!m_outputsByName.contains(sp->outputName)) { missing = sp->outputName; break; }
        return fail(QStringLiteral("Display %1 was not found in the Wayland server.").arg(missing));
    }

    m_vk = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(m_vkMgr, m_seat);
    if (!m_vk) return fail(QStringLiteral("Could not create the virtual keyboard."));
    setQueue(m_vk);
    if (!sendKeymap()) return fail(QStringLiteral("Could not send the keyboard map to Hyprland."));

    m_unbound = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(m_vptrMgr, m_seat);
    if (!m_unbound) return fail(QStringLiteral("Could not create the virtual pointer."));
    setQueue(m_unbound);
    for (auto &sp : m_slots) {
        auto &s = *sp;
        s.output = m_outputsByName.value(s.outputName, nullptr);
        if (!s.output) return fail(QStringLiteral("Display %1 was not found in the Wayland server.").arg(s.outputName));
        s.boundPointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer_with_output(m_vptrMgr, m_seat, s.output);
        if (!s.boundPointer) return fail(QStringLiteral("Could not create a virtual pointer for display %1.").arg(s.outputName));
        setQueue(s.boundPointer);
    }
    if (wl_display_roundtrip_queue(m_display, m_queue) < 0) {
        m_displayOk = false;
        return fail(QStringLiteral("The connection to Hyprland was lost while setting up."));
    }
    m_ready = true;
    return true;
}

void WaylandWorker::onKeymap(uint32_t format, int32_t fd, uint32_t size)
{
    if (fd < 0) return;
    if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || size == 0) {
        ::close(fd);
        return;
    }
    void *map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map == MAP_FAILED) {
        ::close(fd);
        return;
    }
    m_keymapData = QByteArray(static_cast<const char*>(map), int(size));
    munmap(map, size);
    ::close(fd);
    parseModifierKeys(m_keymapData);
    m_depressed = m_latched = m_locked = m_group = 0;
    m_hasKeymap = true;
    if (m_ready && m_vk && !sendKeymap()) reportLost(QStringLiteral("Hyprland rejected the keyboard map."));
}

void WaylandWorker::parseModifierKeys(const QByteArray &data)
{
    m_modifierKeys.clear();
    std::map<QByteArray, uint32_t> keycodes;
    bool inKeycodes = false;
    for (const QByteArray &raw : data.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith("xkb_keycodes")) {
            inKeycodes = true;
            continue;
        }
        if (!inKeycodes) continue;
        if (line == "};") {
            inKeycodes = false;
            continue;
        }
        const int lt = line.indexOf('<'), gt = line.indexOf('>', lt + 1), eq = line.indexOf('=', gt + 1);
        if (lt < 0 || gt <= lt || eq <= gt) continue;
        const QByteArray name = line.mid(lt + 1, gt - lt - 1);
        int semi = line.indexOf(';', eq + 1);
        bool ok = false;
        const int code = line.mid(eq + 1, semi < 0 ? -1 : semi - eq - 1).trimmed().toInt(&ok);
        if (ok && code > 8) keycodes.emplace(name, uint32_t(code - 8));
    }
    static const std::map<QByteArray, int> mods = {
        {"Shift", 0}, {"Lock", 1}, {"Control", 2}, {"Mod1", 3},
        {"Mod2", 4}, {"Mod3", 5}, {"Mod4", 6}, {"Mod5", 7},
    };
    for (const QByteArray &raw : data.split('\n')) {
        const QByteArray line = raw.trimmed();
        if (!line.startsWith("modifier_map")) continue;
        const int brace = line.indexOf('{'), close = line.indexOf('}', brace + 1);
        if (brace < 0 || close < 0) continue;
        const auto modIt = mods.find(line.mid(12, brace - 12).trimmed());
        if (modIt == mods.end()) continue;
        const QByteArray keys = line.mid(brace + 1, close - brace - 1);
        int pos = 0;
        while ((pos = keys.indexOf('<', pos)) >= 0) {
            const int end = keys.indexOf('>', pos + 1);
            if (end < 0) break;
            const auto kc = keycodes.find(keys.mid(pos + 1, end - pos - 1));
            if (kc != keycodes.end()) m_modifierKeys[kc->second] |= (1u << modIt->second);
            pos = end + 1;
        }
    }
    if (m_modifierKeys.empty()) { // standard evdev layout if the keymap could not be parsed
        m_modifierKeys[42] = m_modifierKeys[54] = 1u << 0; // Shift
        m_modifierKeys[58] = 1u << 1; // Lock
        m_modifierKeys[29] = m_modifierKeys[97] = 1u << 2; // Control
        m_modifierKeys[56] = m_modifierKeys[100] = 1u << 3; // Mod1
        m_modifierKeys[69] = 1u << 4; // Mod2
        m_modifierKeys[125] = m_modifierKeys[126] = 1u << 6; // Mod4
    }
}

void WaylandWorker::updateModifiersFor(uint32_t evdev, bool pressed, bool wasHeld)
{
    if (!m_vk) return;
    const auto it = m_modifierKeys.find(evdev);
    if (it == m_modifierKeys.end() || !it->second) return;
    const uint32_t oldDepressed = m_depressed, oldLatched = m_latched, oldLocked = m_locked, oldGroup = m_group;
    const uint32_t toggleBits = (1u << 1) | (1u << 4); // Lock and Mod2 (Num Lock) toggle
    if (pressed && !wasHeld) m_locked ^= (it->second & toggleBits);
    uint32_t depressed = 0;
    for (const uint32_t held : m_heldKeys) {
        const auto h = m_modifierKeys.find(held);
        if (h != m_modifierKeys.end()) depressed |= h->second & ~toggleBits;
    }
    m_depressed = depressed;
    if (m_depressed != oldDepressed || m_latched != oldLatched || m_locked != oldLocked || m_group != oldGroup)
        zwp_virtual_keyboard_v1_modifiers(m_vk, m_depressed, m_latched, m_locked, m_group);
}

bool WaylandWorker::sendKeymap()
{
    if (!m_vk || m_keymapData.isEmpty()) return false;
    const size_t size = size_t(m_keymapData.size());
    const int fd = memfd_create("pontella-keymap", MFD_CLOEXEC);
    if (fd < 0) return false;
    if (ftruncate(fd, off_t(size + 1)) < 0) {
        ::close(fd);
        return false;
    }
    QByteArray buf = m_keymapData;
    buf.append('\0');
    const char *p = buf.constData();
    size_t left = size_t(buf.size());
    while (left > 0) {
        const ssize_t n = ::write(fd, p, left);
        if (n < 0) {
            if (errno == EINTR) continue;
            ::close(fd);
            return false;
        }
        if (n == 0) {
            ::close(fd);
            return false;
        }
        p += n;
        left -= size_t(n);
    }
    lseek(fd, 0, SEEK_SET);
    zwp_virtual_keyboard_v1_keymap(m_vk, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, uint32_t(buf.size()));
    ::close(fd);
    return true;
}

bool WaylandWorker::flushOut()
{
    for (;;) {
        const int r = wl_display_flush(m_display);
        if (r >= 0) return true; // returns bytes sent on success
        if (errno == EINTR) continue;
        if (errno != EAGAIN) return false;
        pollfd p{wl_display_get_fd(m_display), POLLOUT, 0};
        const int pr = poll(&p, 1, 100);
        if (pr < 0 && errno != EINTR) return false;
        if (m_stop.load()) return true;
    }
}

void WaylandWorker::eventLoop()
{
    const auto transportFailed = [this] {
        m_displayOk = false;
        reportLost(QStringLiteral("The connection to Hyprland was lost."));
    };
    while (!m_stop.load()) {
        if (wl_display_dispatch_queue_pending(m_display, m_queue) < 0) {
            transportFailed();
            break;
        }
        processCommands();
        if (m_stop.load()) break;
        if (!flushOut()) {
            transportFailed();
            break;
        }
        if (m_stop.load()) break;

        while (wl_display_prepare_read_queue(m_display, m_queue) != 0) {
            if (wl_display_dispatch_queue_pending(m_display, m_queue) < 0) {
                transportFailed();
                return;
            }
            processCommands();
            if (!flushOut()) {
                transportFailed();
                return;
            }
            if (m_stop.load()) return;
        }
        pollfd fds[2] = {
            {wl_display_get_fd(m_display), POLLIN, 0},
            {m_wakeFd, POLLIN, 0},
        };
        const int pr = poll(fds, 2, -1);
        if (pr < 0) {
            wl_display_cancel_read(m_display);
            if (errno == EINTR) continue;
            transportFailed();
            break;
        }
        if (fds[0].revents & (POLLIN | POLLERR | POLLHUP)) {
            if (wl_display_read_events(m_display) < 0) {
                transportFailed();
                break;
            }
        } else {
            wl_display_cancel_read(m_display);
        }
        if (fds[1].revents & POLLIN) drainWake();
    }
}

void WaylandWorker::processCommands()
{
    std::deque<Command> cmds;
    {
        std::lock_guard lk(m_cmdMutex);
        cmds.swap(m_cmds);
    }
    if (cmds.empty()) return;
    const uint32_t now = monotonicMs();
    std::vector<zwlr_virtual_pointer_v1*> touched;
    const auto touch = [&touched](zwlr_virtual_pointer_v1 *p) {
        if (p && std::find(touched.begin(), touched.end(), p) == touched.end()) touched.push_back(p);
    };
    for (const auto &c : cmds) {
        // Invalidate queued pointer events on revocation, keeping button releases.
        if (c.mouseGeneration != mouseGeneration.load() &&
            (c.type == Command::Rel || c.type == Command::Abs || c.type == Command::CenterSlot ||
             c.type == Command::Wheel || (c.type == Command::Button && c.on))) continue;
        switch (c.type) {
        case Command::StartVideo:
            if (auto *s = slot(c.n)) {
                cancelFrame(s); // A keyframe request must interrupt a pending wait for damage.
                s->active = true;
                s->lost = false;
                s->retryPending = false;
                s->keyframe = true;
                requestFrame(s);
            }
            break;
        case Command::StopVideo:
            if (auto *s = slot(c.n)) {
                s->active = false;
                cancelFrame(s);
            }
            break;
        case Command::Paused:
            if (auto *s = slot(c.n)) {
                s->paused = c.on;
                if (s->paused) cancelFrame(s);
                else if (s->active) requestFrame(s);
            }
            break;
        case Command::RetryFrame:
            if (auto *s = slot(c.n)) {
                s->retryPending = false;
                if (s->active && !s->paused && !s->lost) requestFrame(s);
            }
            break;
        case Command::Rel:
            if (m_unbound) {
                zwlr_virtual_pointer_v1_motion(m_unbound, now, wl_fixed_from_double(c.x), wl_fixed_from_double(c.y));
                touch(m_unbound);
            }
            break;
        case Command::Abs:
            if (auto *s = slot(c.n); s && s->boundPointer && c.c > 0 && c.d > 0) {
                const uint32_t x = uint32_t(std::clamp(c.a, 0, c.c));
                const uint32_t y = uint32_t(std::clamp(c.b, 0, c.d));
                zwlr_virtual_pointer_v1_motion_absolute(s->boundPointer, now, x, y, uint32_t(c.c), uint32_t(c.d));
                touch(s->boundPointer);
            }
            break;
        case Command::Button:
            if (m_unbound) {
                zwlr_virtual_pointer_v1_button(m_unbound, now, uint32_t(c.a), c.on ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED);
                touch(m_unbound);
            }
            if (c.on) m_heldButtons.insert(uint32_t(c.a)); else m_heldButtons.erase(uint32_t(c.a));
            break;
        case Command::Key: {
            const uint32_t key = uint32_t(c.a);
            const bool wasHeld = m_heldKeys.contains(key);
            if (m_vk) {
                zwp_virtual_keyboard_v1_key(m_vk, now, key, c.on ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
            }
            if (c.on) m_heldKeys.insert(key); else m_heldKeys.erase(key);
            if (m_vk && m_hasKeymap) updateModifiersFor(key, c.on, wasHeld);
            break;
        }
        case Command::Wheel:
            if (m_unbound) {
                const int v = c.a, h = c.b;
                if (v) {
                    const double value = -v / 12.0;
                    const int32_t discrete = int32_t(std::lround(-v / 120.0));
                    zwlr_virtual_pointer_v1_axis(m_unbound, now, 0, wl_fixed_from_double(value));
                    zwlr_virtual_pointer_v1_axis_source(m_unbound, WL_POINTER_AXIS_SOURCE_WHEEL);
                    zwlr_virtual_pointer_v1_axis_discrete(m_unbound, now, 0, wl_fixed_from_double(value), discrete);
                }
                if (h) {
                    const double value = h / 12.0;
                    const int32_t discrete = int32_t(std::lround(h / 120.0));
                    zwlr_virtual_pointer_v1_axis(m_unbound, now, 1, wl_fixed_from_double(value));
                    zwlr_virtual_pointer_v1_axis_source(m_unbound, WL_POINTER_AXIS_SOURCE_WHEEL);
                    zwlr_virtual_pointer_v1_axis_discrete(m_unbound, now, 1, wl_fixed_from_double(value), discrete);
                }
                touch(m_unbound);
            }
            break;
        case Command::CenterSlot:
            if (auto *s = slot(c.n); s && s->boundPointer) {
                zwlr_virtual_pointer_v1_motion_absolute(s->boundPointer, now, 1, 1, 2, 2);
                touch(s->boundPointer);
            }
            break;
        }
    }
    for (auto *p : touched) zwlr_virtual_pointer_v1_frame(p);
}

void WaylandWorker::cancelFrame(WorkerSlot *s)
{
    if (s->encode) s->encode->clearPending();
    // A discarded picture could be the last change before the desktop went idle.
    s->lastFrameW = s->lastFrameH = 0;
    if (!s->frame) return;
    zwlr_screencopy_frame_v1_destroy(s->frame);
    s->frame = nullptr;
    // Do not write to storage the compositor may still be copying into.
    if (s->frameCopied) destroyBuffers(*s);
}

void WaylandWorker::requestFrame(WorkerSlot *s)
{
    if (!s || !s->active || s->paused || s->lost || s->waitingForSize || s->frame || !m_screencopyMgr || !s->output || m_lostReported.load()) return;
    auto *f = zwlr_screencopy_manager_v1_capture_output(m_screencopyMgr, 1, s->output);
    if (!f) return;
    s->frame = f;
    s->frameCopied = false;
    s->frameHasBuffer = false;
    s->frameFlags = 0;
    s->activeBuffer = -1;
    setQueue(f);
    static const zwlr_screencopy_frame_v1_listener frameListener = {
        [](void *data, zwlr_screencopy_frame_v1 *frame, uint32_t format, uint32_t w, uint32_t h, uint32_t stride) {
            auto *s = static_cast<WorkerSlot*>(data);
            s->worker->onFrameBuffer(s, frame, format, w, h, stride);
        },
        [](void *data, zwlr_screencopy_frame_v1 *frame, uint32_t flags) {
            auto *s = static_cast<WorkerSlot*>(data);
            s->worker->onFrameFlags(s, frame, flags);
        },
        [](void *data, zwlr_screencopy_frame_v1 *frame, uint32_t, uint32_t, uint32_t) {
            auto *s = static_cast<WorkerSlot*>(data);
            s->worker->onFrameReady(s, frame);
        },
        [](void *data, zwlr_screencopy_frame_v1 *frame) {
            auto *s = static_cast<WorkerSlot*>(data);
            s->worker->onFrameFailed(s, frame);
        },
        [](void *, zwlr_screencopy_frame_v1 *, uint32_t, uint32_t, uint32_t, uint32_t) {},
        [](void *, zwlr_screencopy_frame_v1 *, uint32_t, uint32_t, uint32_t) {},
        [](void *, zwlr_screencopy_frame_v1 *) {}
    };
    zwlr_screencopy_frame_v1_add_listener(f, &frameListener, s);
}

void WaylandWorker::destroyBuffers(WorkerSlot &s)
{
    for (auto &b : s.buffers) {
        if (b.buffer) {
            wl_buffer_destroy(b.buffer);
            b.buffer = nullptr;
        }
        if (b.data) {
            munmap(b.data, b.size);
            b.data = nullptr;
        }
        b.size = 0;
    }
    s.haveBuffers = false;
    s.bufW = s.bufH = s.bufStride = 0;
    s.nextBuffer = 0;
    s.activeBuffer = -1;
}

bool WaylandWorker::allocateBuffers(WorkerSlot &s, int w, int h, int stride)
{
    if (s.haveBuffers && s.bufW == w && s.bufH == h && s.bufStride == stride) return true;
    destroyBuffers(s);
    const size_t size = size_t(stride) * size_t(h);
    static const wl_buffer_listener bufferListener = {[](void *, wl_buffer *) {}};
    for (auto &b : s.buffers) {
        const int fd = memfd_create("pontella-frame", MFD_CLOEXEC);
        if (fd < 0) {
            destroyBuffers(s);
            return false;
        }
        if (ftruncate(fd, off_t(size)) < 0) {
            ::close(fd);
            destroyBuffers(s);
            return false;
        }
        void *data = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        if (data == MAP_FAILED) {
            ::close(fd);
            destroyBuffers(s);
            return false;
        }
        wl_shm_pool *pool = wl_shm_create_pool(m_shm, fd, int(size));
        if (!pool) {
            munmap(data, size);
            ::close(fd);
            destroyBuffers(s);
            return false;
        }
        setQueue(pool);
        wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_XRGB8888);
        wl_shm_pool_destroy(pool);
        if (!buffer) {
            munmap(data, size);
            ::close(fd);
            destroyBuffers(s);
            return false;
        }
        setQueue(buffer);
        wl_buffer_add_listener(buffer, &bufferListener, nullptr);
        ::close(fd);
        b.buffer = buffer;
        b.data = data;
        b.size = size;
    }
    s.bufW = w;
    s.bufH = h;
    s.bufStride = stride;
    s.haveBuffers = true;
    s.nextBuffer = 0;
    return true;
}

void WaylandWorker::failFrame(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, const QString &why)
{
    if (s->frame == f) {
        zwlr_screencopy_frame_v1_destroy(f);
        s->frame = nullptr;
    }
    s->frameCopied = false;
    s->frameHasBuffer = false;
    s->activeBuffer = -1;
    s->lost = true;
    reportLost(why);
}

void WaylandWorker::onFrameBuffer(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t width, uint32_t height, uint32_t stride)
{
    if (!s || s->frame != f || s->frameCopied) return;
    if (format != WL_SHM_FORMAT_ARGB8888 && format != WL_SHM_FORMAT_XRGB8888) {
        failFrame(s, f, QStringLiteral("Hyprland offered an unsupported frame format."));
        return;
    }
    if (!width || !height || stride < uint64_t(width) * 4 || stride > uint32_t(INT_MAX)) {
        failFrame(s, f, QStringLiteral("Hyprland offered an invalid frame size."));
        return;
    }
    // A transform-only rule update is applied by Hyprland after the monitor JSON changes.
    // Reject a frame whose dimensions do not match the current transform instead of encoding it;
    // the owner reconnects to get fresh capture session constraints.
    if (s->expectedW > 0 && s->expectedH > 0
        && (int(width) != s->expectedW || int(height) != s->expectedH)) {
        zwlr_screencopy_frame_v1_destroy(f);
        s->frame = nullptr;
        s->frameCopied = false;
        s->frameHasBuffer = false;
        s->frameFlags = 0;
        s->activeBuffer = -1;
        s->waitingForSize = true;
        if (m_owner) QMetaObject::invokeMethod(m_owner, "onSlotCaptureSizeMismatch", Qt::QueuedConnection,
            Q_ARG(int, m_generation), Q_ARG(int, s->index), Q_ARG(int, int(width)), Q_ARG(int, int(height)),
            Q_ARG(int, s->expectedW), Q_ARG(int, s->expectedH));
        return;
    }
    if (!s->sizeConfirmed) {
        s->sizeConfirmed = true;
        if (m_owner) QMetaObject::invokeMethod(m_owner, "onSlotCaptureSizeOk", Qt::QueuedConnection,
            Q_ARG(int, m_generation), Q_ARG(int, s->index));
    }
    const uint64_t total = uint64_t(stride) * uint64_t(height);
    if (total > uint64_t(INT_MAX)) {
        failFrame(s, f, QStringLiteral("Hyprland offered a frame that is too large."));
        return;
    }
    if (!allocateBuffers(*s, int(width), int(height), int(stride))) {
        failFrame(s, f, QStringLiteral("Could not allocate a frame buffer."));
        return;
    }
    s->frameW = int(width);
    s->frameH = int(height);
    s->frameStride = int(stride);
    s->activeBuffer = s->nextBuffer;
    s->nextBuffer = 1 - s->nextBuffer;
    s->frameHasBuffer = true;
    s->frameCopied = true;
    auto *buffer = s->buffers[s->activeBuffer].buffer;
    if (hyprWaitForDamage(zwlr_screencopy_frame_v1_get_version(f), {s->lastFrameW, s->lastFrameH},
                          {s->frameW, s->frameH}, s->keyframe))
        zwlr_screencopy_frame_v1_copy_with_damage(f, buffer);
    else
        zwlr_screencopy_frame_v1_copy(f, buffer);
}

void WaylandWorker::onFrameFlags(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t flags)
{
    if (s && s->frame == f) s->frameFlags = flags;
}

void WaylandWorker::onFrameReady(WorkerSlot *s, zwlr_screencopy_frame_v1 *f)
{
    if (!s || s->frame != f) return;
    zwlr_screencopy_frame_v1_destroy(f);
    s->frame = nullptr;
    const bool flip = s->frameFlags & ZWLR_SCREENCOPY_FRAME_V1_FLAGS_Y_INVERT;
    bool resized = false;
    if (s->active && !s->paused && !s->lost && !m_lostReported.load() && s->frameHasBuffer && s->activeBuffer >= 0 && s->encoder) {
        const auto &b = s->buffers[s->activeBuffer];
        const int w = s->frameW, h = s->frameH, stride = s->frameStride;
        if (w > 0 && h > 0 && stride >= w * 4 && b.data) {
            s->pixels.resize(size_t(w) * size_t(h) * 4);
            const auto *src = static_cast<const uint8_t*>(b.data);
            for (int y = 0; y < h; ++y) {
                const int sy = flip ? (h - 1 - y) : y;
                std::memcpy(s->pixels.data() + size_t(y) * size_t(w) * 4, src + size_t(sy) * size_t(stride), size_t(w) * 4);
            }
            const bool sizeChanged = s->lastFrameW > 0 && (w != s->lastFrameW || h != s->lastFrameH);
            s->lastFrameW = w;
            s->lastFrameH = h;
            if (sizeChanged) s->keyframe = true;
            if (s->encode) s->encode->push(s->pixels, QSize(w, h), std::exchange(s->keyframe, false));
            resized = sizeChanged;
        }
    }
    s->frameCopied = false;
    s->frameHasBuffer = false;
    s->frameFlags = 0;
    s->activeBuffer = -1;
    if (m_owner && s->hadFrameFailure) {
        s->hadFrameFailure = false;
        QMetaObject::invokeMethod(m_owner, "onFrameRecovered", Qt::QueuedConnection, Q_ARG(int, m_generation), Q_ARG(int, s->index));
    } else if (m_owner && resized) {
        QMetaObject::invokeMethod(m_owner, "onFrameResized", Qt::QueuedConnection, Q_ARG(int, m_generation), Q_ARG(int, s->index));
    }
    if (s->active && !s->paused && !s->lost) requestFrame(s);
}

void WaylandWorker::onFrameFailed(WorkerSlot *s, zwlr_screencopy_frame_v1 *f)
{
    if (!s || s->frame != f) return;
    // A mode, scale or transform change fails the frame in progress. Destroy it and let the owner
    // re-read the monitor layout before retrying; a user-disabled output becomes a slot failure.
    zwlr_screencopy_frame_v1_destroy(f);
    s->frame = nullptr;
    s->frameCopied = false;
    s->frameHasBuffer = false;
    s->frameFlags = 0;
    s->activeBuffer = -1;
    if (!s->active || s->paused || s->lost) return;
    s->keyframe = true;
    s->hadFrameFailure = true;
    if (s->retryPending) return;
    s->retryPending = true;
    if (m_owner) QMetaObject::invokeMethod(m_owner, "onSlotFrameFailed", Qt::QueuedConnection,
        Q_ARG(int, m_generation), Q_ARG(int, s->index), Q_ARG(QString, QStringLiteral("Hyprland failed to capture the display.")));
}

void WaylandWorker::releaseHeldInputs()
{
    if (!m_display || !m_displayOk) return;
    const uint32_t now = monotonicMs();
    for (const uint32_t k : m_heldKeys) if (m_vk) zwp_virtual_keyboard_v1_key(m_vk, now, k, WL_KEYBOARD_KEY_STATE_RELEASED);
    m_heldKeys.clear();
    m_depressed = m_latched = m_locked = m_group = 0;
    if (m_vk && m_hasKeymap) zwp_virtual_keyboard_v1_modifiers(m_vk, 0, 0, 0, 0);
    for (const uint32_t b : m_heldButtons) if (m_unbound) zwlr_virtual_pointer_v1_button(m_unbound, now, b, WL_POINTER_BUTTON_STATE_RELEASED);
    m_heldButtons.clear();
    if (m_unbound) zwlr_virtual_pointer_v1_frame(m_unbound);
    if (wl_display_flush(m_display) < 0 && errno != EAGAIN) {
        m_displayOk = false;
        return;
    }
    if (wl_display_roundtrip_queue(m_display, m_queue) < 0) m_displayOk = false;
}

void WaylandWorker::cleanup()
{
    for (auto &sp : m_slots) {
        sp->active = false;
        sp->paused = true;
        if (sp->encode) sp->encode->clearPending();
    }
    if (m_ready && m_display && m_displayOk) releaseHeldInputs();
    for (auto &sp : m_slots) {
        auto &s = *sp;
        if (s.encode) s.encode.reset();
        if (s.frame) {
            zwlr_screencopy_frame_v1_destroy(s.frame);
            s.frame = nullptr;
        }
        destroyBuffers(s);
        if (s.boundPointer) {
            zwlr_virtual_pointer_v1_destroy(s.boundPointer);
            s.boundPointer = nullptr;
        }
        s.output = nullptr;
    }
    if (m_unbound) {
        zwlr_virtual_pointer_v1_destroy(m_unbound);
        m_unbound = nullptr;
    }
    if (m_vk) {
        zwp_virtual_keyboard_v1_destroy(m_vk);
        m_vk = nullptr;
    }
    if (m_screencopyMgr) {
        zwlr_screencopy_manager_v1_destroy(m_screencopyMgr);
        m_screencopyMgr = nullptr;
    }
    if (m_vptrMgr) {
        zwlr_virtual_pointer_manager_v1_destroy(m_vptrMgr);
        m_vptrMgr = nullptr;
    }
    if (m_vkMgr) {
        zwp_virtual_keyboard_manager_v1_destroy(m_vkMgr);
        m_vkMgr = nullptr;
    }
    if (m_keyboard) {
        if (wl_keyboard_get_version(m_keyboard) >= 3) wl_keyboard_release(m_keyboard);
        else wl_keyboard_destroy(m_keyboard);
        m_keyboard = nullptr;
    }
    for (auto &oi : m_outputInfos) {
        if (oi->out) {
            if (wl_output_get_version(oi->out) >= 3) wl_output_release(oi->out);
            else wl_output_destroy(oi->out);
            oi->out = nullptr;
        }
    }
    m_outputInfos.clear();
    m_outputsByName.clear();
    if (m_seat) {
        if (wl_seat_get_version(m_seat) >= 5) wl_seat_release(m_seat);
        else wl_seat_destroy(m_seat);
        m_seat = nullptr;
    }
    if (m_shm) {
        wl_shm_destroy(m_shm);
        m_shm = nullptr;
    }
    if (m_registry) {
        wl_registry_destroy(m_registry);
        m_registry = nullptr;
    }
    if (m_display) {
        if (m_displayOk) wl_display_flush(m_display);
        if (m_queue) {
            wl_event_queue_destroy(m_queue);
            m_queue = nullptr;
        }
        wl_display_disconnect(m_display);
        m_display = nullptr;
    } else if (m_queue) {
        wl_event_queue_destroy(m_queue);
        m_queue = nullptr;
    }
}

class HyprTarget : public Target
{
    Q_OBJECT
public:
    explicit HyprTarget(const QString &dir) : m_layouts(dir)
    {
        m_retryTimer.setSingleShot(true);
        m_retryTimer.setInterval(100);
        connect(&m_retryTimer, &QTimer::timeout, this, [this] {
            const auto pending = std::exchange(m_pendingFrameRetries, {});
            if (!m_worker) return;
            for (const int n : pending) {
                if (!slot(n)) continue;
                Command c;
                c.type = Command::RetryFrame;
                c.n = n;
                send(std::move(c));
            }
        });
        m_transformTimer.setSingleShot(true);
        m_transformTimer.setInterval(120);
        connect(&m_transformTimer, &QTimer::timeout, this, [this] {
            if (!m_worker || m_slots.empty()) return;
            QList<HyprMonitor> all;
            if (!hyprMonitors(&all, true)) { requestRecovery(); return; }
            applyGeometry(all, true, true);
            bool changed = false;
            for (const auto &sp : m_slots) {
                if (sp->inWorker && !sp->failed && sp->hasCurrent && sp->workerTransform != sp->current.transform) {
                    changed = true;
                    break;
                }
            }
            if (!changed) return;
            if (!restartWorker()) requestRecovery();
        });
        m_sizeRetryTimer.setSingleShot(true);
        m_sizeRetryTimer.setInterval(120);
        connect(&m_sizeRetryTimer, &QTimer::timeout, this, [this] {
            if (!m_worker || m_slots.empty()) return;
            QList<HyprMonitor> all;
            if (!hyprMonitors(&all, true)) { requestRecovery(); return; }
            applyGeometry(all, true, true);
            if (!restartWorker()) requestRecovery();
        });
        m_monitorTimer.setInterval(250);
        connect(&m_monitorTimer, &QTimer::timeout, this, [this] { checkMonitors(); });
    }
    ~HyprTarget() override { close(); }
    bool hasPermission() override { return true; }
    ClipboardBackend *clipboardBackend() override { return m_clip.get(); }

    bool open(const QList<Monitor> &l, QString *error) override
    {
        close();
        m_lostSent = false;
        if (l.isEmpty()) {
            if (error) *error = tr("No displays were requested.");
            return false;
        }
        const auto before = fetchMonitors();
        if (before.isEmpty()) {
            if (error) *error = tr("Hyprland's monitors could not be listed.");
            return false;
        }
        QSet<QString> existing;
        for (const auto &m : before) existing.insert(m.name);
        for (const auto &mon : l) {
            if (mon.w <= 0 || mon.h <= 0) {
                if (error) *error = tr("Invalid display size.");
                return false;
            }
            if (!mon.name.isEmpty() && !existing.contains(mon.name)) {
                if (error) *error = tr("Display %1 was not found.").arg(mon.name);
                return false;
            }
        }

        for (int i = 0; i < l.size(); ++i) {
            auto s = std::make_unique<Slot>();
            s->mon = l[i];
            s->outputName = s->isMirror() ? s->mon.name : kOutputPrefix + QString::number(i + 1);
            s->created = !s->isMirror();
            m_slots.push_back(std::move(s));
        }

        QSet<QString> mirroredOutputs;
        for (const auto &sp : m_slots) if (sp->isMirror()) mirroredOutputs.insert(sp->outputName);
        const auto rollback = [&] {
            m_retryTimer.stop();
            m_monitorTimer.stop();
            m_transformTimer.stop();
            m_sizeRetryTimer.stop();
            m_pendingFrameRetries.clear();
            m_frameFailures.clear();
            m_sizeMismatches.clear();
            m_recoveryUsed = false;
            m_recovering = false;
            m_worker.reset();
            restoreMovedMonitors();
            for (const auto &sp : m_slots)
                if (sp->createdId >= 0) removeCreatedOutput(sp->outputName, sp->createdId, 1000);
            m_slots.clear();
            m_rects.clear();
            m_fence = {};
            m_scale = 1;
            m_arranged = false;
            m_here = false;
            m_clip.reset();
            m_inhibitFd = QDBusUnixFileDescriptor();
            m_evalAvailable = false;
        };
        const auto abortOpen = [&](const QString &msg) -> bool {
            rollback();
            if (error) *error = msg;
            return false;
        };

        const int vcount = virtualCount();
        if (vcount == 0) {
            if (!updateGeometry(before)) return abortOpen(tr("The displays sent by the other computer were not found."));
            m_arranged = false;
            m_here = false;
            m_inhibitFd = inhibitSleep();
            QString werr;
            if (!startWorker(&werr)) return abortOpen(werr.isEmpty() ? tr("Hyprland could not start the display backend.") : werr);
            m_clip = createHyprClipboard();
            m_monitorTimer.start();
            return true;
        }

        m_evalAvailable = probeHyprEval();
        const auto saved = m_layouts.get(layoutSig());
        const auto savedPoint = [&saved](const QString &name, QPoint *out) {
            if (saved.isEmpty() || !saved.contains(name)) return false;
            const auto value = saved.value(name);
            if (!value.isObject()) return false;
            const auto o = value.toObject();
            if (!o.contains("x") || !o.contains("y")) return false;
            *out = QPoint(o.value("x").toInt(), o.value("y").toInt());
            return true;
        };

        QMap<QString, QPoint> desired;
        for (const auto &m : before) desired.insert(m.name, QPoint(m.x, m.y));
        QList<QRect> localRects;
        for (const auto &m : before) {
            if (isPontellaOutput(m.name)) continue;
            const QSize ls = m.logical();
            const QRect r(m.x, m.y, ls.width(), ls.height());
            if (r.width() > 0 && r.height() > 0) localRects << r;
        }
        if (m_slots[0]->isMirror()) {
            QRect mirrorRect;
            for (const auto &m : before) {
                if (m.name == m_slots[0]->mon.name) {
                    const QSize ls = m.logical();
                    mirrorRect = QRect(m.x, m.y, ls.width(), ls.height());
                    break;
                }
            }
            if (mirrorRect.isEmpty()) return abortOpen(tr("Display %1 was not found.").arg(m_slots[0]->mon.name));
            QList<Monitor> ml;
            for (const auto &sp : m_slots) ml << sp->mon;
            const auto beside = Layouts::placeBeside(ml, mirrorRect, localRects);
            qsizetype idx = 0;
            for (const auto &sp : m_slots) {
                if (sp->isMirror()) continue;
                if (idx < beside.size()) desired.insert(sp->outputName, beside[idx]);
                ++idx;
            }
        } else {
            QList<Monitor> ml;
            for (const auto &sp : m_slots) ml << sp->mon;
            const auto placed = extendPositions(ml, localRects);
            qsizetype idx = 0;
            for (const auto &sp : m_slots) {
                if (!sp->isMirror() && idx < placed.size()) desired.insert(sp->outputName, placed[idx++]);
            }
        }
        if (!saved.isEmpty()) {
            for (const auto &sp : m_slots) {
                if (sp->isMirror()) continue;
                if (QPoint p; savedPoint(sp->outputName, &p)) desired.insert(sp->outputName, p);
            }
            for (const auto &m : before) {
                if (mirroredOutputs.contains(m.name)) continue;
                if (QPoint p; savedPoint(m.name, &p)) desired.insert(m.name, p);
            }
        }
        int minX = INT_MAX, minY = INT_MAX;
        for (auto it = desired.cbegin(); it != desired.cend(); ++it) {
            if (mirroredOutputs.contains(it.key())) continue;
            minX = std::min(minX, it.value().x());
            minY = std::min(minY, it.value().y());
        }
        const QPoint shift(minX < 0 ? -minX : 0, minY < 0 ? -minY : 0);
        if (!shift.isNull()) for (auto it = desired.begin(); it != desired.end(); ++it) {
            if (!mirroredOutputs.contains(it.key())) it.value() += shift;
        }

        for (auto &sp : m_slots) {
            if (sp->isMirror()) continue;
            const QString requested = sp->outputName;
            {
                QList<HyprMonitor> pre;
                if (!hyprMonitors(&pre, true)) return abortOpen(tr("Hyprland's monitors could not be listed."));
                if (findMonitor(pre, requested))
                    return abortOpen(tr("Display %1 already exists. Close it before trying again.").arg(requested));
            }
            const QString response = hyprIpc(QStringLiteral("output create headless %1").arg(requested).toUtf8()).trimmed();
            if (response != QStringLiteral("ok")) {
                return abortOpen(tr("Hyprland could not create display %1: %2").arg(requested, response.isEmpty() ? tr("no response") : response));
            }
            bool found = false;
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 2000) {
                QList<HyprMonitor> ms;
                const auto *created = hyprMonitors(&ms, true) ? findMonitor(ms, requested) : nullptr;
                if (created && created->id >= 0) {
                    sp->createdId = created->id;
                    found = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (!found)
                return abortOpen(tr("Hyprland did not create display %1.").arg(requested));
        }

        QList<QPair<HyprMonitor, QPoint>> moves;
        for (const auto &m : before) {
            if (mirroredOutputs.contains(m.name)) continue;
            const QPoint target = desired.value(m.name, QPoint(m.x, m.y));
            if (target != QPoint(m.x, m.y)) moves.append({m, target});
        }
        for (const auto &move : moves) {
            const auto &m = move.first;
            const auto target = move.second;
            QString merr;
            if (!setHyprMonitor(m.name, m.width, m.height, m.refresh, target.x(), target.y(), m.scale, m.transform, m_evalAvailable, &merr)) {
                return abortOpen(tr("Hyprland did not move display %1: %2").arg(m.name, merr));
            }
            m_restore << m;
        }
        for (const auto &sp : m_slots) {
            if (sp->isMirror()) continue;
            const QPoint p = desired.value(sp->outputName);
            QString merr;
            if (!setHyprMonitor(sp->outputName, sp->mon.w, sp->mon.h, 60.0, p.x(), p.y(), 1.0, 0, m_evalAvailable, &merr)) {
                return abortOpen(tr("Hyprland did not configure display %1: %2").arg(sp->outputName, merr));
            }
        }

        const auto createdOutputError = [&](const QList<HyprMonitor> &all) -> QString {
            for (const auto &sp : m_slots) {
                if (sp->isMirror()) continue;
                HyprOutputCheck check;
                check.name = sp->outputName;
                check.requestedWidth = sp->mon.w;
                check.requestedHeight = sp->mon.h;
                if (const HyprMonitor *m = findMonitor(all, sp->outputName)) {
                    check.present = true;
                    check.disabled = m->disabled;
                    const QSize cap = m->captureSize();
                    check.width = cap.width();
                    check.height = cap.height();
                }
                const QString why = hyprlandOutputError(check);
                if (!why.isEmpty()) return why;
            }
            return {};
        };
        QList<HyprMonitor> finalAll;
        bool listed = false, verified = false;
        QElapsedTimer verifyTimer;
        verifyTimer.start();
        while (verifyTimer.elapsed() < 2000) {
            if (!hyprMonitors(&finalAll, true)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                continue;
            }
            listed = true;
            bool all = true;
            for (const auto &sp : m_slots) {
                if (sp->isMirror()) continue;
                const QPoint p = desired.value(sp->outputName);
                const HyprMonitor *found = findMonitor(finalAll, sp->outputName);
                if (!found || found->disabled || found->width <= 0 || found->height <= 0
                    || found->width != sp->mon.w || found->height != sp->mon.h
                    || found->captureSize() != QSize(sp->mon.w, sp->mon.h)
                    || found->x != p.x() || found->y != p.y()
                    || found->transform != 0 || std::abs(found->scale - 1.0) > 0.001) {
                    all = false;
                    break;
                }
            }
            if (all) {
                verified = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!verified) {
            if (!listed) return abortOpen(tr("Hyprland's monitors could not be listed."));
            const QString why = createdOutputError(finalAll);
            return abortOpen(why.isEmpty() ? tr("Hyprland did not apply the display layout.") : why);
        }
        if (!updateGeometry(finalAll)) return abortOpen(tr("Hyprland did not apply the display layout."));
        for (const auto &sp : m_slots) {
            if (sp->isMirror()) continue;
            const QSize cap = sp->current.captureSize();
            if (!sp->hasCurrent || sp->current.disabled || sp->current.width <= 0 || sp->current.height <= 0
                || cap.width() != sp->mon.w || cap.height() != sp->mon.h)
                return abortOpen(createdOutputError(finalAll));
        }

        m_arranged = true;
        m_here = false;
        m_inhibitFd = inhibitSleep();
        QString werr;
        if (!startWorker(&werr)) return abortOpen(werr.isEmpty() ? tr("Hyprland could not start the display backend.") : werr);
        m_clip = createHyprClipboard();
        m_monitorTimer.start();
        return true;
    }

    void close() override
    {
        ++m_generation;
        m_clip.reset();
        m_monitorTimer.stop();
        m_retryTimer.stop();
        m_transformTimer.stop();
        m_sizeRetryTimer.stop();
        m_pendingFrameRetries.clear();
        m_frameFailures.clear();
        m_sizeMismatches.clear();
        m_recoveryUsed = false;
        m_recovering = false;
        if (m_slots.empty() && !m_worker && m_restore.isEmpty()) {
            m_inhibitFd = QDBusUnixFileDescriptor();
            return;
        }
        saveLayout();
        m_worker.reset();
        restoreMovedMonitors();
        for (const auto &sp : m_slots) {
            if (sp->createdId >= 0 && !removeCreatedOutput(sp->outputName, sp->createdId, 1000))
                qWarning("could not remove display %s", qPrintable(sp->outputName));
        }
        m_slots.clear();
        m_rects.clear();
        m_fence = {};
        m_scale = 1;
        m_arranged = false;
        m_here = false;
        m_mouse = false;
        m_inhibitFd = QDBusUnixFileDescriptor();
        m_evalAvailable = false;
    }

    void startVideo(int n) override
    {
        if (auto *s = slot(n)) {
            s->active = true;
            if (s->failed) return;
            Command c;
            c.type = Command::StartVideo;
            c.n = n;
            send(std::move(c));
        }
    }
    void stopVideo(int n) override
    {
        if (auto *s = slot(n)) {
            s->active = false;
            Command c;
            c.type = Command::StopVideo;
            c.n = n;
            send(std::move(c));
        }
    }
    void setPaused(int n, bool on) override
    {
        if (auto *s = slot(n)) {
            s->paused = on;
            Command c;
            c.type = Command::Paused;
            c.n = n;
            c.on = on;
            send(std::move(c));
        }
    }

    void movePointer(int dx, int dy) override
    {
        if (!m_mouse || !m_here || m_slots.empty() || !m_worker) return;
        const double k = m_slots[0]->isMirror() ? m_scale : 1;
        if (int which = 0; m_fence.active()) {
            const auto p = m_fence.move(dx / k, dy / k, &which);
            if (which < 0 || which >= int(m_rects.size()) || which >= int(m_slots.size())) return;
            const auto r = m_rects[which];
            const double localX = p.x() - r.left();
            const double localY = p.y() - r.top();
            const int extentW = std::max(1, int(std::lround(r.width())));
            const int extentH = std::max(1, int(std::lround(r.height())));
            const int x = std::clamp(int(std::llround(localX / r.width() * extentW)), 0, extentW);
            const int y = std::clamp(int(std::llround(localY / r.height() * extentH)), 0, extentH);
            Command c;
            c.type = Command::Abs;
            c.n = which;
            c.a = x;
            c.b = y;
            c.c = extentW;
            c.d = extentH;
            send(std::move(c));
        } else {
            Command c;
            c.type = Command::Rel;
            c.x = dx / k;
            c.y = dy / k;
            send(std::move(c));
        }
    }
    void mouseButton(quint16 c, bool pressed) override
    {
        if (((!m_mouse || !m_here) && pressed) || m_slots.empty() || !m_worker) return;
        Command cmd;
        cmd.type = Command::Button;
        cmd.a = c;
        cmd.on = pressed;
        send(std::move(cmd));
    }
    void mouseWheel(int v, int h) override
    {
        if (!m_mouse || !m_here || m_slots.empty() || !m_worker || (!v && !h)) return;
        Command c;
        c.type = Command::Wheel;
        c.a = v;
        c.b = h;
        send(std::move(c));
    }
    void keyEvent(quint16 evdev, bool pressed) override
    {
        if (m_slots.empty() || !m_worker) return;
        Command c;
        c.type = Command::Key;
        c.a = evdev;
        c.on = pressed;
        send(std::move(c));
    }
    void setRemoteInput(bool here, bool mouse) override
    {
        m_mouse = mouse;
        if ((!mouse || !here) && m_worker) ++m_worker->mouseGeneration;
        setControl(here && mouse);
    }
    void setControl(bool here) override
    {
        if (m_slots.empty() || m_here == here) return;
        m_here = here;
        updateFence();
        centerPointer();
    }

public Q_SLOTS:
    // Kept for explicit simulated loss in tests; real worker loss goes through the generation check below
    void onWorkerLost(const QString &reason)
    {
        if (m_slots.empty() && !m_worker) return;
        finishWithLoss(reason);
    }
    void onWorkerLostForGeneration(int generation, const QString &reason)
    {
        if (generation != m_generation || !m_worker) return;
        qWarning("Hyprland backend connection lost: %s", qPrintable(reason));
        requestRecovery();
    }
    void onSlotFrameFailed(int generation, int n, const QString &why)
    {
        if (generation != m_generation || !m_worker) return;
        auto *s = slot(n);
        if (!s) return;
        checkMonitors();
        if (generation != m_generation || !m_worker) return;
        s = slot(n);
        if (!s || s->failed) return; // disabled slot is a slot failure, not a session loss
        const int failures = ++m_frameFailures[n];
        if (failures == 1) qWarning("display %d: %s", n, qPrintable(why));
        if (failures > 30) {
            const QString name = s->outputName;
            finishWithLoss(tr("Display %1 was not found.").arg(name));
            return;
        }
        m_pendingFrameRetries.insert(n);
        if (!m_retryTimer.isActive()) m_retryTimer.start();
    }
    void onSlotCaptureSizeMismatch(int generation, int n, int gotW, int gotH, int wantW, int wantH)
    {
        if (generation != m_generation || !m_worker) return;
        auto *s = slot(n);
        if (!s) return;
        m_pendingFrameRetries.remove(n);
        m_frameFailures.remove(n);
        const int attempts = ++m_sizeMismatches[n];
        if (attempts == 1)
            qWarning("display %d: Hyprland offered a %dx%d capture while %dx%d was expected; reconnecting",
                     n, gotW, gotH, wantW, wantH);
        if (attempts > 25) {
            finishWithLoss(QStringLiteral("Hyprland closed the displays"));
            return;
        }
        if (!m_sizeRetryTimer.isActive()) m_sizeRetryTimer.start();
    }
    void onSlotCaptureSizeOk(int generation, int n)
    {
        if (generation != m_generation) return;
        m_sizeMismatches.remove(n);
    }
    void onFrameRecovered(int generation, int n)
    {
        if (generation != m_generation) return;
        m_frameFailures.remove(n);
        // The capture may have succeeded with the new mode even if the first monitors -j read was still old
        checkMonitors();
    }
    void onFrameResized(int generation, int n)
    {
        Q_UNUSED(n);
        if (generation != m_generation) return;
        checkMonitors();
    }

private:
    struct Slot {
        Monitor mon;
        QString outputName;
        bool created = false;
        int createdId = -1;
        bool active = false;
        bool paused = false;
        bool failed = false;
        bool inWorker = false;
        int workerTransform = -1;
        HyprMonitor current;
        HyprMonitor lastGeometry;
        bool hasCurrent = false;
        bool hasLastGeometry = false;
        QRectF rect;
        std::unique_ptr<FrameEncoder> encoder;
        bool isMirror() const { return !mon.name.isEmpty(); }
    };
    Slot *slot(int n) const { return n >= 0 && n < int(m_slots.size()) ? m_slots[size_t(n)].get() : nullptr; }
    int virtualCount() const { return int(std::count_if(m_slots.begin(), m_slots.end(), [](const auto &p) { return !p->isMirror(); })); }
    QString layoutSig() const
    {
        QList<Monitor> l;
        for (const auto &p : m_slots) l << p->mon;
        return Layouts::signature(l);
    }
    void send(Command c)
    {
        if (m_worker) m_worker->enqueue(std::move(c));
    }
    int firstValidSlot() const
    {
        for (int i = 0; i < int(m_rects.size()); ++i) if (!m_rects[i].isEmpty()) return i;
        return -1;
    }

    bool updateGeometry(const QList<HyprMonitor> &ms, bool requireAll = true)
    {
        if (m_slots.empty()) return false;
        QList<QRectF> rects;
        bool allValid = true, any = false;
        double firstScale = 1;
        for (size_t i = 0; i < m_slots.size(); ++i) {
            auto &sp = *m_slots[i];
            const HyprMonitor *found = findMonitor(ms, sp.outputName);
            bool active = false;
            if (found && !found->disabled && found->width > 0 && found->height > 0) {
                const QSize ls = found->logical();
                if (ls.width() > 0 && ls.height() > 0) {
                    sp.current = *found;
                    sp.hasCurrent = true;
                    if (sp.created) {
                        sp.lastGeometry = *found;
                        sp.hasLastGeometry = true;
                    }
                    sp.rect = QRectF(found->x, found->y, ls.width(), ls.height());
                    sp.failed = false;
                    rects << sp.rect;
                    any = true;
                    if (i == 0 && sp.isMirror()) firstScale = found->scale > 0 ? found->scale : 1;
                    active = true;
                }
            }
            if (!active) {
                if (found) {
                    sp.current = *found;
                    sp.hasCurrent = true;
                }
                sp.rect = QRectF();
                sp.failed = true;
                rects << QRectF();
                allValid = false;
            }
        }
        m_rects = rects;
        if (!any || (requireAll && !allValid)) {
            m_rects = rects;
            m_fence = {};
            m_scale = 1;
            return false;
        }
        m_scale = (m_slots[0]->isMirror() && firstScale > 0) ? firstScale : 1;
        updateFence();
        return allValid || !requireAll;
    }

    void applyGeometry(const QList<HyprMonitor> &ms, bool allowFailed, bool notifyWorker)
    {
        QList<bool> wasFailed;
        wasFailed.reserve(int(m_slots.size()));
        for (const auto &sp : m_slots) wasFailed << sp->failed;
        const auto oldRects = m_rects;
        updateGeometry(ms, !allowFailed);
        if (!notifyWorker || !m_worker) return;
        for (int i = 0; i < int(m_slots.size()); ++i) {
            if (wasFailed[i] == m_slots[size_t(i)]->failed) continue;
            if (m_slots[size_t(i)]->failed) {
                m_frameFailures.remove(i);
                m_pendingFrameRetries.remove(i);
                Command c;
                c.type = Command::StopVideo;
                c.n = i;
                send(std::move(c));
                qWarning("display %d: output %s is disabled or unavailable (slot failure)", i, qPrintable(m_slots[size_t(i)]->outputName));
            } else if (m_slots[size_t(i)]->active && m_slots[size_t(i)]->inWorker) {
                Command c;
                c.type = Command::StartVideo;
                c.n = i;
                send(std::move(c));
            }
        }
        if (m_rects != oldRects && m_here) centerPointer();
    }

    void updateFence()
    {
        if (m_slots.empty() || !m_slots[0]->isMirror() || !m_here || m_rects.isEmpty()) { m_fence = {}; return; }
        if (m_fence.active() && m_fence.bounds() == m_rects) return; // polling must not reset the pointer position
        m_fence = {};
        m_fence.setBounds(m_rects);
    }

    bool hasMissingCreated(const QList<HyprMonitor> &all) const
    {
        for (const auto &sp : m_slots) {
            if (!sp->created) continue;
            const auto *m = findMonitor(all, sp->outputName);
            if (!m || m->id != sp->createdId) return true;
        }
        return false;
    }

    void checkMonitors()
    {
        if (m_slots.empty() || m_recovering) return;
        if (!m_worker) {
            requestRecovery();
            return;
        }
        QList<HyprMonitor> all;
        if (!hyprMonitors(&all, true)) {
            requestRecovery();
            return;
        }
        if (hasMissingCreated(all)) {
            requestRecovery();
            return;
        }
        applyGeometry(all, true, true);
        bool needRestart = false;
        bool transformChange = false;
        for (const auto &sp : m_slots) {
            const bool shouldInclude = !sp->failed && sp->hasCurrent;
            if (sp->inWorker != shouldInclude) {
                needRestart = true;
                break;
            }
            if (shouldInclude && sp->workerTransform != sp->current.transform) transformChange = true;
        }
        if (needRestart) {
            m_transformTimer.stop();
            if (!restartWorker()) requestRecovery();
        } else if (transformChange) {
            // Stop capturing on the old connection while Hyprland applies the soft transform rule.
            for (int i = 0; i < int(m_slots.size()); ++i) {
                const auto &sp = *m_slots[size_t(i)];
                if (!sp.inWorker || sp.failed || !sp.hasCurrent || sp.workerTransform == sp.current.transform) continue;
                Command c;
                c.type = Command::StopVideo;
                c.n = i;
                send(std::move(c));
            }
            m_transformTimer.start();
        }
    }

    void refreshMirrorGeometry() { checkMonitors(); }

    bool startWorker(QString *error)
    {
        for (auto &sp : m_slots) { sp->inWorker = false; sp->workerTransform = -1; }
        QList<WorkerSpec> specs;
        for (size_t i = 0; i < m_slots.size(); ++i) {
            auto &s = *m_slots[i];
            if (s.failed || !s.hasCurrent) continue; // unavailable/disabled slots are left out of the connection
            s.encoder = std::make_unique<FrameEncoder>();
            connect(s.encoder.get(), &FrameEncoder::packet, this, [this, n = int(i)](bool keyframe, const QByteArray &data) {
                Q_EMIT packet(n, keyframe, data);
            }, Qt::QueuedConnection);
            connect(s.encoder.get(), &FrameEncoder::failed, this, [n = int(i)](const QString &why) {
                qWarning("display %d: %s", n, qPrintable(why));
            }, Qt::QueuedConnection);
            const QSize cap = s.current.captureSize();
            specs.append({s.outputName, s.encoder.get(), s.isMirror(), int(i), cap.width(), cap.height()});
        }
        const int generation = ++m_generation;
        auto w = std::make_unique<WaylandWorker>(this, specs, generation);
        if (!w->ok()) {
            if (error) *error = w->error();
            return false;
        }
        for (auto &sp : m_slots) {
            if (sp->failed || !sp->hasCurrent) continue;
            sp->inWorker = true;
            sp->workerTransform = sp->current.transform;
        }
        m_worker = std::move(w);
        return true;
    }

    // Hyprland keeps the old screencopy session constraints when an output transform changes
    // (scale and mode changes update it, transforms do not). A fresh Wayland connection gets a
    // fresh session with the swapped buffer dimensions. Input devices are recreated too.
    bool restartWorker()
    {
        m_worker.reset();
        m_retryTimer.stop();
        m_transformTimer.stop();
        m_sizeRetryTimer.stop();
        m_pendingFrameRetries.clear();
        m_frameFailures.clear();
        QString error;
        if (!startWorker(&error)) {
            qWarning("Hyprland could not restart the display backend: %s", qPrintable(error));
            return false;
        }
        for (int i = 0; i < int(m_slots.size()); ++i) {
            auto &sp = *m_slots[size_t(i)];
            if (!sp.inWorker || !sp.active) continue;
            if (sp.paused) {
                Command p;
                p.type = Command::Paused;
                p.n = i;
                p.on = true;
                send(std::move(p));
            }
            Command c;
            c.type = Command::StartVideo;
            c.n = i;
            send(std::move(c));
        }
        if (m_here) centerPointer();
        return true;
    }

    void finishWithLoss(const QString &reason)
    {
        if (std::exchange(m_lostSent, true)) return;
        close();
        Q_EMIT lost(reason);
    }

    void failClosed() { finishWithLoss(QStringLiteral("Hyprland closed the displays")); }

    bool recreateDisplays()
    {
        m_worker.reset();
        QList<HyprMonitor> all;
        if (!hyprMonitors(&all, true)) return false;
        // Remove any of our own remaining headless outputs, then recreate every created slot at its last geometry
        for (const auto &sp : m_slots) {
            if (!sp->created) continue;
            if (findMonitor(all, sp->outputName) && !removeCreatedOutput(sp->outputName, sp->createdId, 1500)) return false;
            sp->createdId = -1;
        }
        all.clear();
        if (!hyprMonitors(&all, true)) return false;
        for (const auto &sp : m_slots) {
            if (sp->created) {
                if (findMonitor(all, sp->outputName)) return false;
                continue;
            }
            const auto *m = findMonitor(all, sp->outputName);
            if (!m || m->disabled || m->width <= 0 || m->height <= 0) return false;
        }
        for (const auto &sp : m_slots) {
            if (!sp->created) continue;
            const QString response = hyprIpc(QStringLiteral("output create headless %1").arg(sp->outputName).toUtf8()).trimmed();
            if (response != QStringLiteral("ok")) return false;
            bool appeared = false;
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 2000) {
                QList<HyprMonitor> active;
                if (!hyprMonitors(&active)) return false;
                if (const auto *m = findMonitor(active, sp->outputName); m && m->id >= 0 && !m->disabled && m->width > 0 && m->height > 0) {
                    sp->createdId = m->id;
                    appeared = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            if (!appeared) return false;
            int w = sp->mon.w, h = sp->mon.h, x = 0, y = 0, transform = 0;
            double scale = 1, refresh = 60;
            if (sp->hasLastGeometry) {
                w = sp->lastGeometry.width > 0 ? sp->lastGeometry.width : w;
                h = sp->lastGeometry.height > 0 ? sp->lastGeometry.height : h;
                x = sp->lastGeometry.x;
                y = sp->lastGeometry.y;
                scale = sp->lastGeometry.scale > 0 ? sp->lastGeometry.scale : 1;
                transform = sp->lastGeometry.transform;
                refresh = sp->lastGeometry.refresh > 0 ? sp->lastGeometry.refresh : 60;
            }
            QString merr;
            if (!setHyprMonitor(sp->outputName, w, h, refresh, x, y, scale, transform, m_evalAvailable, &merr)) return false;
        }
        QElapsedTimer verifyTimer;
        verifyTimer.start();
        bool verified = false;
        while (verifyTimer.elapsed() < 2000) {
            QList<HyprMonitor> active;
            if (!hyprMonitors(&active, true)) return false;
            bool ok = true;
            for (const auto &sp : m_slots) {
                const auto *m = findMonitor(active, sp->outputName);
                if (!m || m->disabled || m->width <= 0 || m->height <= 0) {
                    ok = false;
                    break;
                }
                if (sp->created && sp->hasLastGeometry
                    && (m->x != sp->lastGeometry.x || m->y != sp->lastGeometry.y || m->width != sp->lastGeometry.width
                        || m->height != sp->lastGeometry.height || m->transform != sp->lastGeometry.transform
                        || std::abs(m->scale - sp->lastGeometry.scale) > 0.001)) {
                    ok = false;
                    break;
                }
            }
            if (ok) {
                verified = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!verified) return false;
        if (!hyprMonitors(&all, true) || !updateGeometry(all, true)) return false;
        QString werr;
        if (!startWorker(&werr)) return false;
        m_frameFailures.clear();
        m_pendingFrameRetries.clear();
        for (int i = 0; i < int(m_slots.size()); ++i) {
            auto &sp = *m_slots[size_t(i)];
            if (!sp.active) continue;
            if (sp.paused) {
                Command p;
                p.type = Command::Paused;
                p.n = i;
                p.on = true;
                send(std::move(p));
            }
            Command c;
            c.type = Command::StartVideo;
            c.n = i;
            send(std::move(c));
        }
        return true;
    }

    void requestRecovery()
    {
        if (m_slots.empty() || m_recovering) return;
        if (m_recoveryUsed) {
            failClosed();
            return;
        }
        m_recoveryUsed = true;
        m_recovering = true;
        m_monitorTimer.stop();
        m_retryTimer.stop();
        m_pendingFrameRetries.clear();
        const bool ok = recreateDisplays();
        m_recovering = false;
        if (!ok) {
            failClosed();
            return;
        }
        m_frameFailures.clear();
        m_monitorTimer.start();
        if (m_here) centerPointer();
    }

    void centerPointer()
    {
        if (!m_mouse || m_slots.empty() || !m_worker) return;
        if (m_here) {
            m_fence.center();
            const int n = firstValidSlot();
            if (n < 0) return;
            Command c;
            c.type = Command::CenterSlot;
            c.n = n;
            send(std::move(c));
            return;
        }
        // Control is elsewhere: return to a screen visible on this computer without using a mirrored output's bound pointer
        const auto ms = fetchMonitors();
        const HyprMonitor *target = nullptr;
        if (!m_slots.empty() && m_slots[0]->isMirror()) {
            for (const auto &m : ms) if (m.name == m_slots[0]->mon.name) { target = &m; break; }
        }
        if (!target) {
            for (const auto &m : ms) {
                if (isPontellaOutput(m.name)) continue;
                target = &m;
                break;
            }
        }
        QPointF cursor;
        if (!target || !fetchCursorPos(&cursor)) return; // No delayed moves after returning control.
        const QSize ls = target->logical();
        const QPointF center(target->x + ls.width() / 2.0, target->y + ls.height() / 2.0);
        Command c;
        c.type = Command::Rel;
        c.x = center.x() - cursor.x();
        c.y = center.y() - cursor.y();
        send(std::move(c));
    }

    void restoreMovedMonitors()
    {
        const auto restore = m_restore;
        m_restore.clear();
        if (hyprSocketPath().isEmpty()) return; // nothing to restore when Hyprland is gone
        QList<HyprMonitor> current;
        if (!hyprMonitors(&current)) return; // socket stale or compositor unreachable: nothing to restore
        for (const auto &m : restore) {
            QString error;
            if (!setHyprMonitor(m.name, m.width, m.height, m.refresh, m.x, m.y, m.scale, m.transform, m_evalAvailable, &error))
                qWarning("could not restore display %s: %s", qPrintable(m.name), qPrintable(error));
        }
    }

    void saveLayout()
    {
        if (!std::exchange(m_arranged, false)) return;
        if (virtualCount() <= 0) return;
        const auto ms = fetchMonitors();
        QJsonObject o;
        for (const auto &m : ms) {
            o.insert(m.name, QJsonObject{{"x", m.x}, {"y", m.y}});
        }
        if (o.size() < virtualCount() + 1) return;
        for (const auto &sp : m_slots) if (!o.contains(sp->outputName)) return;
        m_layouts.save(layoutSig(), o);
    }

    const Layouts m_layouts;
    std::vector<std::unique_ptr<Slot>> m_slots;
    std::unique_ptr<WaylandWorker> m_worker;
    std::unique_ptr<ClipboardBackend> m_clip;
    QList<QRectF> m_rects;
    QList<HyprMonitor> m_restore;
    HyprPointerFence m_fence;
    QTimer m_retryTimer, m_monitorTimer, m_transformTimer, m_sizeRetryTimer;
    QSet<int> m_pendingFrameRetries;
    QHash<int, int> m_frameFailures, m_sizeMismatches;
    QDBusUnixFileDescriptor m_inhibitFd;
    double m_scale = 1;
    int m_generation = 0;
    bool m_mouse = false;
    bool m_arranged = false, m_here = false, m_evalAvailable = false;
    bool m_recoveryUsed = false, m_recovering = false, m_lostSent = false;

};
}

QString hyprlandOutputError(const HyprOutputCheck &check)
{
    if (!check.present)
        return QCoreApplication::translate("HyprTarget", "Hyprland did not create display %1.").arg(check.name);
    if (check.width <= 0 || check.height <= 0)
        return QCoreApplication::translate("HyprTarget", "Display %1 has an invalid resolution (%2x%3).")
            .arg(check.name).arg(check.width).arg(check.height);
    if (check.disabled)
        return QCoreApplication::translate("HyprTarget", "Display %1 is still disabled in Hyprland.").arg(check.name);
    if (check.width != check.requestedWidth || check.height != check.requestedHeight)
        return QCoreApplication::translate("HyprTarget", "Hyprland configured display %1 at %2x%3 instead of the requested %4x%5.")
            .arg(check.name).arg(check.width).arg(check.height).arg(check.requestedWidth).arg(check.requestedHeight);
    return {};
}

bool hasHyprland()
{
    return !qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").isEmpty() && !hyprSocketPath().isEmpty();
}

std::unique_ptr<Target> createHyprTarget(const QString &dir)
{
    return std::make_unique<HyprTarget>(dir);
}

#include "target_hyprland.moc"
