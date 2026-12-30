// Clipboard on Hyprland through wlr-data-control, with wl-clipboard only as a last resort.
#include "clipboard.h"
#include "wlr-data-control.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMimeData>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <utility>
#include <wayland-client.h>

namespace {
const QString kMarker = QStringLiteral("application/x-pontella");
const QString kSecretMime = QStringLiteral("x-kde-passwordManagerHint");
const QString kTextUtf8 = QStringLiteral("text/plain;charset=utf-8");

QStringList wantedMimes(const QStringList &offered)
{
    QStringList wanted;
    const auto pick = [&](const QStringList &l) {
        for (const auto &q : l) {
            if (offered.contains(q)) {
                wanted << q;
                return true;
            }
        }
        return false;
    };
    if (!pick({"text/uri-list"}) && pick({kTextUtf8, "UTF8_STRING", "text/plain"})) pick({"text/html"});
    if (wanted.isEmpty()) pick({"image/png"});
    pick({kSecretMime});
    return wanted;
}

QStringList sourceFormats(const QMimeData *m)
{
    QStringList f;
    if (m) {
        f = m->formats();
        if (m->hasText() && !m->hasUrls()) f << kTextUtf8 << "UTF8_STRING";
    }
    if (!f.contains(kMarker)) f << kMarker;
    f.removeDuplicates();
    return f;
}

// Drain all requested MIME pipes at once so a source writing large parts in a
// different order cannot block on a full pipe. Total size is capped by MaxSize.
bool readAllFds(const QList<int> &fds, QList<QByteArray> *parts)
{
    parts->clear();
    parts->resize(fds.size());
    QList<bool> open;
    for (const int fd : fds) {
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
        open << true;
    }
    int remaining = fds.size();
    qint64 total = 0;
    char b[65536];
    while (remaining > 0) {
        QList<pollfd> pfds;
        QList<int> map;
        for (int i = 0; i < fds.size(); ++i) {
            if (!open[i]) continue;
            pfds << pollfd{fds[i], POLLIN, 0};
            map << i;
        }
        int pr;
        do { pr = poll(pfds.data(), pfds.size(), 5000); } while (pr < 0 && errno == EINTR);
        if (pr <= 0) return false;
        for (int k = 0; k < pfds.size(); ++k) {
            const int i = map[k];
            if (!open[i] || !pfds[k].revents) continue;
            if (pfds[k].revents & POLLNVAL) return false;
            if (!(pfds[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            const ssize_t n = ::read(fds[i], b, sizeof b);
            if (n > 0) {
                if (total + n > Clipboard::MaxSize) return false;
                total += n;
                (*parts)[i].append(b, int(n));
            } else if (n == 0) {
                open[i] = false;
                --remaining;
            } else if (errno == EINTR) {
                continue;
            } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                if (pfds[k].revents & (POLLHUP | POLLERR)) {
                    open[i] = false;
                    --remaining;
                }
            } else {
                return false;
            }
        }
    }
    return true;
}

void writeAllAndClose(int fd, QByteArray data)
{
    sigset_t blocked, old;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &blocked, &old);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    const char *p = data.constData();
    qsizetype left = data.size();
    while (left > 0) {
        const ssize_t n = ::write(fd, p, size_t(left));
        if (n > 0) {
            p += n;
            left -= n;
            continue;
        }
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            pollfd pf{fd, POLLOUT, 0};
            int pr;
            do { pr = poll(&pf, 1, 5000); } while (pr < 0 && errno == EINTR);
            if (pr == 1 && (pf.revents & (POLLOUT | POLLERR | POLLHUP))) continue;
        }
        break;
    }
    timespec zero{0, 0};
    while (sigtimedwait(&blocked, nullptr, &zero) >= 0) {}
    pthread_sigmask(SIG_SETMASK, &old, nullptr);
    ::close(fd);
}

std::shared_ptr<QMimeData> mimeFromParts(const QStringList &wanted, const QList<QByteArray> &parts)
{
    auto m = std::make_shared<QMimeData>();
    for (int i = 0; i < wanted.size() && i < parts.size(); ++i) {
        const QString &q = wanted[i];
        const QByteArray &d = parts[i];
        if (q.startsWith("text/plain") || q == "UTF8_STRING") m->setText(QString::fromUtf8(d));
        else m->setData(q, d);
    }
    return m;
}

class HyprClipboard;

struct HyprDataControlWorker {
    enum class Status { Ok, NoManager, Failed };
    enum class Role { Selection, Primary };

    struct Offer {
        zwlr_data_control_offer_v1 *offer = nullptr;
        QStringList mimes;
    };
    struct Source {
        HyprDataControlWorker *worker = nullptr;
        zwlr_data_control_source_v1 *source = nullptr;
        std::shared_ptr<QMimeData> data;
    };
    struct Command {
        enum Type { Set, Read } type = Set;
        std::shared_ptr<QMimeData> data;
        QPointer<HyprClipboard> self;
        std::function<void(const QMimeData *)> done;
        int seq = 0;
        int preferredRole = -1;
    };

    explicit HyprDataControlWorker(HyprClipboard *owner);
    ~HyprDataControlWorker();

    Status status() const { return m_status; }
    void enqueueSet(std::shared_ptr<QMimeData> data);
    void enqueueRead(QPointer<HyprClipboard> self, std::function<void(const QMimeData *)> done, int seq, int preferredRole);

    // Called from Wayland listener callbacks on the worker thread.
    void onGlobal(wl_registry *reg, uint32_t name, const char *iface, uint32_t version);
    void onOffer(zwlr_data_control_offer_v1 *id);
    void onSelection(bool primary, zwlr_data_control_offer_v1 *id);
    void onDeviceFinished();
    void onSourceSend(Source *s, const char *mime, int32_t fd);
    void onSourceCancelled(Source *s, zwlr_data_control_source_v1 *src);

private:
    void run();
    bool initialize();
    void eventLoop();
    bool flushOut();
    void wake();
    void drainWake();
    void processCommands();
    void cleanup();
    void reportChanged(bool primary);
    void destroyOffer(zwlr_data_control_offer_v1 *id);
    void applySet(std::shared_ptr<QMimeData> data);
    void startRead(QPointer<HyprClipboard> self, std::function<void(const QMimeData *)> done, int seq, int preferredRole);
    Offer *pickOffer(int preferredRole);

    HyprClipboard *m_owner = nullptr;
    std::thread m_thread;
    int m_wakeFd = -1;
    std::mutex m_cmdMutex;
    std::deque<Command> m_cmds;
    std::atomic<bool> m_stop{false};
    bool m_alive = true; // guarded by m_cmdMutex
    std::mutex m_initMutex;
    std::condition_variable m_initCv;
    bool m_initDone = false;
    Status m_status = Status::Failed;

    wl_display *m_display = nullptr;
    wl_registry *m_registry = nullptr;
    wl_seat *m_seat = nullptr;
    zwlr_data_control_manager_v1 *m_manager = nullptr;
    zwlr_data_control_device_v1 *m_device = nullptr;
    uint32_t m_managerVersion = 0;
    bool m_ready = false, m_displayOk = true;

    std::map<zwlr_data_control_offer_v1 *, std::unique_ptr<Offer>> m_offers;
    Offer *m_selectionOffer = nullptr;
    Offer *m_primaryOffer = nullptr;
    std::map<zwlr_data_control_source_v1 *, std::unique_ptr<Source>> m_sources;
};

class HyprClipboard : public ClipboardBackend
{
    Q_OBJECT
public:
    explicit HyprClipboard();
    ~HyprClipboard() override;
    bool ok() const { return m_ok; }
    HyprDataControlWorker::Status status() const { return m_status; }
    void set(std::unique_ptr<QMimeData> m) override;
    void read(std::function<void(const QMimeData *)> done) override;
    void noteExternalChange(bool primary);
    void completeRead(int seq, std::function<void(const QMimeData *)> done, const std::shared_ptr<QMimeData> &m);

private:
    std::unique_ptr<HyprDataControlWorker> m_worker;
    HyprDataControlWorker::Status m_status = HyprDataControlWorker::Status::Failed;
    int m_seq = 0;
    int m_preferredRole = -1;
    bool m_ok = false;
};

const zwlr_data_control_offer_v1_listener offerListener = {
    [](void *data, zwlr_data_control_offer_v1 *, const char *mime) {
        static_cast<HyprDataControlWorker::Offer *>(data)->mimes << QString::fromUtf8(mime);
    }
};

const zwlr_data_control_source_v1_listener sourceListener = {
    [](void *data, zwlr_data_control_source_v1 *, const char *mime, int32_t fd) {
        auto *s = static_cast<HyprDataControlWorker::Source *>(data);
        s->worker->onSourceSend(s, mime, fd);
    },
    [](void *data, zwlr_data_control_source_v1 *src) {
        auto *s = static_cast<HyprDataControlWorker::Source *>(data);
        s->worker->onSourceCancelled(s, src);
    }
};

const zwlr_data_control_device_v1_listener deviceListener = {
    [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *id) {
        static_cast<HyprDataControlWorker *>(data)->onOffer(id);
    },
    [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *id) {
        static_cast<HyprDataControlWorker *>(data)->onSelection(false, id);
    },
    [](void *data, zwlr_data_control_device_v1 *) {
        static_cast<HyprDataControlWorker *>(data)->onDeviceFinished();
    },
    [](void *data, zwlr_data_control_device_v1 *, zwlr_data_control_offer_v1 *id) {
        static_cast<HyprDataControlWorker *>(data)->onSelection(true, id);
    }
};

class WlClipboardBackend : public ClipboardBackend
{
    Q_OBJECT
public:
    WlClipboardBackend();
    ~WlClipboardBackend() override;
    void set(std::unique_ptr<QMimeData> m) override;
    void read(std::function<void(const QMimeData *)> done) override;

private:
    void pollChange(bool primary);
    void startWatch(QProcess &watch, bool primary);
    QProcess m_watch[2];
    bool m_watching[2] = {false, false};
    QElapsedTimer m_ownSet;
    int m_seq = 0;
    bool m_preferPrimary = false;
};
}

HyprDataControlWorker::HyprDataControlWorker(HyprClipboard *owner) : m_owner(owner)
{
    m_wakeFd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (m_wakeFd < 0) {
        m_status = Status::Failed;
        m_initDone = true;
        return;
    }
    m_thread = std::thread([this] { run(); });
    std::unique_lock lk(m_initMutex);
    m_initCv.wait(lk, [this] { return m_initDone; });
}

HyprDataControlWorker::~HyprDataControlWorker()
{
    m_stop.store(true);
    wake();
    if (m_thread.joinable()) m_thread.join();
    if (m_wakeFd >= 0) {
        ::close(m_wakeFd);
        m_wakeFd = -1;
    }
}

void HyprDataControlWorker::wake()
{
    if (m_wakeFd >= 0) {
        const uint64_t one = 1;
        const ssize_t r = ::write(m_wakeFd, &one, sizeof one);
        (void)r;
    }
}

void HyprDataControlWorker::drainWake()
{
    uint64_t v = 0;
    while (::read(m_wakeFd, &v, sizeof v) > 0) {}
}

void HyprDataControlWorker::enqueueSet(std::shared_ptr<QMimeData> data)
{
    {
        std::lock_guard lk(m_cmdMutex);
        if (!m_alive) return;
        Command c;
        c.type = Command::Set;
        c.data = std::move(data);
        m_cmds.push_back(std::move(c));
    }
    wake();
}

void HyprDataControlWorker::enqueueRead(QPointer<HyprClipboard> self, std::function<void(const QMimeData *)> done, int seq, int preferredRole)
{
    {
        std::lock_guard lk(m_cmdMutex);
        if (m_alive) {
            Command c;
            c.type = Command::Read;
            c.self = self;
            c.done = done;
            c.seq = seq;
            c.preferredRole = preferredRole;
            m_cmds.push_back(std::move(c));
            wake();
            return;
        }
    }
    QMetaObject::invokeMethod(qApp, [self = std::move(self), done = std::move(done), seq]() mutable {
        if (self) self->completeRead(seq, done, nullptr);
    }, Qt::QueuedConnection);
}

void HyprDataControlWorker::run()
{
    const bool ok = initialize();
    {
        std::lock_guard lk(m_initMutex);
        if (ok) m_status = Status::Ok;
        m_initDone = true;
    }
    m_initCv.notify_all();
    if (ok) {
        m_ready = true;
        eventLoop();
    }
    std::deque<Command> pending;
    {
        std::lock_guard lk(m_cmdMutex);
        m_alive = false;
        pending.swap(m_cmds);
    }
    cleanup();
    for (auto &c : pending) {
        if (c.type != Command::Read) continue;
        QMetaObject::invokeMethod(qApp, [self = std::move(c.self), done = std::move(c.done), seq = c.seq]() mutable {
            if (self) self->completeRead(seq, done, nullptr);
        }, Qt::QueuedConnection);
    }
}

void HyprDataControlWorker::onGlobal(wl_registry *reg, uint32_t name, const char *iface, uint32_t version)
{
    if (!std::strcmp(iface, wl_seat_interface.name)) {
        if (!m_seat) m_seat = static_cast<wl_seat *>(wl_registry_bind(reg, name, &wl_seat_interface, 1));
    } else if (!std::strcmp(iface, zwlr_data_control_manager_v1_interface.name)) {
        if (!m_manager) {
            m_managerVersion = std::min<uint32_t>(version, 2);
            m_manager = static_cast<zwlr_data_control_manager_v1 *>(wl_registry_bind(reg, name, &zwlr_data_control_manager_v1_interface, m_managerVersion));
        }
    }
}

bool HyprDataControlWorker::initialize()
{
    m_status = Status::Failed;
    m_display = wl_display_connect(nullptr);
    if (!m_display) return false;
    m_registry = wl_display_get_registry(m_display);
    if (!m_registry) return false;
    static const wl_registry_listener regListener = {
        [](void *data, wl_registry *reg, uint32_t name, const char *iface, uint32_t version) {
            static_cast<HyprDataControlWorker *>(data)->onGlobal(reg, name, iface, version);
        },
        [](void *, wl_registry *, uint32_t) {}
    };
    wl_registry_add_listener(m_registry, &regListener, this);
    if (wl_display_roundtrip(m_display) < 0) {
        m_displayOk = false;
        return false;
    }
    if (!m_manager) {
        m_status = Status::NoManager;
        return false;
    }
    if (!m_seat) return false;
    m_device = zwlr_data_control_manager_v1_get_data_device(m_manager, m_seat);
    if (!m_device) return false;
    zwlr_data_control_device_v1_add_listener(m_device, &deviceListener, this);
    if (wl_display_roundtrip(m_display) < 0) {
        m_displayOk = false;
        return false;
    }
    return true;
}

bool HyprDataControlWorker::flushOut()
{
    if (!m_display) return false;
    for (;;) {
        const int r = wl_display_flush(m_display);
        if (r >= 0) return true;
        if (errno == EINTR) continue;
        if (errno != EAGAIN) return false;
        pollfd p{wl_display_get_fd(m_display), POLLOUT, 0};
        const int pr = poll(&p, 1, 100);
        if (pr < 0 && errno != EINTR) return false;
        if (m_stop.load()) return true;
    }
}

void HyprDataControlWorker::eventLoop()
{
    while (!m_stop.load()) {
        if (wl_display_dispatch_pending(m_display) < 0) {
            m_displayOk = false;
            break;
        }
        processCommands();
        if (m_stop.load()) break;
        if (!flushOut()) {
            m_displayOk = false;
            break;
        }
        if (m_stop.load()) break;
        while (wl_display_prepare_read(m_display) != 0) {
            if (wl_display_dispatch_pending(m_display) < 0) {
                m_displayOk = false;
                return;
            }
            processCommands();
            if (!flushOut()) {
                m_displayOk = false;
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
            m_displayOk = false;
            break;
        }
        if (fds[0].revents & (POLLIN | POLLERR | POLLHUP)) {
            if (wl_display_read_events(m_display) < 0) {
                m_displayOk = false;
                break;
            }
        } else {
            wl_display_cancel_read(m_display);
        }
        if (fds[1].revents & POLLIN) drainWake();
    }
}

void HyprDataControlWorker::processCommands()
{
    std::deque<Command> cmds;
    {
        std::lock_guard lk(m_cmdMutex);
        cmds.swap(m_cmds);
    }
    for (auto &c : cmds) {
        if (c.type == Command::Set) applySet(std::move(c.data));
        else startRead(std::move(c.self), std::move(c.done), c.seq, c.preferredRole);
    }
}

void HyprDataControlWorker::reportChanged(bool primary)
{
    if (!m_owner) return;
    QMetaObject::invokeMethod(m_owner, [owner = m_owner, primary] {
        owner->noteExternalChange(primary);
    }, Qt::QueuedConnection);
}

void HyprDataControlWorker::onOffer(zwlr_data_control_offer_v1 *id)
{
    if (!id) return;
    auto o = std::make_unique<Offer>();
    o->offer = id;
    auto *raw = o.get();
    m_offers.emplace(id, std::move(o));
    zwlr_data_control_offer_v1_add_listener(id, &offerListener, raw);
}

void HyprDataControlWorker::destroyOffer(zwlr_data_control_offer_v1 *id)
{
    if (!id) return;
    if (m_selectionOffer && m_selectionOffer->offer == id) m_selectionOffer = nullptr;
    if (m_primaryOffer && m_primaryOffer->offer == id) m_primaryOffer = nullptr;
    auto it = m_offers.find(id);
    if (it == m_offers.end()) return;
    zwlr_data_control_offer_v1_destroy(id);
    m_offers.erase(it);
}

void HyprDataControlWorker::onSelection(bool primary, zwlr_data_control_offer_v1 *id)
{
    if (primary && m_managerVersion < 2) {
        if (id) destroyOffer(id);
        return;
    }
    Offer *&current = primary ? m_primaryOffer : m_selectionOffer;
    if (id && current && current->offer == id) return;
    const bool hadExternal = current && !current->mimes.contains(kMarker);
    if (current) {
        auto *old = current->offer;
        current = nullptr;
        destroyOffer(old);
    }
    if (!id) {
        if (m_ready && hadExternal) reportChanged(primary);
        return;
    }
    auto it = m_offers.find(id);
    if (it == m_offers.end()) return;
    current = it->second.get();
    if (m_ready && !current->mimes.contains(kMarker)) reportChanged(primary);
}

void HyprDataControlWorker::onDeviceFinished()
{
    if (!m_device) return;
    zwlr_data_control_device_v1_destroy(m_device);
    m_device = nullptr;
    m_stop.store(true);
}

void HyprDataControlWorker::applySet(std::shared_ptr<QMimeData> data)
{
    if (!m_device) return;
    // Drop offers that are about to be replaced so a read queued before the compositor
    // echoes our own selection cannot fetch the old clipboard content.
    const auto drop = [&](Offer *&current) {
        if (!current) return;
        auto *old = current->offer;
        current = nullptr;
        destroyOffer(old);
    };
    drop(m_selectionOffer);
    drop(m_primaryOffer);
    if (!data) {
        zwlr_data_control_device_v1_set_selection(m_device, nullptr);
        if (m_managerVersion >= 2) zwlr_data_control_device_v1_set_primary_selection(m_device, nullptr);
        return;
    }
    const QStringList formats = sourceFormats(data.get());
    const auto makeSource = [&](bool primary) {
        auto *src = zwlr_data_control_manager_v1_create_data_source(m_manager);
        if (!src) return;
        auto own = std::make_unique<Source>();
        own->worker = this;
        own->source = src;
        own->data = data;
        auto *raw = own.get();
        m_sources.emplace(src, std::move(own));
        zwlr_data_control_source_v1_add_listener(src, &sourceListener, raw);
        for (const QString &f : formats) {
            const QByteArray bytes = f.toUtf8();
            zwlr_data_control_source_v1_offer(src, bytes.constData());
        }
        if (primary) zwlr_data_control_device_v1_set_primary_selection(m_device, src);
        else zwlr_data_control_device_v1_set_selection(m_device, src);
    };
    makeSource(false);
    if (m_managerVersion >= 2) makeSource(true);
}

void HyprDataControlWorker::onSourceSend(Source *s, const char *mime, int32_t fd)
{
    if (fd < 0) return;
    QByteArray d;
    const QString q = QString::fromUtf8(mime);
    if (q == kMarker) {
        d = "1";
    } else if (s && s->data) {
        if (q.startsWith("text/plain") || q == "UTF8_STRING") d = s->data->text().toUtf8();
        else d = s->data->data(q);
    }
    std::thread([fd, d = std::move(d)] { writeAllAndClose(fd, d); }).detach();
}

void HyprDataControlWorker::onSourceCancelled(Source *s, zwlr_data_control_source_v1 *src)
{
    auto it = m_sources.find(src);
    if (it == m_sources.end() || it->second.get() != s) return;
    zwlr_data_control_source_v1_destroy(src);
    m_sources.erase(it);
}

HyprDataControlWorker::Offer *HyprDataControlWorker::pickOffer(int preferredRole)
{
    const auto usable = [](Offer *o) { return o && !o->mimes.contains(kMarker) ? o : nullptr; };
    if (preferredRole == int(Role::Selection)) {
        if (auto *o = usable(m_selectionOffer)) return o;
    } else if (preferredRole == int(Role::Primary)) {
        if (auto *o = usable(m_primaryOffer)) return o;
    }
    if (auto *o = usable(m_selectionOffer)) return o;
    return usable(m_primaryOffer);
}

void HyprDataControlWorker::startRead(QPointer<HyprClipboard> self, std::function<void(const QMimeData *)> done, int seq, int preferredRole)
{
    const auto deliver = [self, done, seq](std::shared_ptr<QMimeData> m) {
        QMetaObject::invokeMethod(qApp, [self, done, seq, m = std::move(m)]() mutable {
            if (self) self->completeRead(seq, done, m);
        }, Qt::QueuedConnection);
    };
    Offer *o = pickOffer(preferredRole);
    if (!o) {
        deliver(nullptr);
        return;
    }
    const QStringList wanted = wantedMimes(o->mimes);
    if (wanted.isEmpty()) {
        deliver(nullptr);
        return;
    }
    QList<int> rfds, wfds;
    for (int i = 0; i < wanted.size(); ++i) {
        int fds[2];
        if (::pipe2(fds, O_CLOEXEC) != 0) {
            for (const int fd : rfds) ::close(fd);
            for (const int fd : wfds) ::close(fd);
            deliver(nullptr);
            return;
        }
        rfds << fds[0];
        wfds << fds[1];
    }
    for (int i = 0; i < wanted.size(); ++i) {
        const QByteArray mime = wanted[i].toUtf8();
        zwlr_data_control_offer_v1_receive(o->offer, mime.constData(), wfds[i]);
    }
    const bool flushed = flushOut();
    for (const int fd : wfds) ::close(fd);
    if (!flushed) {
        for (const int fd : rfds) ::close(fd);
        deliver(nullptr);
        return;
    }
    QThreadPool::globalInstance()->start([self, done = std::move(done), seq, wanted, rfds]() mutable {
        QList<QByteArray> parts;
        const bool ok = readAllFds(rfds, &parts);
        for (const int fd : rfds) ::close(fd);
        std::shared_ptr<QMimeData> m = ok ? mimeFromParts(wanted, parts) : nullptr;
        QMetaObject::invokeMethod(qApp, [self, done = std::move(done), seq, m = std::move(m)]() mutable {
            if (self) self->completeRead(seq, done, m);
        }, Qt::QueuedConnection);
    });
}

void HyprDataControlWorker::cleanup()
{
    for (auto &kv : m_sources) {
        if (kv.second->source) zwlr_data_control_source_v1_destroy(kv.second->source);
    }
    m_sources.clear();
    for (auto &kv : m_offers) {
        if (kv.second->offer) zwlr_data_control_offer_v1_destroy(kv.second->offer);
    }
    m_offers.clear();
    m_selectionOffer = m_primaryOffer = nullptr;
    if (m_device) {
        zwlr_data_control_device_v1_destroy(m_device);
        m_device = nullptr;
    }
    if (m_manager) {
        zwlr_data_control_manager_v1_destroy(m_manager);
        m_manager = nullptr;
    }
    if (m_seat) {
        wl_seat_destroy(m_seat);
        m_seat = nullptr;
    }
    if (m_registry) {
        wl_registry_destroy(m_registry);
        m_registry = nullptr;
    }
    if (m_display) {
        if (m_displayOk) wl_display_flush(m_display);
        wl_display_disconnect(m_display);
        m_display = nullptr;
    }
}

HyprClipboard::HyprClipboard()
{
    m_worker = std::make_unique<HyprDataControlWorker>(this);
    m_status = m_worker->status();
    if (m_status == HyprDataControlWorker::Status::Ok) m_ok = true;
    else m_worker.reset();
}

HyprClipboard::~HyprClipboard()
{
    m_worker.reset();
}

void HyprClipboard::set(std::unique_ptr<QMimeData> m)
{
    if (!m_worker) return;
    m_worker->enqueueSet(std::shared_ptr<QMimeData>(std::move(m)));
}

void HyprClipboard::read(std::function<void(const QMimeData *)> done)
{
    if (!m_worker) {
        done(nullptr);
        return;
    }
    const int seq = ++m_seq;
    const int preferred = std::exchange(m_preferredRole, -1);
    m_worker->enqueueRead(QPointer<HyprClipboard>(this), std::move(done), seq, preferred);
}

void HyprClipboard::noteExternalChange(bool primary)
{
    m_preferredRole = primary ? int(HyprDataControlWorker::Role::Primary) : int(HyprDataControlWorker::Role::Selection);
    Q_EMIT changed();
}

void HyprClipboard::completeRead(int seq, std::function<void(const QMimeData *)> done, const std::shared_ptr<QMimeData> &m)
{
    if (seq != m_seq) return;
    done(m.get());
}

WlClipboardBackend::WlClipboardBackend()
{
    for (int i = 0; i < 2; ++i) {
        auto &w = m_watch[i];
        const bool primary = i == 1;
        w.setProcessChannelMode(QProcess::MergedChannels);
        connect(&w, &QProcess::readyReadStandardOutput, this, [this, &w, primary] {
            w.readAllStandardOutput();
            pollChange(primary);
        });
        connect(&w, &QProcess::finished, this, [this, &w, primary](int, QProcess::ExitStatus) {
            const int i = primary ? 1 : 0;
            m_watching[i] = false;
            QTimer::singleShot(1000, this, [this, &w, primary] { if (!m_watching[primary ? 1 : 0]) startWatch(w, primary); });
        });
        connect(&w, &QProcess::errorOccurred, this, [this, primary](QProcess::ProcessError e) {
            if (e == QProcess::FailedToStart) m_watching[primary ? 1 : 0] = false;
        });
        startWatch(w, primary);
    }
}

WlClipboardBackend::~WlClipboardBackend()
{
    for (auto &w : m_watch) {
        w.disconnect(this);
        if (w.state() != QProcess::NotRunning) {
            w.terminate();
            if (!w.waitForFinished(500)) w.kill();
        }
    }
}

void WlClipboardBackend::startWatch(QProcess &watch, bool primary)
{
    if (watch.state() != QProcess::NotRunning) return;
    QStringList args;
    if (primary) args << "--primary";
    args << "--watch" << "/bin/sh" << "-c" << "cat >/dev/null; printf x";
    watch.start("wl-paste", args);
    m_watching[primary ? 1 : 0] = true;
}

void WlClipboardBackend::pollChange(bool primary)
{
    // Our own wl-copy updates are applied locally as well; avoid reading them back.
    if (m_ownSet.isValid() && m_ownSet.elapsed() < 600) return;
    m_preferPrimary = primary;
    Q_EMIT changed();
}

void WlClipboardBackend::set(std::unique_ptr<QMimeData> m)
{
    m_ownSet.start();
    const auto launch = [this](const QStringList &args, const QByteArray &data) {
        auto *proc = new QProcess(this);
        QObject::connect(proc, &QProcess::started, proc, [proc, data] {
            if (!data.isNull()) proc->write(data);
            proc->closeWriteChannel();
        });
        QObject::connect(proc, &QProcess::finished, proc, [proc](int, QProcess::ExitStatus) { proc->deleteLater(); });
        QObject::connect(proc, &QProcess::errorOccurred, proc, [proc](QProcess::ProcessError) { proc->deleteLater(); });
        proc->start("wl-copy", args);
    };
    const auto clear = [&] {
        launch({"--clear"}, {});
        launch({"--primary", "--clear"}, {});
    };
    if (!m) {
        clear();
        return;
    }
    QString mime;
    QByteArray data;
    if (m->hasUrls()) {
        mime = "text/uri-list";
        data = m->data("text/uri-list");
    } else if (m->hasText()) {
        mime = kTextUtf8;
        data = m->text().toUtf8();
    } else if (m->hasHtml()) {
        mime = "text/html";
        data = m->html().toUtf8();
    } else if (m->hasFormat("image/png")) {
        mime = "image/png";
        data = m->data("image/png");
    } else {
        for (const QString &f : m->formats()) {
            if (f == kMarker || f == kSecretMime || f.startsWith("application/x-qt-windows-mime")) continue;
            mime = f;
            data = m->data(f);
            break;
        }
    }
    if (mime.isEmpty()) {
        clear();
        return;
    }
    const bool sensitive = m->data(kSecretMime) == "secret";
    const auto copy = [&](const QStringList &extra) {
        QStringList args = extra;
        args << "--type" << mime;
        if (sensitive) args << "--sensitive";
        launch(args, data);
    };
    copy({});
    copy({"--primary"});
}
void WlClipboardBackend::read(std::function<void(const QMimeData *)> done)
{
    const int seq = ++m_seq;
    const auto self = QPointer<WlClipboardBackend>(this);
    const bool preferPrimary = std::exchange(m_preferPrimary, false);
    QThreadPool::globalInstance()->start([self, seq, done, preferPrimary] {
        const auto runPaste = [](const QStringList &args, QByteArray *out) {
            QProcess p;
            p.start("wl-paste", args);
            if (!p.waitForStarted(2000)) return false;
            out->clear();
            QElapsedTimer deadline;
            deadline.start();
            while (p.state() != QProcess::NotRunning && deadline.elapsed() < 5000) {
                p.waitForReadyRead(50);
                out->append(p.readAllStandardOutput());
                if (out->size() > Clipboard::MaxSize) {
                    p.kill();
                    p.waitForFinished(500);
                    return false;
                }
            }
            if (p.state() != QProcess::NotRunning) {
                p.kill();
                p.waitForFinished(500);
                return false;
            }
            out->append(p.readAllStandardOutput());
            if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) return false;
            return out->size() <= Clipboard::MaxSize;
        };
        const auto listTypes = [&](bool primary, QStringList *offered) {
            QByteArray typesOut;
            QStringList args;
            if (primary) args << "--primary";
            args << "--list-types";
            if (!runPaste(args, &typesOut)) return false;
            for (const QByteArray &line : typesOut.split('\n')) {
                const QString t = QString::fromUtf8(line).trimmed();
                if (!t.isEmpty()) *offered << t;
            }
            return !offered->isEmpty();
        };
        auto m = std::make_shared<QMimeData>();
        QStringList offered;
        bool primary = preferPrimary;
        if (primary) {
            if (!listTypes(true, &offered)) { primary = false; listTypes(false, &offered); }
        } else if (!listTypes(false, &offered)) {
            primary = true;
            listTypes(true, &offered);
        }
        if (offered.contains(kMarker) || offered.isEmpty()) {
            m.reset();
        } else {
            const QStringList wanted = wantedMimes(offered);
            if (wanted.isEmpty()) m.reset();
            qint64 total = 0;
            for (const QString &q : wanted) {
                QByteArray d;
                QStringList args;
                if (primary) args << "--primary";
                args << "--no-newline" << "--type" << q;
                if (!runPaste(args, &d) || total + d.size() > Clipboard::MaxSize) {
                    m.reset();
                    break;
                }
                total += d.size();
                if (q.startsWith("text/plain") || q == "UTF8_STRING") m->setText(QString::fromUtf8(d));
                else m->setData(q, d);
            }
        }
        QMetaObject::invokeMethod(qApp, [self, done, seq, m] {
            if (self && self->m_seq == seq) done(m.get());
        }, Qt::QueuedConnection);
    });
}

std::unique_ptr<ClipboardBackend> createHyprClipboard()
{
    auto dc = std::make_unique<HyprClipboard>();
    if (dc->ok()) return dc;
    const auto st = dc->status();
    dc.reset();
    if (st == HyprDataControlWorker::Status::NoManager) {
        if (QStandardPaths::findExecutable("wl-copy").isEmpty() || QStandardPaths::findExecutable("wl-paste").isEmpty()) {
            qWarning("clipboard: wlr-data-control is unavailable and wl-clipboard is not installed");
            return nullptr;
        }
        return std::make_unique<WlClipboardBackend>();
    }
    qWarning("clipboard: Hyprland data control could not start");
    return nullptr;
}

#include "clipboard_hyprland.moc"
