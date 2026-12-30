// Virtual displays, keyboard and mouse on Hyprland.
#include "frame_encoder.h"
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
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
// Hyprland IPC. Hyprland 0.57 rejects "keyword monitor" and needs the Lua eval fallback
QString hyprSocketPath()
{
    const auto sig = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.isEmpty()) return {};
    const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (!runtime.isEmpty()) {
        const QString p = runtime + "/hypr/" + sig + "/.socket.sock";
        if (QFileInfo::exists(p)) return p;
    }
    const QString p = "/tmp/hypr/" + sig + "/.socket.sock";
    return QFileInfo::exists(p) ? p : QString();
}

QString hyprIpc(const QByteArray &cmd, int timeoutMs = 1500)
{
    const QString path = hyprSocketPath();
    if (path.isEmpty()) return {};
    QLocalSocket s;
    s.connectToServer(path);
    if (!s.waitForConnected(timeoutMs)) return {};
    s.write(cmd);
    s.flush();
    const qintptr sd = s.socketDescriptor();
    if (sd >= 0) ::shutdown(int(sd), SHUT_WR);
    QByteArray out;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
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
    return QString::fromUtf8(out);
}

struct HyprMonitor {
    QString name;
    int width = 0, height = 0;
    double refresh = 0;
    int x = 0, y = 0;
    double scale = 1;
    int transform = 0;
    bool disabled = false;
    QSize logical() const
    {
        QSize s(int(std::lround(width / scale)), int(std::lround(height / scale)));
        if (transform % 2) s.transpose();
        return s;
    }
};

QList<HyprMonitor> fetchMonitors()
{
    QList<HyprMonitor> l;
    const auto text = hyprIpc("j/monitors");
    const auto arr = QJsonDocument::fromJson(text.toUtf8()).array();
    for (const auto &v : arr) {
        const auto o = v.toObject();
        HyprMonitor m;
        m.name = o["name"].toString();
        m.width = o["width"].toInt();
        m.height = o["height"].toInt();
        m.refresh = o["refreshRate"].toDouble();
        m.x = o["x"].toInt();
        m.y = o["y"].toInt();
        m.scale = o["scale"].toDouble(1);
        m.transform = o["transform"].toInt();
        m.disabled = o["disabled"].toBool(false);
        if (m.scale <= 0) m.scale = 1;
        if (!m.name.isEmpty() && !m.disabled && m.width > 0 && m.height > 0) l << m;
    }
    return l;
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

uint32_t monotonicMs()
{
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

struct Command {
    enum Type { StartVideo, StopVideo, Paused, Rel, Abs, Button, Key, Wheel, CenterSlot, CenterOutput } type = Rel;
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
    QString outputName;
    wl_output *output = nullptr;
    zwlr_virtual_pointer_v1 *boundPointer = nullptr;
    FrameEncoder *encoder = nullptr;
    std::unique_ptr<EncodeWorker> encode;
    bool active = false;
    bool paused = false;
    bool keyframe = false;
    bool lost = false;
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

// Own Wayland connection on its own thread/event queue. Never touches Qt objects other than queued signals.
struct WaylandWorker {
    explicit WaylandWorker(QObject *owner, const QList<QPair<QString, FrameEncoder*>> &specs);
    ~WaylandWorker();
    bool ok() const { return m_ok; }
    QString error() const { return m_initError; }
    void enqueue(Command c);

    QObject *m_owner = nullptr;
    std::vector<std::unique_ptr<WorkerSlot>> m_slots;
    std::thread m_thread;
    int m_wakeFd = -1;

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
    std::map<wl_output*, zwlr_virtual_pointer_v1*> m_otherPointers;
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
    WorkerSlot *slot(int n) { return n >= 0 && n < int(m_slots.size()) ? m_slots[size_t(n)].get() : nullptr; }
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
        if (m_owner) QMetaObject::invokeMethod(m_owner, "onWorkerLost", Qt::QueuedConnection, Q_ARG(QString, reason));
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
    void requestFrame(WorkerSlot *s);
    void onFrameBuffer(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t format, uint32_t width, uint32_t height, uint32_t stride);
    void onFrameFlags(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, uint32_t flags);
    void onFrameReady(WorkerSlot *s, zwlr_screencopy_frame_v1 *f);
    void onFrameFailed(WorkerSlot *s, zwlr_screencopy_frame_v1 *f);
    void failFrame(WorkerSlot *s, zwlr_screencopy_frame_v1 *f, const QString &why);
    bool allocateBuffers(WorkerSlot &s, int w, int h, int stride);
    void destroyBuffers(WorkerSlot &s);
    zwlr_virtual_pointer_v1 *pointerForOutput(wl_output *out);
};

WaylandWorker::WaylandWorker(QObject *owner, const QList<QPair<QString, FrameEncoder*>> &specs) : m_owner(owner)
{
    m_wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (m_wakeFd < 0) {
        m_ok = false;
        m_initError = QStringLiteral("Could not create the event channel.");
        m_initDone = true;
        return;
    }
    for (const auto &sp : specs) {
        auto s = std::make_unique<WorkerSlot>();
        s->worker = this;
        s->outputName = sp.first;
        s->encoder = sp.second;
        s->encode = std::make_unique<EncodeWorker>(sp.second);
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
            m_screencopyMgr = static_cast<zwlr_screencopy_manager_v1*>(wl_registry_bind(reg, name, &zwlr_screencopy_manager_v1_interface, 1));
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
        switch (c.type) {
        case Command::StartVideo:
            if (auto *s = slot(c.n)) {
                s->active = true;
                s->keyframe = true;
                requestFrame(s);
            }
            break;
        case Command::StopVideo:
            if (auto *s = slot(c.n)) s->active = false;
            break;
        case Command::Paused:
            if (auto *s = slot(c.n)) {
                s->paused = c.on;
                if (s->paused) { if (s->encode) s->encode->clearPending(); }
                else if (s->active) requestFrame(s);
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
            if (auto *s = slot(0); s && s->boundPointer) {
                zwlr_virtual_pointer_v1_motion_absolute(s->boundPointer, now, 1, 1, 2, 2);
                touch(s->boundPointer);
            }
            break;
        case Command::CenterOutput:
            if (auto *out = m_outputsByName.value(c.name, nullptr); out) {
                if (auto *p = pointerForOutput(out)) {
                    zwlr_virtual_pointer_v1_motion_absolute(p, now, 1, 1, 2, 2);
                    touch(p);
                }
            }
            break;
        }
    }
    for (auto *p : touched) zwlr_virtual_pointer_v1_frame(p);
}

zwlr_virtual_pointer_v1 *WaylandWorker::pointerForOutput(wl_output *out)
{
    if (!out || !m_vptrMgr || !m_seat) return nullptr;
    for (auto &sp : m_slots) if (sp->output == out && sp->boundPointer) return sp->boundPointer;
    if (auto it = m_otherPointers.find(out); it != m_otherPointers.end()) return it->second;
    auto *p = zwlr_virtual_pointer_manager_v1_create_virtual_pointer_with_output(m_vptrMgr, m_seat, out);
    if (!p) return nullptr;
    setQueue(p);
    m_otherPointers[out] = p;
    return p;
}

void WaylandWorker::requestFrame(WorkerSlot *s)
{
    if (!s || !s->active || s->paused || s->lost || s->frame || !m_screencopyMgr || !s->output || m_lostReported.load()) return;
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
    s->frameFlags = 0;
    s->activeBuffer = s->nextBuffer;
    s->nextBuffer = 1 - s->nextBuffer;
    s->frameHasBuffer = true;
    s->frameCopied = true;
    zwlr_screencopy_frame_v1_copy(f, s->buffers[s->activeBuffer].buffer);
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
            if (s->encode) s->encode->push(s->pixels, QSize(w, h), std::exchange(s->keyframe, false));
        }
    }
    s->frameCopied = false;
    s->frameHasBuffer = false;
    s->frameFlags = 0;
    s->activeBuffer = -1;
    if (s->active && !s->paused && !s->lost) requestFrame(s);
}

void WaylandWorker::onFrameFailed(WorkerSlot *s, zwlr_screencopy_frame_v1 *f)
{
    if (!s || s->frame != f) return;
    failFrame(s, f, QStringLiteral("Hyprland could not capture the display."));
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
    for (auto &p : m_otherPointers) if (p.second) zwlr_virtual_pointer_v1_destroy(p.second);
    m_otherPointers.clear();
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
        m_centerTimer.setSingleShot(true);
        m_centerTimer.setInterval(300);
        connect(&m_centerTimer, &QTimer::timeout, this, [this] {
            if (m_needCenter && !m_slots.empty() && m_worker) centerPointer();
        });
    }
    ~HyprTarget() override { close(); }
    bool hasPermission() override { return true; }

    bool open(const QList<Monitor> &l, QString *error) override
    {
        close();
        m_evalAvailable = probeHyprEval();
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
            s->outputName = s->isMirror() ? s->mon.name : QStringLiteral("Pontella-%1").arg(i + 1);
            s->created = !s->isMirror();
            m_slots.push_back(std::move(s));
        }

        QStringList createdOutputs;
        const auto rollback = [&] {
            m_centerTimer.stop();
            m_worker.reset();
            restoreMovedMonitors();
            for (auto it = createdOutputs.crbegin(); it != createdOutputs.crend(); ++it) removeOutputIpc(*it);
            m_slots.clear();
            m_rects.clear();
            m_fence = {};
            m_scale = 1;
            m_arranged = false;
            m_here = false;
            m_needCenter = false;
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
            m_needCenter = false;
            m_inhibitFd = inhibitSleep();
            QString werr;
            if (!startWorker(&werr)) return abortOpen(werr.isEmpty() ? tr("Hyprland could not start the display backend.") : werr);
            return true;
        }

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
            if (m.name.contains("Pontella-")) continue;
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
            const auto placed = Layouts::extendPositions(ml, localRects);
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
                if (QPoint p; savedPoint(m.name, &p)) desired.insert(m.name, p);
            }
        }
        int minX = INT_MAX, minY = INT_MAX;
        for (const auto &p : desired) {
            minX = std::min(minX, p.x());
            minY = std::min(minY, p.y());
        }
        const QPoint shift(minX < 0 ? -minX : 0, minY < 0 ? -minY : 0);
        if (!shift.isNull()) for (auto &p : desired) p += shift;

        QSet<QString> knownNames;
        for (const auto &m : before) knownNames.insert(m.name);
        for (auto &sp : m_slots) {
            if (sp->isMirror()) continue;
            const QString requested = sp->outputName;
            const QString response = hyprIpc(QStringLiteral("output create headless %1").arg(requested).toUtf8()).trimmed();
            if (response != QStringLiteral("ok")) {
                return abortOpen(tr("Hyprland could not create display %1: %2").arg(requested, response.isEmpty() ? tr("no response") : response));
            }
            createdOutputs << requested;
            knownNames.insert(requested);
            QString actual = requested;
            bool found = false;
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 2000) {
                const auto ms = fetchMonitors();
                bool exact = false;
                QString candidate;
                for (const auto &m : ms) {
                    if (m.name == requested) {
                        exact = true;
                        break;
                    }
                    if (!knownNames.contains(m.name) && candidate.isEmpty()) candidate = m.name;
                }
                if (exact) {
                    actual = requested;
                    found = true;
                    break;
                }
                if (!candidate.isEmpty()) {
                    actual = candidate;
                    found = true;
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (!found) return abortOpen(tr("Hyprland did not create display %1.").arg(requested));
            if (actual != requested) {
                if (desired.contains(requested)) {
                    const QPoint p = desired.take(requested);
                    desired.insert(actual, p);
                }
                sp->outputName = actual;
                createdOutputs.last() = actual;
                knownNames.remove(requested);
            }
            knownNames.insert(actual);
        }

        QList<QPair<HyprMonitor, QPoint>> moves;
        for (const auto &m : before) {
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

        QList<HyprMonitor> finalMs;
        bool verified = false;
        QElapsedTimer verifyTimer;
        verifyTimer.start();
        while (verifyTimer.elapsed() < 2000) {
            finalMs = fetchMonitors();
            bool all = true;
            for (const auto &sp : m_slots) {
                if (sp->isMirror()) continue;
                const QPoint p = desired.value(sp->outputName);
                const HyprMonitor *found = nullptr;
                for (const auto &m : finalMs) if (m.name == sp->outputName) { found = &m; break; }
                if (!found || found->width != sp->mon.w || found->height != sp->mon.h || found->x != p.x() || found->y != p.y()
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
        if (!verified || !updateGeometry(finalMs)) return abortOpen(tr("Hyprland did not apply the display layout."));

        m_arranged = true;
        m_here = false;
        m_needCenter = false;
        m_inhibitFd = inhibitSleep();
        QString werr;
        if (!startWorker(&werr)) return abortOpen(werr.isEmpty() ? tr("Hyprland could not start the display backend.") : werr);
        return true;
    }

    void close() override
    {
        if (m_slots.empty() && !m_worker && m_restore.isEmpty()) return;
        saveLayout();
        m_centerTimer.stop();
        m_worker.reset();
        restoreMovedMonitors();
        for (const auto &sp : m_slots) if (sp->created) removeOutputIpc(sp->outputName);
        m_slots.clear();
        m_rects.clear();
        m_fence = {};
        m_scale = 1;
        m_arranged = false;
        m_here = false;
        m_needCenter = false;
        m_inhibitFd = QDBusUnixFileDescriptor();
        m_evalAvailable = false;
    }

    void startVideo(int n) override
    {
        if (auto *s = slot(n)) {
            s->active = true;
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
        if (m_slots.empty() || !m_worker) return;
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
        if (m_slots.empty() || !m_worker) return;
        Command cmd;
        cmd.type = Command::Button;
        cmd.a = c;
        cmd.on = pressed;
        send(std::move(cmd));
    }
    void mouseWheel(int v, int h) override
    {
        if (m_slots.empty() || !m_worker || (!v && !h)) return;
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
    void setControl(bool here) override
    {
        if (m_slots.empty() || m_here == here) return;
        m_here = here;
        centerPointer();
    }

public Q_SLOTS:
    void onWorkerLost(const QString &reason)
    {
        if (m_slots.empty() && !m_worker) return;
        close();
        Q_EMIT lost(reason);
    }

private:
    struct Slot {
        Monitor mon;
        QString outputName;
        bool created = false;
        bool active = false;
        bool paused = false;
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

    bool updateGeometry(const QList<HyprMonitor> &ms)
    {
        QList<QRectF> rects;
        for (const auto &sp : m_slots) {
            const HyprMonitor *found = nullptr;
            for (const auto &m : ms) if (m.name == sp->outputName) { found = &m; break; }
            if (!found) {
                m_rects.clear();
                m_fence = {};
                return false;
            }
            const QSize ls = found->logical();
            if (ls.width() <= 0 || ls.height() <= 0) {
                m_rects.clear();
                m_fence = {};
                return false;
            }
            rects << QRectF(found->x, found->y, ls.width(), ls.height());
        }
        if (rects.isEmpty()) {
            m_rects.clear();
            m_fence = {};
            return false;
        }
        m_rects = rects;
        m_scale = double(m_slots[0]->mon.w) / m_rects[0].width();
        if (m_scale <= 0) m_scale = 1;
        m_fence = {};
        if (m_slots[0]->isMirror() && m_rects.size() < ms.size()) m_fence.setBounds(m_rects);
        return true;
    }

    bool startWorker(QString *error)
    {
        for (size_t i = 0; i < m_slots.size(); ++i) {
            auto &s = *m_slots[i];
            s.encoder = std::make_unique<FrameEncoder>();
            connect(s.encoder.get(), &FrameEncoder::packet, this, [this, n = int(i)](bool keyframe, const QByteArray &data) {
                Q_EMIT packet(n, keyframe, data);
            }, Qt::QueuedConnection);
            connect(s.encoder.get(), &FrameEncoder::failed, this, [n = int(i)](const QString &why) {
                qWarning("display %d: %s", n, qPrintable(why));
            }, Qt::QueuedConnection);
        }
        QList<QPair<QString, FrameEncoder*>> specs;
        for (const auto &sp : m_slots) specs.append({sp->outputName, sp->encoder.get()});
        auto w = std::make_unique<WaylandWorker>(this, specs);
        if (!w->ok()) {
            if (error) *error = w->error();
            return false;
        }
        m_worker = std::move(w);
        return true;
    }

    void centerPointer()
    {
        if (m_slots.empty() || !m_worker) return;
        if (m_here || m_slots[0]->isMirror()) {
            m_needCenter = false;
            m_fence.center();
            Command c;
            c.type = Command::CenterSlot;
            send(std::move(c));
            return;
        }
        // Control is elsewhere and no display is mirrored: return to a screen visible on this computer
        QString name;
        for (auto *s : QGuiApplication::screens()) {
            if (s->name().contains("Pontella-")) continue;
            name = s->name();
            break;
        }
        if (name.isEmpty()) {
            for (const auto &m : fetchMonitors()) {
                if (m.name.contains("Pontella-")) continue;
                name = m.name;
                break;
            }
        }
        if (name.isEmpty()) {
            m_needCenter = true;
            if (!m_centerTimer.isActive()) m_centerTimer.start();
            return;
        }
        m_needCenter = false;
        Command c;
        c.type = Command::CenterOutput;
        c.name = name;
        send(std::move(c));
    }

    void restoreMovedMonitors()
    {
        const auto restore = m_restore;
        m_restore.clear();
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
    QList<QRectF> m_rects;
    QList<HyprMonitor> m_restore;
    PointerFence m_fence;
    QTimer m_centerTimer;
    QDBusUnixFileDescriptor m_inhibitFd;
    double m_scale = 1;
    bool m_arranged = false, m_here = false, m_needCenter = false, m_evalAvailable = false;
};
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
