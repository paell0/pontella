#include "video_win.h"
#include "devices.h"
#include <QMutexLocker>
#include <climits>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>
#include <wrl/client.h>
#include <chrono>
using Microsoft::WRL::ComPtr;

namespace {
// Windows delivers the cursor separately from the image
struct CursorShape {
    DXGI_OUTDUPL_POINTER_SHAPE_INFO info{};
    std::vector<uint8_t> data;
    POINT pos{};
    bool visible = false;
    int height() const { return int(info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME ? info.Height / 2 : info.Height); }
    void draw(uint8_t *p, int stride, QSize size) const
    {
        for (int y = 0; y < height(); ++y) for (int x = 0; x < int(info.Width); ++x) {
            const int px = pos.x + x, py = pos.y + y;
            if (px < 0 || py < 0 || px >= size.width() || py >= size.height()) continue;
            uint8_t *q = p + py * stride + px * 4;
            if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME) { // one bit preserves or clears underneath, the other inverts it
                const int b = 0x80 >> (x % 8);
                const bool keep = data[size_t(y) * info.Pitch + size_t(x / 8)] & b, invert = data[size_t(y + height()) * info.Pitch + size_t(x / 8)] & b;
                for (int i = 0; i < 3; ++i) q[i] = uint8_t((keep ? q[i] : 0) ^ (invert ? 255 : 0));
                continue;
            }
            const uint8_t *s = data.data() + size_t(y) * info.Pitch + size_t(x) * 4;
            if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MASKED_COLOR) for (int i = 0; i < 3; ++i) q[i] = s[3] ? uint8_t(q[i] ^ s[i]) : s[i];
            else for (int i = 0; i < 3; ++i) q[i] = uint8_t((s[i] * s[3] + q[i] * (255 - s[3])) / 255);
        }
    }
};

// Capture of one monitor. Windows drops it often (resolution change, UAC prompt): reopen it
struct Duplicator {
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGIOutputDuplication> dup;
    ComPtr<ID3D11Texture2D> staging; // latest frame, without cursor
    QSize size;                      // as seen on the desktop
    POINT origin{};                  // top-left of this monitor on the desktop
    DXGI_MODE_ROTATION rotation = DXGI_MODE_ROTATION_IDENTITY;
    // On a rotated monitor, Windows gives the unrotated image
    void unrotate(const uint8_t *p, size_t stride, std::vector<uint8_t> *out) const
    {
        const size_t w = size_t(size.width()), h = size_t(size.height());
        out->resize(w * h * 4);
        auto *q = reinterpret_cast<uint32_t *>(out->data());
        const auto at = [&](size_t x, size_t y) { return reinterpret_cast<const uint32_t *>(p + y * stride)[x]; };
        for (size_t y = 0; y < h; ++y) for (size_t x = 0; x < w; ++x)
            *q++ = rotation == DXGI_MODE_ROTATION_ROTATE90 ? at(y, w - 1 - x) : rotation == DXGI_MODE_ROTATION_ROTATE180 ? at(w - 1 - x, h - 1 - y) : at(h - 1 - y, x);
    }
    bool open(const QString &name, QSize expectedSize)
    {
        ComPtr<IDXGIFactory1> factory;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return false;
        ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; factory->EnumAdapters1(i, a.ReleaseAndGetAddressOf()) == S_OK; ++i) {
            ComPtr<IDXGIOutput> o;
            for (UINT j = 0; a->EnumOutputs(j, o.ReleaseAndGetAddressOf()) == S_OK; ++j) {
                DXGI_OUTPUT_DESC od;
                ComPtr<IDXGIOutput1> o1;
                if (FAILED(o->GetDesc(&od)) || QString::fromWCharArray(od.DeviceName) != name || FAILED(o.As(&o1))) continue;
                origin = {od.DesktopCoordinates.left, od.DesktopCoordinates.top};
                if (FAILED(D3D11CreateDevice(a.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &dev, nullptr, &ctx)) || FAILED(o1->DuplicateOutput(dev.Get(), &dup))) return false;
                DXGI_OUTDUPL_DESC d;
                dup->GetDesc(&d);
                size = QSize(int(d.ModeDesc.Width), int(d.ModeDesc.Height));
                rotation = std::max(d.Rotation, DXGI_MODE_ROTATION_IDENTITY);
                if (!expectedSize.isEmpty() && (size != expectedSize || rotation != DXGI_MODE_ROTATION_IDENTITY)) return false; // doesn't have its size yet
                const bool rotated = rotation == DXGI_MODE_ROTATION_ROTATE90 || rotation == DXGI_MODE_ROTATION_ROTATE270;
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = UINT(rotated ? size.height() : size.width());
                desc.Height = UINT(rotated ? size.width() : size.height());
                desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
                desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
                return SUCCEEDED(dev->CreateTexture2D(&desc, nullptr, &staging));
            }
        }
        return false;
    }
};
}

WinVideo::WinVideo(const QString &monitor, QSize size, bool baseline) : m_monitor(monitor), m_size(size), m_baseline(baseline) { m_thread = std::thread([this] { run(); }); }
WinVideo::~WinVideo()
{
    m_stop = true;
    m_thread.join();
}

void WinVideo::flushPacket()
{
    QByteArray first, second;
    bool firstKey = false, secondKey = false;
    {
        QMutexLocker lock(&m_out);
        first = m_pending;
        firstKey = m_pendingKey;
        second = m_follow;
        secondKey = m_followKey;
        m_pending.clear();
        m_follow.clear();
        m_pendingKey = m_followKey = m_posted = false;
    }
    if (!first.isEmpty()) Q_EMIT packet(firstKey, first);
    if (!second.isEmpty()) Q_EMIT packet(secondKey, second);
}

void WinVideo::queuePacket(bool keyframe, const QByteArray &h264)
{
    bool post = false;
    {
        QMutexLocker lock(&m_out);
        if (keyframe) {
            m_pending = h264;
            m_pendingKey = true;
            m_follow.clear();
            m_followKey = false;
        } else if (m_pendingKey) {
            m_follow = h264;
            m_followKey = false;
        } else {
            m_pending = h264;
            m_pendingKey = false;
        }
        if (!m_posted) { m_posted = true; post = true; }
    }
    if (post) QMetaObject::invokeMethod(this, [this] { flushPacket(); }, Qt::QueuedConnection);
}

void WinVideo::run()
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    std::unique_ptr<Encoder> enc;
    std::unique_ptr<Duplicator> dup;
    CursorShape cursor;
    bool hasFrame = false, dirty = false;
    int emptyCount = 0;
    std::vector<uint8_t> savedRows, upright;
    QSize encSize;
    auto lastEncode = std::chrono::steady_clock::time_point{};
    while (!m_stop) {
        if (!m_active) { dup.reset(); hasFrame = false; Sleep(20); continue; }
        if (!dup) {
            dup = std::make_unique<Duplicator>();
            hasFrame = false;
            if (!dup->open(m_monitor, m_size)) { dup.reset(); Sleep(200); continue; }
            m_keyframe = true;
            if (dup->size != encSize) { enc.reset(); encSize = dup->size; }
        }
        DXGI_OUTDUPL_FRAME_INFO i{};
        ComPtr<IDXGIResource> r;
        const HRESULT q = dup->dup->AcquireNextFrame(m_baseline || (dirty && !m_paused) ? 0 : 30, &i, &r);
        if (q != S_OK && q != DXGI_ERROR_WAIT_TIMEOUT) { dup.reset(); continue; }
        if (q == S_OK) {
            ComPtr<ID3D11Texture2D> t;
            if (i.LastPresentTime.QuadPart && SUCCEEDED(r.As(&t))) { dup->ctx->CopyResource(dup->staging.Get(), t.Get()); hasFrame = dirty = true; }
            if (i.LastMouseUpdateTime.QuadPart) {
                dirty = dirty || cursor.visible || i.PointerPosition.Visible;
                cursor.visible = i.PointerPosition.Visible;
                if (cursor.visible) cursor.pos = i.PointerPosition.Position;
                if (m_baseline) Q_EMIT pointer(cursor.pos.x, cursor.pos.y, cursor.visible);
            }
            if (i.PointerShapeBufferSize) {
                UINT n;
                cursor.data.resize(i.PointerShapeBufferSize);
                if (FAILED(dup->dup->GetFramePointerShape(i.PointerShapeBufferSize, cursor.data.data(), &n, &cursor.info))) cursor.visible = false;
                dirty = true;
            }
            dup->dup->ReleaseFrame();
        }
        if (m_baseline && dup) {
            POINT pt{};
            if (GetCursorPos(&pt)) {
                const int x = pt.x - dup->origin.x, y = pt.y - dup->origin.y;
                const bool vis = x >= 0 && y >= 0 && x < dup->size.width() && y < dup->size.height();
                static int lx = INT_MIN, ly = INT_MIN;
                static bool lv = false;
                if (x != lx || y != ly || vis != lv) {
                    lx = x; ly = y; lv = vis;
                    Q_EMIT pointer(x, y, vis);
                }
            }
        }
        if (!hasFrame || m_paused || (!dirty && !m_keyframe)) continue;
        // The MStar decoder holds a short queue and falls behind above 25 fps.
        // Keep capturing so the frame we encode is the newest one.
        if (m_baseline && lastEncode.time_since_epoch().count() && std::chrono::steady_clock::now() - lastEncode < std::chrono::milliseconds(40)) continue;
        lastEncode = std::chrono::steady_clock::now();
        if (!enc) {
            enc = std::make_unique<Encoder>(encSize.width() & ~1, encSize.height() & ~1, Encoder::Screen{}, QString(), m_baseline);
            if (!enc->valid()) { qWarning("display: no encoder available"); return; }
            qInfo("%dx%d display: %s", encSize.width(), encSize.height(), qPrintable(enc->name()));
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(dup->ctx->Map(dup->staging.Get(), 0, D3D11_MAP_READ_WRITE, 0, &m))) { dup.reset(); continue; }
        auto *p = static_cast<uint8_t *>(m.pData);
        size_t stride = m.RowPitch;
        if (dup->rotation != DXGI_MODE_ROTATION_IDENTITY) { dup->unrotate(p, stride, &upright); p = upright.data(); stride = size_t(encSize.width()) * 4; }
        // Paint cursor, encode, then restore what was underneath for next time.
        // The projector draws the live cursor itself, so the delayed picture does not carry an old one.
        const bool drawCur = !m_baseline && cursor.visible && !cursor.data.empty();
        const int y0 = std::clamp(int(cursor.pos.y), 0, encSize.height()), y1 = drawCur ? std::clamp(int(cursor.pos.y) + cursor.height(), y0, encSize.height()) : y0;
        savedRows.assign(p + size_t(y0) * stride, p + size_t(y1) * stride);
        if (drawCur) cursor.draw(p, int(stride), encSize);
        const auto pkts = enc->encodeBgrx(p, int(stride), m_keyframe.exchange(false));
        if (!savedRows.empty()) memcpy(p + size_t(y0) * stride, savedRows.data(), savedRows.size());
        dup->ctx->Unmap(dup->staging.Get(), 0);
        dirty = false;
        // The GPU may have reset: start over with whatever is available
        if (pkts.isEmpty()) { if (++emptyCount > 5) { enc.reset(); emptyCount = 0; } m_keyframe = true; }
        else emptyCount = 0;
        if (m_baseline) {
            QByteArray au;
            bool key = false;
            for (const auto &t : pkts) { au += t.data; key = key || t.keyframe; }
            if (!au.isEmpty()) queuePacket(key, au);
        } else {
            for (const auto &t : pkts) Q_EMIT packet(t.keyframe, t.data);
        }
    }
}
