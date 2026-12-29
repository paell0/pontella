#include "video_linux.h"
#include <QTimer>
#include <algorithm>
#include <cstring>
#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
#include <spa/param/video/format-utils.h>
#include <utility>
#include <linux/dma-buf.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

struct PwVideo::Listener { spa_hook h{}; };

PwVideo::PwVideo(quint32 node, QSize size, bool existing, QObject *parent, Memory memory) : QObject(parent), m_size(size), m_listener(new Listener)
{
    pw_init(nullptr, nullptr);
    m_loop = pw_thread_loop_new("pontella-video", nullptr);
    m_ctx = pw_context_new(pw_thread_loop_get_loop(m_loop), nullptr, 0);
    m_core = m_ctx ? pw_context_connect(m_ctx, nullptr, 0) : nullptr;
    if (!m_core) { qWarning("video: cannot connect to PipeWire"); return; }
    static const pw_stream_events ev = [] {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.process = [](void *y) { static_cast<PwVideo *>(y)->onProcess(); };
        e.param_changed = [](void *y, uint32_t id, const spa_pod *p) { static_cast<PwVideo *>(y)->onFormat(id, p); };
        e.state_changed = [](void *y, pw_stream_state, pw_stream_state s, const char *t) {
            if (s != PW_STREAM_STATE_ERROR) return;
            auto *v = static_cast<PwVideo *>(y);
            QMetaObject::invokeMethod(v, [v, q = QString::fromUtf8(t)] { Q_EMIT v->failed(q); }, Qt::QueuedConnection);
        };
        return e;
    }();
    auto *s = pw_stream_new(m_core, "pontella-pantalla", pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE, "Screen", nullptr));
    pw_stream_add_listener(s, &m_listener->h, &ev, this);
    // The size and frame rate requested here are what the display will get
    uint8_t m[1024];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(m, sizeof m);
    spa_rectangle t = SPA_RECTANGLE(uint32_t(size.width()), uint32_t(size.height()));
    spa_rectangle t0 = SPA_RECTANGLE(16, 16), t1 = SPA_RECTANGLE(16384, 16384);
    spa_fraction zero = SPA_FRACTION(0, 1), maxFps = SPA_FRACTION(120, 1), one = SPA_FRACTION(1, 1), thousand = SPA_FRACTION(1000, 1);
    spa_pod_frame fr;
    spa_pod_builder_push_object(&b, &fr, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
    spa_pod_builder_add(&b,
        SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw),
        SPA_FORMAT_VIDEO_format, SPA_POD_CHOICE_ENUM_Id(3, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA),
        SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&zero), 0);
    if (memory == Memory::LinearDmaBuf) {
        spa_pod_builder_prop(&b, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY);
        spa_pod_builder_long(&b, 0); // DRM_FORMAT_MOD_LINEAR
    }
    if (existing) spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&t, &t0, &t1), SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&maxFps, &one, &thousand), 0);
    else spa_pod_builder_add(&b, SPA_FORMAT_VIDEO_size, SPA_POD_Rectangle(&t), SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_Fraction(&maxFps), 0);
    const spa_pod *p[] = {static_cast<spa_pod *>(spa_pod_builder_pop(&b, &fr))};
    if (pw_stream_connect(s, PW_DIRECTION_INPUT, node, pw_stream_flags(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS), p, 1) < 0) { pw_stream_destroy(s); return; }
    m_stream = s;
    m_worker = std::thread([this] { run(); });
    pw_thread_loop_start(m_loop);
    if (!existing) return;
    // GNOME doesn't deliver a frame for a static monitor until something moves. Stopping and resuming forces a full redraw
    auto *r = new QTimer(this);
    connect(r, &QTimer::timeout, this, [this, r, n = 0]() mutable {
        { const std::lock_guard g(m_mu); if (!m_lastFrame.empty() || ++n > 20) { r->stop(); return; } }
        const auto toggle = [this](bool on) { pw_thread_loop_lock(m_loop); pw_stream_set_active(m_stream, on); pw_thread_loop_unlock(m_loop); };
        toggle(false);
        QTimer::singleShot(60, this, [toggle] { toggle(true); });
    });
    r->start(400);
}

PwVideo::~PwVideo()
{
    if (m_loop) pw_thread_loop_stop(m_loop);
    { const std::lock_guard g(m_mu); m_stop = true; }
    m_ready.notify_all();
    if (m_worker.joinable()) m_worker.join();
    if (m_stream) pw_stream_destroy(m_stream);
    if (m_core) pw_core_disconnect(m_core);
    if (m_ctx) pw_context_destroy(m_ctx);
    if (m_loop) pw_thread_loop_destroy(m_loop);
}

void PwVideo::setActive(bool on)
{
    { const std::lock_guard g(m_mu); m_active = on; m_paused = false; m_keyframe = on; }
    m_ready.notify_all();
}
void PwVideo::setPaused(bool on)
{
    { const std::lock_guard g(m_mu); m_paused = on; }
    m_ready.notify_all();
}

void PwVideo::onFormat(quint32 id, const spa_pod *f)
{
    if (id != SPA_PARAM_Format) return;
    if (!f) { if (std::exchange(m_started, false)) QMetaObject::invokeMethod(this, [this] { Q_EMIT disconnected(); }, Qt::QueuedConnection); return; }
    m_started = true;
    spa_video_info_raw v{};
    if (spa_format_video_raw_parse(f, &v) >= 0 && v.size.width && v.size.height) { const std::lock_guard g(m_mu); m_size = QSize(int(v.size.width), int(v.size.height)); }
    uint8_t m[512];
    spa_pod_builder b = SPA_POD_BUILDER_INIT(m, sizeof m);
    const auto cursor = [](int l) { return int(sizeof(spa_meta_cursor) + sizeof(spa_meta_bitmap)) + l * l * 4; };
    const bool dma = spa_pod_find_prop(f, nullptr, SPA_FORMAT_VIDEO_modifier);
    const int types = dma ? 1 << SPA_DATA_DmaBuf : (1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr);
    const spa_pod *p[] = {static_cast<spa_pod *>(spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers,
        SPA_PARAM_BUFFERS_buffers, SPA_POD_CHOICE_RANGE_Int(4, 2, 8), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(types))),
        static_cast<spa_pod *>(spa_pod_builder_add_object(&b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Cursor),
            SPA_PARAM_META_size, SPA_POD_CHOICE_RANGE_Int(cursor(384), cursor(1), cursor(512))))};
    pw_stream_update_params(m_stream, p, 2);
}

void PwVideo::onProcess()
{
    bool updated = false;
    pw_buffer *frame = nullptr;
    while (auto *b = pw_stream_dequeue_buffer(m_stream)) {
        const auto *m = static_cast<spa_meta *>(spa_buffer_find_meta(b->buffer, SPA_META_Cursor));
        if (m && m->data && m->size >= sizeof(spa_meta_cursor)) updated |= readCursor(m);
        // Cursor-only buffers come without an image
        const auto &d = b->buffer->datas[0];
        if ((d.data || d.type == SPA_DATA_DmaBuf) && d.chunk->size && !(d.chunk->flags & SPA_CHUNK_FLAG_CORRUPTED)) std::swap(b, frame);
        if (b) pw_stream_queue_buffer(m_stream, b);
    }
    if (frame) {
        const auto &d = frame->buffer->datas[0];
        const size_t w = size_t(m_size.width()) * 4, h = size_t(m_size.height());
        const size_t stride = d.chunk->stride > 0 ? size_t(d.chunk->stride) : w;
        const size_t bytes = d.chunk->offset + stride * (h - 1) + w;
        const bool dma = d.type == SPA_DATA_DmaBuf;
        // DMA-BUF producers need not set maxsize. Only linear, single-plane BGRx is negotiated.
        void *data = d.data;
        dma_buf_sync sync{DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ};
        if (dma) {
            data = mmap(nullptr, bytes, PROT_READ, MAP_SHARED, int(d.fd), 0);
            if (data == MAP_FAILED || ioctl(int(d.fd), DMA_BUF_IOCTL_SYNC, &sync) < 0) {
                if (data != MAP_FAILED) munmap(data, bytes);
                pw_stream_queue_buffer(m_stream, frame);
                QMetaObject::invokeMethod(this, [this] { Q_EMIT failed(tr("Cannot read the screen buffer.")); }, Qt::QueuedConnection);
                return;
            }
        }
        if (stride >= w && (dma || bytes <= d.maxsize)) {
            const auto *s = static_cast<const uint8_t *>(data) + d.chunk->offset;
            const std::lock_guard g(m_mu);
            m_lastFrame.resize(w * h);
            m_lastSize = m_size;
            for (size_t i = 0; i < h; ++i) memcpy(m_lastFrame.data() + i * w, s + i * stride, w);
            updated = true;
        }
        if (dma) {
            sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
            ioctl(int(d.fd), DMA_BUF_IOCTL_SYNC, &sync);
            munmap(data, bytes);
        }
        pw_stream_queue_buffer(m_stream, frame);
    }
    if (!updated) return;
    { const std::lock_guard g(m_mu); m_dirty = true; }
    m_ready.notify_all();
}

// Returns whether anything changed
bool PwVideo::readCursor(const spa_meta *m)
{
    const auto *c = static_cast<const spa_meta_cursor *>(m->data);
    const std::lock_guard g(m_mu);
    auto &p = m_cursor;
    if (!spa_meta_cursor_is_valid(c)) return std::exchange(p.visible, false); // on another screen
    bool changed = !p.visible || p.x != c->position.x || p.y != c->position.y;
    p.visible = true;
    p.x = c->position.x;
    p.y = c->position.y;
    // Bitmap only arrives when the shape changes
    if (c->bitmap_offset < sizeof(spa_meta_cursor) || c->bitmap_offset + sizeof(spa_meta_bitmap) > m->size) return changed;
    const auto *b = SPA_PTROFF(c, c->bitmap_offset, const spa_meta_bitmap);
    const size_t w = b->size.width, h = b->size.height, stride = b->stride > 0 ? size_t(b->stride) : w * 4;
    p.w = p.h = 0;
    p.dx = c->hotspot.x;
    p.dy = c->hotspot.y;
    if (!w || !h || w > 512 || h > 512 || stride < w * 4 || c->bitmap_offset + b->offset + stride * (h - 1) + w * 4 > m->size || (b->format != SPA_VIDEO_FORMAT_RGBA && b->format != SPA_VIDEO_FORMAT_BGRA)) return true;
    p.w = int(w);
    p.h = int(h);
    p.bitmap.resize(w * h * 4);
    for (size_t i = 0; i < h; ++i) memcpy(p.bitmap.data() + i * w * 4, SPA_PTROFF(b, b->offset + i * stride, const uint8_t), w * 4);
    if (b->format == SPA_VIDEO_FORMAT_BGRA) for (size_t i = 0; i < p.bitmap.size(); i += 4) std::swap(p.bitmap[i], p.bitmap[i + 2]);
    return true;
}

void PwVideo::drawCursor(std::vector<uint8_t> &q, QSize size, const Cursor &p)
{
    if (!p.visible) return;
    const int ox = p.x - p.dx, oy = p.y - p.dy;
    for (int y = std::max(0, -oy); y < p.h && oy + y < size.height(); ++y)
        for (int x = std::max(0, -ox); x < p.w && ox + x < size.width(); ++x) {
            const uint8_t *s = p.bitmap.data() + (size_t(y) * size_t(p.w) + size_t(x)) * 4;
            uint8_t *d = q.data() + (size_t(oy + y) * size_t(size.width()) + size_t(ox + x)) * 4;
            const int invAlpha = 255 - s[3];
            for (int i = 0; i < 3; ++i) d[i] = uint8_t(std::min(255, s[2 - i] + d[i] * invAlpha / 255));
        }
}

void PwVideo::run()
{
    std::unique_ptr<Encoder> enc;
    Cursor cursor;
    QSize size, encSize;
    for (;;) {
        bool keyframe;
        {
            std::unique_lock g(m_mu);
            m_ready.wait(g, [this] { return m_stop || (m_active && !m_paused && !m_lastFrame.empty() && (m_dirty || m_keyframe)); });
            if (m_stop) return;
            m_dirty = false;
            keyframe = std::exchange(m_keyframe, false);
            m_workFrame = m_lastFrame; // Keep m_lastFrame: needed if a keyframe is requested and nothing changed
            cursor = m_cursor;
            size = m_lastSize;
        }
        drawCursor(m_workFrame, size, cursor);
        if (!enc || encSize != size) { // when mirroring, the user can change its resolution
            encSize = size;
            keyframe = true;
            enc.reset();
            enc = std::make_unique<Encoder>(size.width() & ~1, size.height() & ~1, Encoder::Screen{});
            if (!enc->valid()) { QMetaObject::invokeMethod(this, [this] { Q_EMIT failed(tr("The picture can't be compressed.")); }, Qt::QueuedConnection); return; }
            qInfo("%dx%d display: %s", size.width(), size.height(), qPrintable(enc->name()));
        }
        for (const auto &t : enc->encodeBgrx(m_workFrame.data(), size.width() * 4, keyframe))
            QMetaObject::invokeMethod(this, [this, t] { Q_EMIT packet(t.keyframe, t.data); }, Qt::QueuedConnection);
    }
}
