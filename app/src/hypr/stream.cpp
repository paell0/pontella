#include "backend.h"
#include "devices.h"
#include "ext-image-capture-source.h"
#include "ext-image-copy-capture.h"
#include <QImage>
#include <QSet>
#include <atomic>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <thread>
#include <unistd.h>

namespace Hypr {
namespace {
// A separate connection lets the compositor wait for damage without blocking Qt.
// Closing the session on pause also discards any outstanding frame request.
struct Recording : Connection {
    wl_shm *shm = nullptr;
    QList<wl_output *> outputs;
    wl_output *selected = nullptr;
    ext_output_image_capture_source_manager_v1 *sources = nullptr;
    ext_image_copy_capture_manager_v1 *manager = nullptr;
    ext_image_copy_capture_session_v1 *session = nullptr;
    ext_image_copy_capture_frame_v1 *frame = nullptr;
    wl_buffer *buffer = nullptr;
    void *pixels = MAP_FAILED;
    size_t bytes = 0;
    QString name;
    QSize size;
    QSet<uint32_t> formats;
    uint32_t format = 0, transform = 0;
    bool stopped = false, ready = false, configured = false;

    ~Recording()
    {
        if (frame) ext_image_copy_capture_frame_v1_destroy(frame);
        if (buffer) wl_buffer_destroy(buffer);
        if (pixels != MAP_FAILED) munmap(pixels, bytes);
        if (session) ext_image_copy_capture_session_v1_destroy(session);
        if (manager) ext_image_copy_capture_manager_v1_destroy(manager);
        if (sources) ext_output_image_capture_source_manager_v1_destroy(sources);
        for (auto *o : outputs) wl_output_release(o);
        if (shm) wl_shm_destroy(shm);
    }

    void discover(uint32_t id, const char *type, uint32_t v)
    {
        bind(shm, id, type, wl_shm_interface, v);
        bind(manager, id, type, ext_image_copy_capture_manager_v1_interface, v);
        bind(sources, id, type, ext_output_image_capture_source_manager_v1_interface, v);
        wl_output *output = nullptr;
        bind(output, id, type, wl_output_interface, v, 4);
        if (!output) return;
        outputs << output;
        static const wl_output_listener listener = {
            [](void *, auto *, int, int, int, int, int, const char *, const char *, int) {},
            [](void *, auto *, uint32_t, int, int, int) {}, [](void *, auto *) {}, [](void *, auto *, int) {},
            [](void *p, wl_output *o, const char *s) {
                auto &r = *static_cast<Recording *>(p);
                if (r.name == QString::fromUtf8(s)) r.selected = o;
            }, [](void *, auto *, const char *) {}
        };
        wl_output_add_listener(output, &listener, this);
    }

    bool begin(const QString &output)
    {
        if (!registry) return false;
        name = output;
        static const wl_registry_listener globals = {
            [](void *p, auto *, uint32_t id, const char *type, uint32_t v) {
                static_cast<Recording *>(p)->discover(id, type, v);
            }, [](void *, auto *, uint32_t) {}
        };
        wl_registry_add_listener(registry, &globals, this);
        if (wl_display_roundtrip(display) < 0 || wl_display_roundtrip(display) < 0 ||
            !selected || !shm || !sources || !manager) return false;
        auto *source = ext_output_image_capture_source_manager_v1_create_source(sources, selected);
        session = ext_image_copy_capture_manager_v1_create_session(manager, source,
            EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS);
        ext_image_capture_source_v1_destroy(source);
        static const ext_image_copy_capture_session_v1_listener constraints = {
            [](void *p, auto *, uint32_t w, uint32_t h) { static_cast<Recording *>(p)->size = QSize(int(w), int(h)); },
            [](void *p, auto *, uint32_t f) { static_cast<Recording *>(p)->formats.insert(f); },
            [](void *, auto *, wl_array *) {}, [](void *, auto *, uint32_t, wl_array *) {},
            [](void *p, auto *) { static_cast<Recording *>(p)->configured = true; },
            [](void *p, auto *) { static_cast<Recording *>(p)->stopped = true; }
        };
        ext_image_copy_capture_session_v1_add_listener(session, &constraints, this);
        if (wl_display_roundtrip(display) < 0 || !configured || stopped || size.width() < 2 ||
            size.height() < 2 || size.width() > 8192 || size.height() > 8192) return false;
        configured = false;
        for (uint32_t f : {WL_SHM_FORMAT_XRGB8888, WL_SHM_FORMAT_ARGB8888,
                           WL_SHM_FORMAT_XBGR8888, WL_SHM_FORMAT_ABGR8888}) {
            if (!formats.contains(f)) continue;
            format = f;
            return allocate();
        }
        return false;
    }

    bool allocate()
    {
        bytes = size_t(size.width()) * size.height() * 4;
        const int fd = memfd_create("pontella-display", MFD_CLOEXEC);
        if (fd < 0) return false;
        if (!ftruncate(fd, bytes)) pixels = mmap(nullptr, bytes, PROT_READ, MAP_SHARED, fd, 0);
        if (pixels != MAP_FAILED) {
            auto *pool = wl_shm_create_pool(shm, fd, int(bytes));
            buffer = wl_shm_pool_create_buffer(pool, 0, size.width(), size.height(), size.width() * 4, format);
            wl_shm_pool_destroy(pool);
        }
        ::close(fd);
        return buffer;
    }

    void request()
    {
        if (frame) ext_image_copy_capture_frame_v1_destroy(frame);
        frame = ext_image_copy_capture_session_v1_create_frame(session);
        static const ext_image_copy_capture_frame_v1_listener events = {
            [](void *p, auto *, uint32_t t) { static_cast<Recording *>(p)->transform = t; },
            [](void *, auto *, int, int, int, int) {}, [](void *, auto *, uint32_t, uint32_t, uint32_t) {},
            [](void *p, auto *) { static_cast<Recording *>(p)->ready = true; },
            [](void *p, auto *, uint32_t) { static_cast<Recording *>(p)->stopped = true; }
        };
        ext_image_copy_capture_frame_v1_add_listener(frame, &events, this);
        ext_image_copy_capture_frame_v1_attach_buffer(frame, buffer);
        if (!ready) ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, size.width(), size.height());
        ready = false;
        ext_image_copy_capture_frame_v1_capture(frame);
    }

    QImage image() const
    {
        QImage result(static_cast<const uchar *>(pixels), size.width(), size.height(), QImage::Format_RGB32);
        if (format == WL_SHM_FORMAT_XBGR8888 || format == WL_SHM_FORMAT_ABGR8888) result = result.rgbSwapped();
        if (transform >= 4) result = result.transformed(QTransform().scale(-1, 1));
        if (transform % 4) result = result.transformed(QTransform().rotate(-90 * int(transform % 4)));
        return result;
    }
};
}

struct Stream::Worker {
    Stream *owner;
    const QString name;
    const int wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    std::atomic<bool> stop{false}, active{false}, paused{false};
    std::atomic<unsigned> generation{0};
    std::thread thread;

    Worker(Stream *stream, QString output) : owner(stream), name(std::move(output)), thread([this] { run(); }) {}
    void notify()
    {
        ++generation;
        if (wake >= 0) eventfd_write(wake, 1);
    }
    ~Worker()
    {
        stop = true;
        notify();
        thread.join();
        if (wake >= 0) ::close(wake);
    }

    void run()
    {
        if (wake < 0) return;
        while (!stop) {
            pollfd fds[] = {{wake, POLLIN, 0}, {-1, POLLIN, 0}};
            if (poll(fds, 1, -1) < 0 && errno != EINTR) return;
            eventfd_t count;
            if (eventfd_read(wake, &count) || stop || !active || paused) continue;
            const auto epoch = generation.load();
            if (!capture(fds, epoch) && !stop && generation == epoch)
                QMetaObject::invokeMethod(owner, [this, epoch] {
                    if (generation == epoch) Q_EMIT owner->failed();
                }, Qt::QueuedConnection);
        }
    }

    bool capture(pollfd *fds, unsigned epoch)
    {
        Recording r;
        if (!r.begin(name)) return false;
        fds[1].fd = wl_display_get_fd(r.display);
        std::unique_ptr<Encoder> encoder;
        r.request();
        while (generation == epoch && !stop) {
            if (wl_display_flush(r.display) < 0) return false;
            const int n = poll(fds, 2, encoder ? -1 : 5000);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            if (fds[0].revents) break;
            if (wl_display_dispatch(r.display) < 0 || r.stopped) return false;
            if (r.configured) { notify(); break; }
            if (!r.ready) continue;
            const QImage image = r.image();
            const bool first = !encoder;
            if (first) encoder = std::make_unique<Encoder>(image.width() & ~1, image.height() & ~1, Encoder::Screen{});
            if (!encoder->valid()) return false;
            for (const auto &packet : encoder->encodeBgrx(image.constBits(), image.bytesPerLine(), first))
                QMetaObject::invokeMethod(owner, [this, epoch, packet] {
                    if (generation == epoch) Q_EMIT owner->encoded(packet.keyframe, packet.data);
                }, Qt::QueuedConnection);
            r.request();
        }
        return true;
    }
};

Stream::Stream(QString output) : worker(std::make_unique<Worker>(this, std::move(output))) {}
Stream::~Stream() = default;
void Stream::play(bool on) { worker->active = on; worker->notify(); }
void Stream::pause(bool paused) { if (worker->paused.exchange(paused) != paused) worker->notify(); }
}
