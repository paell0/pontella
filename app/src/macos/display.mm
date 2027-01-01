#import <AppKit/AppKit.h>
#import <AVFoundation/AVSampleBufferDisplayLayer.h>
#import <AVFoundation/AVSampleBufferVideoRenderer.h>
#import <CoreMedia/CoreMedia.h>
#import <QuartzCore/QuartzCore.h>
#include "display.h"
#include "devices.h"
#include "mac.h"
#include <QBackingStore>
#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QScopeGuard>
#include <QElapsedTimer>
#include <QTimer>
extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

namespace {
QImage toImage(const AVFrame *a, SwsContext *&sws)
{
    AVFrame *copy = nullptr;
    const auto release = qScopeGuard([&] { av_frame_free(&copy); });
    if (a->format == AV_PIX_FMT_VIDEOTOOLBOX) {
        copy = av_frame_alloc();
        if (!copy || av_hwframe_transfer_data(copy, a, 0) < 0 ||
            copy->width < a->width || copy->height < a->height) return {};
        av_frame_copy_props(copy, a);
        copy->width = a->width;
        copy->height = a->height;
        a = copy;
    }
    QImage image(a->width, a->height, QImage::Format_RGB32);
    if (image.isNull()) return {};
    sws = sws_getCachedContext(sws, a->width, a->height, AVPixelFormat(a->format),
        a->width, a->height, AV_PIX_FMT_BGRA, SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws) return {};
    const auto *c = sws_getCoefficients(a->colorspace == AVCOL_SPC_BT709 ? SWS_CS_ITU709 : SWS_CS_ITU601);
    sws_setColorspaceDetails(sws, c, a->color_range == AVCOL_RANGE_JPEG, c, 1, 0, 65536, 65536);
    uint8_t *target[] = {image.bits(), nullptr, nullptr, nullptr};
    const int strides[] = {int(image.bytesPerLine()), 0, 0, 0};
    if (sws_scale(sws, a->data, a->linesize, 0, a->height, target, strides) != a->height) return {};
    return image;
}
}

struct DisplayWindow::Presentation {
    // The decoder replaces this single slot. Only the main thread touches AppKit.
    std::shared_ptr<AVFrame> frame;
    QImage image;
    std::atomic<bool> native = false;
    AVSampleBufferDisplayLayer *layer = nil;
    std::unique_ptr<QBackingStore> surface;
    QTimer placement;
    int retries = 0;

    void removeLayer()
    {
        [layer.sampleBufferRenderer flush];
        [layer removeFromSuperlayer];
        layer = nil;
    }
    ~Presentation() { removeLayer(); }

    bool showFrame(QWindow *window, const AVFrame *a)
    {
        auto *pixel = reinterpret_cast<CVPixelBufferRef>(a->data[3]);
        if (!pixel || int(CVPixelBufferGetWidth(pixel)) != a->width ||
            int(CVPixelBufferGetHeight(pixel)) != a->height) return false;
        if (!CVBufferHasAttachment(pixel, kCVImageBufferYCbCrMatrixKey))
            CVBufferSetAttachment(pixel, kCVImageBufferYCbCrMatrixKey,
                a->colorspace == AVCOL_SPC_BT709 ? kCVImageBufferYCbCrMatrix_ITU_R_709_2 : kCVImageBufferYCbCrMatrix_ITU_R_601_4,
                kCVAttachmentMode_ShouldPropagate);
        CMVideoFormatDescriptionRef format = nullptr;
        if (CMVideoFormatDescriptionCreateForImageBuffer(nullptr, pixel, &format)) return false;
        const auto freeFormat = qScopeGuard([&] { CFRelease(format); });
        CMSampleBufferRef sample = nullptr;
        const CMSampleTimingInfo timing{kCMTimeInvalid, kCMTimeZero, kCMTimeInvalid};
        if (CMSampleBufferCreateReadyWithImageBuffer(nullptr, pixel, format, &timing, &sample)) return false;
        const auto freeSample = qScopeGuard([&] { CFRelease(sample); });
        auto attachments = CMSampleBufferGetSampleAttachmentsArray(sample, true);
        if (!attachments || !CFArrayGetCount(attachments)) return false;
        CFDictionarySetValue((CFMutableDictionaryRef)CFArrayGetValueAtIndex(attachments, 0),
                             kCMSampleAttachmentKey_DisplayImmediately, kCFBooleanTrue);

        NSView *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
        view.wantsLayer = YES;
        if (!view.layer) return false;
        if (!layer) {
            layer = [AVSampleBufferDisplayLayer new];
            layer.backgroundColor = NSColor.blackColor.CGColor;
            layer.videoGravity = AVLayerVideoGravityResizeAspect;
            layer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
        }
        if (layer.superlayer != view.layer) {
            [layer removeFromSuperlayer];
            layer.frame = view.bounds;
            [view.layer addSublayer:layer];
        }
        auto *renderer = layer.sampleBufferRenderer;
        if (!renderer) return false;
        // These are already decoded frames, so flushing never loses a dependency.
        if (renderer.status == AVQueuedSampleBufferRenderingStatusFailed || !renderer.readyForMoreMediaData)
            [renderer flush];
        [renderer enqueueSampleBuffer:sample];
        return renderer.status != AVQueuedSampleBufferRenderingStatusFailed;
    }
};

DisplayWindow::DisplayWindow(int n, const Monitor &m, bool hidden)
    : m_presentation(std::make_unique<Presentation>()), m_n(n), m_mon(m), m_hidden(hidden)
{
    if (!hidden) {
        m_presentation->placement.setSingleShot(true);
        connect(&m_presentation->placement, &QTimer::timeout, this, [this] { setShown(true); });
        setTitle(QStringLiteral("Pontella %1").arg(n + 1));
        setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        setCursor(Qt::BlankCursor);
        m_presentation->native = QGuiApplication::platformName() == "cocoa";
    }
    m_thread = std::thread([this] { run(); });
}

DisplayWindow::~DisplayWindow()
{
    { QMutexLocker lock(&m_mu); m_stop = true; }
    m_cond.wakeAll();
    m_thread.join();
}

void DisplayWindow::setShown(bool on)
{
    if (m_hidden) return;
    auto &p = *m_presentation;
    p.placement.stop();
    if (!on) { p.retries = 0; hide(); return; }
    const auto id = m_mon.name.toUInt();
    if (!id) return;
    for (auto *s : QGuiApplication::screens()) {
        if (Mac::displayId(s) != id) continue;
        // CoreGraphics can report a temporary 1x1 display before Qt and AppKit settle.
        const auto bounds = QRectF::fromCGRect(CGDisplayBounds(id)).toRect();
        if (bounds.width() <= 1 || bounds.height() <= 1 || s->geometry() != bounds) break;
        p.retries = 0;
        setScreen(s);
        setGeometry(bounds);
        // One window per display without switching Spaces.
        Mac::cover(this);
        show();
        // AppKit can reposition a new window on the main screen during show().
        NSWindow *window = ((__bridge NSView *)reinterpret_cast<void *>(winId())).window;
        for (NSScreen *screen in NSScreen.screens) {
            if ([screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue] != id) continue;
            [window setFrame:screen.frame display:YES];
            break;
        }
        if (m_n == 0) requestActivate();
        return;
    }
    // Never open the viewer on a different monitor. Hiding cancels pending placement.
    if (p.retries++ < 100) p.placement.start(50);
    else p.retries = 0;
}

void DisplayWindow::exposeEvent(QExposeEvent *) { paint(); }

void DisplayWindow::paint()
{
    auto &p = *m_presentation;
    std::shared_ptr<AVFrame> frame;
    QImage image;
    {
        QMutexLocker lock(&m_mu);
        m_paintQueued = false;
        frame = p.frame;
        image = p.image;
    }
    if (m_hidden || !isExposed() || size().isEmpty()) return;
    if (frame) {
        if (p.showFrame(this, frame.get())) {
            p.surface.reset();
            return;
        }
        // Keep a static desktop visible even if the native renderer fails on the last frame.
        p.native = false;
        SwsContext *sws = nullptr;
        image = toImage(frame.get(), sws);
        sws_freeContext(sws);
    }
    if (p.layer) p.removeLayer();
    if (image.isNull() && p.native) return;
    if (!p.surface) p.surface = std::make_unique<QBackingStore>(this);
    const QRect area(QPoint(), size());
    p.surface->resize(size());
    p.surface->beginPaint(area);
    QPainter painter(p.surface->paintDevice());
    painter.fillRect(area, Qt::black);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!image.isNull()) painter.drawImage(Monitor::fit(image.size(), size()), image);
    painter.end();
    p.surface->endPaint();
    p.surface->flush(area);
}

void DisplayWindow::run()
{
    auto &p = *m_presentation;
    const auto makeDecoder = [&](bool hardware) {
        auto d = std::make_unique<Decoder>(hardware);
        if (p.native) d->keepVideoToolboxFrames();
        return d;
    };
    auto dec = makeDecoder(true);
    SwsContext *sws = nullptr;
    bool signaled = false;
    int failures = 0;
    while (!m_stop) {
        std::deque<Packet> queue;
        {
            QMutexLocker lock(&m_mu);
            while (!m_stop && m_queue.empty()) m_cond.wait(&m_mu);
            queue.swap(m_queue);
        }
        if (m_stop) break;
        QElapsedTimer timer;
        timer.start();
        int count = 0;
        bool error = false;
        const AVFrame *a = nullptr;
        for (const auto &t : queue) {
            if (const auto *f = dec->decode(t.data, &error)) { a = f; ++count; }
            if (error || m_stop) break;
        }
        if (error) {
            dec = makeDecoder(++failures < 2);
            { QMutexLocker lock(&m_mu); m_queue.clear(); m_waiting = true; }
            QMetaObject::invokeMethod(this, [this] { Q_EMIT keyframeNeeded(); }, Qt::QueuedConnection);
            continue;
        }
        if (!a || m_stop || a->width > 8192 || a->height > 8192) continue;
        std::shared_ptr<AVFrame> frame;
        QImage image;
        // av_frame_clone retains the underlying CVPixelBuffer without copying pixels.
        if (p.native && a->format == AV_PIX_FMT_VIDEOTOOLBOX)
            frame.reset(av_frame_clone(a), [](AVFrame *f) { av_frame_free(&f); });
        if (!frame) {
            image = toImage(a, sws);
            if (image.isNull()) continue;
        }
        m_vw = a->width;
        m_vh = a->height;
        {
            QMutexLocker lock(&m_mu);
            m_stats.frames += count;
            m_stats.ms += timer.nsecsElapsed() / 1e6;
            m_stats.size = {a->width, a->height};
            m_stats.hw = dec->usesHardware();
            if (m_hidden) m_stats.center = image.pixel(a->width/2, a->height/2);
            else {
                p.frame = std::move(frame);
                p.image = std::move(image);
            }
            if (!m_hidden && !std::exchange(m_paintQueued, true))
                QMetaObject::invokeMethod(this, &DisplayWindow::paint, Qt::QueuedConnection);
        }
        if (!std::exchange(signaled, true))
            QMetaObject::invokeMethod(this, [this] { Q_EMIT firstFrame(); }, Qt::QueuedConnection);
    }
    sws_freeContext(sws);
}

namespace {
// Camera packets have no keyframe flag. An Annex B IDR frame (type 5) can restart decoding.
bool isIdr(const QByteArray &h)
{
    const QByteArrayView start("\0\0\1", 3);
    for (qsizetype i = 0; (i = h.indexOf(start, i)) >= 0 && i + 3 < h.size(); i += 3)
        if ((h[i + 3] & 31) == 5) return true;
    return false;
}

// A separate window that OBS can capture. Closing it turns the camera off.
class MacCameraViewer final : public VirtualCamera
{
public:
    ~MacCameraViewer() override
    {
        if (m_viewer) m_viewer->disconnect(this);
    }
    bool open() override { return true; }
    bool inUse() const override { return bool(m_viewer); }
    void setViewerOpen(bool on) override
    {
        if (on == inUse()) return;
        if (!on) { m_viewer->hide(); return; }
        m_viewer = std::make_unique<DisplayWindow>(0, Monitor{}, false);
        auto *v = m_viewer.get();
        v->setFlags(Qt::Window);
        v->unsetCursor();
        v->setTitle(VirtualCamera::tr("Pontella · Waiting for the camera…"));
        v->resize(640, 360);
        v->setMinimumSize({240, 135});
        connect(v, &QWindow::visibleChanged, this, [this, v](bool visible) {
            if (visible || v != m_viewer.get()) return;
            m_viewer.release()->deleteLater();
            Q_EMIT needed(false);
        });
        connect(v, &DisplayWindow::firstFrame, v, [v] {
            v->setTitle(VirtualCamera::tr("Pontella · Remote camera"));
        });
        QTimer::singleShot(15000, this, [this, v = QPointer(v)] {
            if (v && v == m_viewer.get() && v->videoSize().isEmpty()) fail();
        });
        v->show();
        Q_EMIT needed(true);
    }
    void pushFrame(const QByteArray &h264) override
    {
        if (m_viewer && !h264.isEmpty()) m_viewer->pushFrame(isIdr(h264), h264);
    }
    void onReport(const QJsonObject &o) override
    {
        if (m_viewer && o.contains("error")) fail();
    }
private:
    void fail()
    {
        setViewerOpen(false);
        Q_EMIT videoFailed();
    }
    std::unique_ptr<DisplayWindow> m_viewer;
};
}

std::unique_ptr<VirtualCamera> VirtualCamera::create(const QString &) { return std::make_unique<MacCameraViewer>(); }
