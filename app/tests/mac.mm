#import <AppKit/AppKit.h>
#import <AVFoundation/AVSampleBufferDisplayLayer.h>
#import <AVFoundation/AVSampleBufferVideoRenderer.h>
#import <QuartzCore/QuartzCore.h>
#import <IOKit/hidsystem/IOLLEvent.h>
#include "macos/input.h"
#include "macos/mac.h"
#include "macos/keys.h"
#include "macos/video.h"
#include "identity.h"
#include "language.h"
#include "desk.h"
#include "display.h"
#include "clipboard.h"
#include "window.h"
#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
extern "C" {
#include <libavutil/frame.h>
}

class MacTests : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void platform()
    {
        QCOMPARE(Identity::system(), "macos");
        for (const QString s : {"macos", "linux", "windows"}) QCOMPARE(Identity::peerSystem(s), s);
        QCOMPARE(Identity::peerSystem("<test>"), "linux");
        QVERIFY(Updater::installedPackage().isEmpty());
        QVERIFY(!Mac::createVirtual(0, {0, 0, 99999, 600}).id);
        QVERIFY(!Mac::createVirtual(4, {0, 0, 640, 480}).id);
    }

    void retina()
    {
        QVERIFY(Mac::arrange({}).isEmpty());
        const auto l = Mac::arrange({
            {1, {0, 0, 1440, 900}, {2880, 1800}},
            {2, {3040, 0, 1280, 720}, {1280, 720}},
            {3, {1440, 0, 1600, 900}, {3200, 1800}},
            {4, {-1920, -180, 1920, 1080}, {1920, 1080}}
        });
        QCOMPARE(l.size(), 4);
        QCOMPARE(l[0], (Monitor{0, 0, 2880, 1800, "1"}));
        QCOMPARE(l[1], (Monitor{6080, 0, 1280, 720, "2"}));
        QCOMPARE(l[2], (Monitor{2880, 0, 3200, 1800, "3"}));
        QCOMPARE(l[3], (Monitor{-1920, 720, 1920, 1080, "4"}));
        const auto v = Mac::arrange({
            {1, {0, 0, 1280, 720}, {1280, 720}},
            {2, {0, -900, 1440, 900}, {2880, 1800}},
            {3, {0, 720, 1440, 900}, {2880, 1800}}
        });
        QCOMPARE(v[1].y, -1800);
        QCOMPARE(v[2].y, 720);
        const auto equalSize = Mac::arrange({
            {1, {0, 0, 1440, 900}, {2880, 1800}},
            {2, {1440, 0, 1440, 900}, {1440, 900}}
        });
        QCOMPARE(equalSize[1], (Monitor{2880, 0, 1440, 900, "2"}));
        const QRectF px(2880, 0, 3200, 1800), pts(-1600, -100, 1600, 900);
        QCOMPARE(Mac::toPoints(px.center(), px, pts), pts.center());
        QCOMPARE(Mac::toPoints(px.topLeft(), px, pts), pts.topLeft());
        QCOMPARE(Mac::toPoints(px.bottomRight(), px, pts), QPointF(-1, 799));
        QCOMPARE(Mac::toPoints(px.topLeft() + QPointF(1, 3), px, pts), QPointF(-1599.5, -98.5));
    }

    void keyboard()
    {
        for (int i = 0; i < int(Mac::keys.size()); ++i) {
            if (const auto c = Mac::keys[i]) QCOMPARE(Mac::macKey(c), i);
        }
        QCOMPARE(Mac::macKey(0), -1);
        QCOMPARE(Mac::macKey(255), -1);
        QCOMPARE(Mac::macKey(30), 0);
        QCOMPARE(Mac::macKey(97), 62);
        QCOMPARE(Mac::macKey(125), 55);
        QVERIFY(Mac::isShortcut(true, true, false, 1));
        QVERIFY(Mac::isShortcut(true, false, true, 97));
        QVERIFY(!Mac::isShortcut(true, false, false, 1));
        QVERIFY(!Mac::isShortcut(true, true, false, 30));
    }

    void input()
    {
        // Synthetic events stay in memory and never enter the desktop event queue.
        struct Local : NullCapture {
            Mac::Input input{*this};
            void switchControl(bool remote) override {
                if (!remote) input.releaseAll();
                NullCapture::switchControl(remote);
            }
        } local;
        QStringList steps;
        connect(&local, &Capture::keyEvent, this, [&](int c, bool on) { steps << QString("k%1").arg(on ? c : -c); });
        connect(&local, &Capture::mouseButton, this, [&](int c, bool on) { steps << QString("b%1").arg(on ? c : -c); });
        connect(&local, &Capture::controlChanged, this, [&](bool remote) { steps << (remote ? "switch" : "return"); });
        QSignalSpy moves(&local, &Capture::mouseMoved), mouseWheel(&local, &Capture::mouseWheel);
        const auto keyEvent = [&](NSEventType type, quint16 c, NSUInteger f = 0, bool repeat = false) {
            NSEvent *e = [NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:NSEventModifierFlags(f)
                timestamp:0 windowNumber:0 context:nil characters:@"" charactersIgnoringModifiers:@"" isARepeat:repeat keyCode:c];
            return e && local.input.process(e, 2);
        };
        const auto mouse = [&](CGEventRef ev) {
            if (!ev) return false;
            NSEvent *e = [NSEvent eventWithCGEvent:ev];
            CFRelease(ev);
            return e && local.input.process(e, 2);
        };
        local.switchControl(true);
        QVERIFY(keyEvent(NSEventTypeKeyDown, 0, 0, true)); // held before switching
        QVERIFY(keyEvent(NSEventTypeKeyUp, 0));
        QVERIFY(!keyEvent(NSEventTypeKeyDown, 127));       // unmapped
        QCOMPARE(steps, QStringList{"switch"});
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 56, NSEventModifierFlagShift));
        QVERIFY(keyEvent(NSEventTypeKeyDown, 0, NSEventModifierFlagShift));
        QVERIFY(keyEvent(NSEventTypeKeyDown, 0, NSEventModifierFlagShift, true));
        QVERIFY(mouse(CGEventCreateMouseEvent(nullptr, kCGEventLeftMouseDown, CGPointZero, kCGMouseButtonLeft)));
        auto mouseMoved = CGEventCreateMouseEvent(nullptr, kCGEventLeftMouseDragged, CGPointZero, kCGMouseButtonLeft);
        QVERIFY(mouseMoved);
        CGEventSetIntegerValueField(mouseMoved, kCGMouseEventDeltaX, 7);
        CGEventSetIntegerValueField(mouseMoved, kCGMouseEventDeltaY, -4);
        QVERIFY(mouse(mouseMoved));
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves.first(), QVariantList({14, -8}));
        local.switchControl(false);
        local.input.releaseAll();
        QCOMPARE(steps, QStringList({"switch", "k42", "k30", "b272", "b-272", "k-30", "k-42", "return"}));
        steps.clear();
        local.switchControl(true);
        QVERIFY(mouse(CGEventCreateMouseEvent(nullptr, kCGEventLeftMouseUp, CGPointZero, kCGMouseButtonLeft)));
        QVERIFY(mouse(CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitLine, 2, 1, -2)));
        QCOMPARE(mouseWheel.size(), 1);
        QCOMPARE(mouseWheel.first(), QVariantList({120, 240}));
        const NSUInteger ctrl = NSEventModifierFlagControl | NX_DEVICELCTLKEYMASK;
        const NSUInteger both = ctrl | NSEventModifierFlagOption | NX_DEVICELALTKEYMASK;
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 59, ctrl));
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 58, both));
        QVERIFY(keyEvent(NSEventTypeKeyDown, 53, both));
        QCOMPARE(steps, QStringList({"switch", "k29", "k56", "k-56", "k-29", "return"}));
        steps.clear();
        local.switchControl(true);
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 62, NSEventModifierFlagControl));
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 59, NSEventModifierFlagControl));
        QCOMPARE(steps, QStringList({"switch", "k97", "k-97", "return"}));
        steps.clear();
        local.switchControl(true);
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 56, NSEventModifierFlagShift | NX_DEVICELSHIFTKEYMASK));
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 60, NSEventModifierFlagShift | NX_DEVICELSHIFTKEYMASK | NX_DEVICERSHIFTKEYMASK));
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 56, NSEventModifierFlagShift | NX_DEVICERSHIFTKEYMASK));
        QVERIFY(keyEvent(NSEventTypeFlagsChanged, 60));
        local.switchControl(false);
        QCOMPARE(steps, QStringList({"switch", "k42", "k54", "k-42", "k-54", "return"}));
    }

    void virtualScreen_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("800x600") << QSize(800, 600);
        QTest::newRow("1920x1080") << QSize(1920, 1080);
    }

    // Opt in: capture only a temporary display, without audio, input or clipboard.
    void virtualScreen()
    {
        if (qEnvironmentVariableIntValue("PONTELLA_VIRTUAL_MAC") != 1)
            QSKIP("opt in: create a temporary display with ScreenCaptureKit");
        QFETCH(QSize, size);
        QVERIFY2(QGuiApplication::platformName() == "cocoa", "ScreenCaptureKit requires the Cocoa event loop");
        QVERIFY(Mac::canControl() && Mac::canRecord() && Mac::hasVirtualDisplays());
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
        auto target = Target::create({});
        QString error;
        int keyframes = 0, received = 0;
        const Monitor monitor{0, 0, size.width(), size.height()};
        DisplayWindow receiver(0, monitor, true);
        connect(target.get(), &Target::lost, this, [&](const QString &e) { error = e; });
        connect(target.get(), &Target::packet, this, [&](int n, bool keyframe, const QByteArray &h) {
            QCOMPARE(n, 0);
            ++received;
            if (keyframe) ++keyframes;
            receiver.pushFrame(keyframe, h);
        });
        QVERIFY2(target->open({monitor}, &error), qPrintable(error));
        target->startVideo(0);
        QTRY_VERIFY_WITH_TIMEOUT(!error.isEmpty() || !receiver.videoSize().isEmpty(), 12000);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const auto added = activeDisplays() - before;
        QCOMPARE(added.size(), 1);
        QCOMPARE(CGMainDisplayID(), primary);
        // ScreenCaptureKit can upscale a smaller desktop to the requested stream size.
        auto mode = CGDisplayCopyDisplayMode(*added.cbegin());
        QVERIFY(mode);
        const QSize pixels(int(CGDisplayModeGetPixelWidth(mode)), int(CGDisplayModeGetPixelHeight(mode)));
        CGDisplayModeRelease(mode);
        QCOMPARE(pixels, size);
        QCOMPARE(receiver.videoSize(), size);
        QVERIFY(keyframes > 0);
        target->setPaused(0, true);
        QTest::qWait(250);
        const int paused = received, previous = keyframes;
        QTest::qWait(250);
        QCOMPARE(received, paused);
        target->setPaused(0, false);
        // Only an explicit request requires a fresh keyframe.
        target->startVideo(0);
        QTRY_VERIFY(keyframes > previous);
        target->close();
        QTRY_VERIFY_WITH_TIMEOUT(activeDisplays() == before, 6000);
        const auto final = received;
        QTest::qWait(250);
        QCOMPARE(received, final);
        QVERIFY2(error.isEmpty(), qPrintable(error));
    }

    // Mirror a temporary display and compare three known colors.
    void mirrorVirtualScreen()
    {
        if (qEnvironmentVariableIntValue("PONTELLA_VIRTUAL_MAC") != 1)
            QSKIP("opt in: mirror a temporary display");
        QVERIFY(QGuiApplication::platformName() == "cocoa");
        QVERIFY(Mac::canControl() && Mac::canRecord() && Mac::hasVirtualDisplays());
        const auto primary = CGMainDisplayID();
        auto virtualDisplay = Mac::createVirtual(0, {0, 0, 800, 600});
        const auto id = virtualDisplay.id;
        QVERIFY(id && id != primary && virtualDisplay.virtualDisplay);
        const auto available = [id] {
            for (auto *s : QGuiApplication::screens()) if (Mac::displayId(s) == id) return true;
            return false;
        };
        QTRY_VERIFY(available() && CGDisplayIsActive(id));
        QVERIFY(!CGDisplayIsMain(id) && !CGDisplayIsInMirrorSet(id));
        const auto aligned = [id] {
            auto bounds = QRectF::fromCGRect(CGDisplayBounds(id)).toRect();
            if (bounds.size() != QSize(800, 600)) return false;
            for (auto *s : QGuiApplication::screens())
                if (Mac::displayId(s) == id && s->geometry() == bounds) return true;
            return false;
        };
        qInfo() << "Virtual bounds" << QRectF::fromCGRect(CGDisplayBounds(id)) << QGuiApplication::screens();
        QTRY_VERIFY_WITH_TIMEOUT(aligned(), 6000);
        const Monitor m{0, 0, 800, 600, QString::number(id)};
        {
            DisplayWindow projector(1, m, false), receiver(0, m, true);
            projector.setFlag(Qt::WindowDoesNotAcceptFocus);
            projector.setShown(true);
            QTRY_VERIFY(projector.isExposed());
            QTRY_COMPARE(Mac::displayId(projector.screen()), id);
            QTRY_COMPARE(projector.geometry(), QRectF::fromCGRect(CGDisplayBounds(id)).toRect());
            Encoder c(800, 600, Encoder::Screen{});
            QVERIFY(c.valid());
            auto target = Target::create({});
            QString error;
            connect(target.get(), &Target::lost, this, [&](const QString &e) { error = e; });
            connect(target.get(), &Target::packet, this, [&](int n, bool keyframe, const QByteArray &h) {
                QCOMPARE(n, 0);
                receiver.pushFrame(keyframe, h);
            });
            // A cancelled start must not affect the next stream.
            QVERIFY2(target->open({m}, &error), qPrintable(error));
            target->startVideo(0);
            target->close();
            QVERIFY2(target->open({m}, &error), qPrintable(error));
            target->startVideo(0);
            // Wait for the stream to start before presenting the first test pattern.
            QTRY_VERIFY_WITH_TIMEOUT(!error.isEmpty() || !receiver.videoSize().isEmpty(), 10000);
            QVERIFY2(error.isEmpty(), qPrintable(error));
            for (auto color : {Qt::red, Qt::green, Qt::blue}) {
                qInfo() << "Projecting" << QColor(color) << "on" << projector.geometry();
                if (color == Qt::green) target->setPaused(0, true);
                QImage image(800, 600, QImage::Format_RGB32);
                image.fill(color);
                const auto l = c.encodeBgrx(image.constBits(), int(image.bytesPerLine()), true);
                QVERIFY(!l.isEmpty());
                for (const auto &t : l) projector.pushFrame(t.keyframe, t.data);
                if (color == Qt::green) {
                    QTest::qWait(300);
                    const QColor paused(receiver.stats().center);
                    qInfo() << "Paused on" << paused;
                    QVERIFY(paused.red() > 210);
                    target->setPaused(0, false);
                }
                QRgb previous = 0;
                const auto matches = [&] {
                    const QColor center(receiver.stats().center), pattern(color);
                    if (previous != center.rgb()) {
                        previous = center.rgb();
                        qInfo() << "Mirror color" << center << "hardware" << projector.stats().hw << receiver.stats().hw;
                    }
                    return qAbs(center.red() - pattern.red()) < 36 && qAbs(center.green() - pattern.green()) < 36 &&
                           qAbs(center.blue() - pattern.blue()) < 36;
                };
                QTRY_VERIFY_WITH_TIMEOUT(!error.isEmpty() || matches(), 10000);
                QVERIFY2(error.isEmpty(), qPrintable(error));
                QCOMPARE(receiver.videoSize(), QSize(800, 600));
            }
            if (projector.stats().hw) {
                NSView *view = (__bridge NSView *)reinterpret_cast<void *>(projector.winId());
                AVSampleBufferDisplayLayer *video = nil;
                for (CALayer *layer in view.layer.sublayers)
                    if ([layer isKindOfClass:AVSampleBufferDisplayLayer.class]) video = (AVSampleBufferDisplayLayer *)layer;
                QVERIFY2(video, "VideoToolbox frames fell back to the CPU");
                if (@available(macOS 14.4, *)) QTRY_VERIFY(video.readyForDisplay);
                QCOMPARE(video.sampleBufferRenderer.status, AVQueuedSampleBufferRenderingStatusRendering);
                qInfo("VideoToolbox → AVSampleBufferDisplayLayer");
            }
            target->close();
            projector.setShown(false);
        }
        QCOMPARE(virtualDisplay.virtualDisplay.use_count(), 1);
        virtualDisplay.virtualDisplay.reset();
        const auto removed = [id] {
            CGDirectDisplayID ids[32];
            uint32_t n = 0;
            return CGGetActiveDisplayList(32, ids, &n) == kCGErrorSuccess && std::find(ids, ids+n, id) == ids+n;
        };
        QTRY_VERIFY_WITH_TIMEOUT(removed(), 6000);
        QTRY_VERIFY_WITH_TIMEOUT(!available(), 6000);
        QCOMPARE(CGMainDisplayID(), primary);
    }

    void video_data()
    {
        QTest::addColumn<bool>("camera");
        QTest::addColumn<bool>("accelerated");
        QTest::newRow("screen") << false << true;
        QTest::newRow("camera") << true << true;
        QTest::newRow("screen-cpu") << false << false;
        QTest::newRow("camera-cpu") << true << false;
    }

    void nativeFrames()
    {
        Decoder decoder;
        decoder.keepVideoToolboxFrames();
        for (const QSize size : {QSize(640, 480), QSize(1920, 1080), QSize(1280, 720)}) {
            Encoder encoder(size.width(), size.height(), Encoder::Screen{});
            QVERIFY(encoder.valid());
            QImage image(size, QImage::Format_RGB32);
            image.fill(Qt::red);
            const auto packets = encoder.encodeBgrx(image.constBits(), int(image.bytesPerLine()), true);
            QCOMPARE(packets.size(), 1);
            bool error;
            const auto *f = decoder.decode(packets.first().data, &error);
            QVERIFY(f && !error);
            QCOMPARE(QSize(f->width, f->height), size);
            if (!decoder.usesHardware()) {
                QVERIFY(f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_NV12);
                continue;
            }
            QCOMPARE(f->format, AV_PIX_FMT_VIDEOTOOLBOX);
            auto pixel = reinterpret_cast<CVPixelBufferRef>(f->data[3]);
            QVERIFY(pixel);
            QCOMPARE(CVPixelBufferGetWidth(pixel), size_t(size.width()));
            QCOMPARE(CVPixelBufferGetHeight(pixel), size_t(size.height()));
            qInfo("CVPixelBuffer: %dx%d", f->width, f->height);
        }
    }
    void video()
    {
        QFETCH(bool, camera);
        QFETCH(bool, accelerated);
        Mac::VideoEncoder encoder(camera, accelerated);
        Decoder dec(false);
        DisplayWindow receiver(0, {0, 0, 640, 480}, true);
        QSignalSpy done(&receiver, &DisplayWindow::firstFrame);
        // Synthetic surfaces only. No real displays or cameras.
        CVPixelBufferRef p = nullptr;
        NSDictionary *options = @{(__bridge NSString *)kCVPixelBufferIOSurfacePropertiesKey: @{}};
        QCOMPARE(CVPixelBufferCreate(nullptr, 640, 480, kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
            (__bridge CFDictionaryRef)options, &p), kCVReturnSuccess);
        const auto releaseAll = qScopeGuard([&] { CVPixelBufferRelease(p); });
        for (int i = 0; i < 12; ++i) {
            QCOMPARE(CVPixelBufferLockBaseAddress(p, 0), kCVReturnSuccess);
            for (int k = 0; k < 2; ++k)
                memset(CVPixelBufferGetBaseAddressOfPlane(p, k), k ? 128 : 64 + i * 8,
                    CVPixelBufferGetHeightOfPlane(p, k) * CVPixelBufferGetBytesPerRowOfPlane(p, k));
            CVPixelBufferUnlockBaseAddress(p, 0);
            bool encodeError = true;
            auto t = encoder.encode(p, i == 7, &encodeError);
            QVERIFY(!encodeError);
            if (i == 0 || i == 7) {
                QVERIFY(t.keyframe);
                QVERIFY(t.data.startsWith(QByteArray("\0\0\0\1", 4)));
                Decoder fresh(false);
                bool fail;
                QVERIFY(fresh.decode(t.data, &fail) && !fail);
            }
            bool fail;
            const AVFrame *f = dec.decode(t.data, &fail);
            QVERIFY(f && !fail);
            QCOMPARE(f->width, 640);
            QVERIFY(qAbs(f->data[0][0] - (64 + i * 8)) <= 6);
            receiver.pushFrame(t.keyframe, t.data);
        }
        qInfo("encoder: %s", encoder.usesHardware() ? "VideoToolbox" : "CPU");
        if (!accelerated) QVERIFY(!encoder.usesHardware());
        QTRY_COMPARE(done.size(), 1);
        QTRY_COMPARE(receiver.videoSize(), QSize(640, 480));
        QTRY_VERIFY(qAbs(qRed(receiver.stats().center) - 158) < 8);
        bool encodeError = false;
        QVERIFY(encoder.encode(nullptr, false, &encodeError).data.isEmpty());
        QVERIFY(encodeError);
    }

    void audio_data()
    {
        QTest::addColumn<bool>("planar");
        QTest::newRow("two planes") << true;
        QTest::newRow("interleaved") << false;
    }

    void viewer()
    {
        auto camera = VirtualCamera::create({});
        QVERIFY(camera->open() && !camera->inUse());
        QSignalSpy requests(camera.get(), &VirtualCamera::needed);
        QSignalSpy failures(camera.get(), &VirtualCamera::videoFailed);
        // Opening the viewer requests frames. Feed it a synthetic image.
        camera->setViewerOpen(true);
        camera->setViewerOpen(true);
        QCOMPARE(requests.size(), 1);
        QVERIFY(requests[0][0].toBool());
        DisplayWindow *viewer = nullptr;
        for (auto *w : qGuiApp->topLevelWindows())
            if (w->isVisible()) if (auto *p = qobject_cast<DisplayWindow *>(w)) viewer = p;
        QVERIFY(viewer);
        QSignalSpy initial(viewer, &DisplayWindow::firstFrame);
        Encoder c(640, 480, 30, 5000000);
        const QByteArray img(640 * 480 * 4, char(190));
        auto packets = c.encodeBgrx(reinterpret_cast<const uint8_t *>(img.constData()), 640 * 4, true);
        QVERIFY(!packets.isEmpty());
        for (const auto &t : packets) camera->pushFrame(t.data);
        QTRY_COMPARE(initial.size(), 1);
        QCOMPARE(viewer->videoSize(), QSize(640, 480));
        QVERIFY(viewer->close());
        QTRY_VERIFY(!camera->inUse());
        QCOMPARE(requests.size(), 2);
        QVERIFY(!requests[1][0].toBool());
        camera->setViewerOpen(true);
        camera->onReport({{"error", "test"}});
        QCOMPARE(failures.size(), 1);
        QVERIFY(!camera->inUse());
        QCOMPARE(requests.size(), 4);
    }
    void audio()
    {
        QFETCH(bool, planar);
        const UInt32 stride = planar ? 4 : 8;
        const UInt32 flags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked | (planar ? kAudioFormatFlagIsNonInterleaved : 0);
        AudioStreamBasicDescription fmt{48000, kAudioFormatLinearPCM, flags, stride, 1, stride, 2, 32, 0};
        CMAudioFormatDescriptionRef type;
        QCOMPARE(CMAudioFormatDescriptionCreate(nullptr, &fmt, 0, nullptr, 0, nullptr, nullptr, &type), noErr);
        const auto releaseFormat = qScopeGuard([&] { CFRelease(type); });
        CMSampleBufferRef b;
        QCOMPARE(CMAudioSampleBufferCreateWithPacketDescriptions(nullptr, nullptr, false, nullptr, nullptr,
            type, 3, kCMTimeZero, nullptr, &b), noErr);
        const auto releaseSample = qScopeGuard([&] { CFRelease(b); });
        float left[] = {-2, 0, .5}, right[] = {2, -.5, .25}, both[] = {-2, 2, 0, -.5, .5, .25};
        struct { AudioBufferList data; AudioBuffer other; } l{};
        l.data.mNumberBuffers = planar ? 2 : 1;
        l.data.mBuffers[0] = planar ? AudioBuffer{1, sizeof left, left} : AudioBuffer{2, sizeof both, both};
        l.other = {1, sizeof right, right};
        QCOMPARE(CMSampleBufferSetDataBufferFromAudioBufferList(b, nullptr, nullptr, 0, &l.data), noErr);
        QCOMPARE(CMSampleBufferSetDataReady(b), noErr);
        const QByteArray pcm = Mac::audio(b);
        QCOMPARE(pcm.size(), 12);
        int i = 0;
        for (int value : {-32768, 32767, 0, -16384, 16384, 8192}) {
            QCOMPARE(int(qFromLittleEndian<qint16>(pcm.constData() + 2 * i)), value);
            ++i;
        }
    }

    void privateClipboard()
    {
        NSPasteboard *board = [NSPasteboard pasteboardWithUniqueName];
        const auto releaseAll = qScopeGuard([&] { [board releaseGlobally]; });
        auto clipboard = Mac::clipboard(board);
        QSignalSpy changes(clipboard.get(), &ClipboardBackend::changed);
        [board clearContents];
        QVERIFY([board setString:@"prueba 🐚" forType:NSPasteboardTypeString]);
        QTRY_COMPARE(changes.size(), 1);
        QString text;
        clipboard->read([&](const QMimeData *m) { if (m) text = m->text(); });
        QCOMPARE(text, QString("prueba 🐚"));
        [board clearContents];
        [board setString:@"confidential" forType:NSPasteboardTypeString];
        [board setString:@"1" forType:@"org.nspasteboard.ConcealedType"];
        clipboard->read([](const QMimeData *m) {
            QVERIFY(m);
            QCOMPARE(m->data("x-kde-passwordManagerHint"), QByteArray("secret"));
            QVERIFY(!m->hasText());
        });
        {
            Clipboard shared(clipboard.get());
            const int before = shared.changes();
            shared.read();
            QCOMPARE(shared.changes(), before + 1);
            shared.read(); // re-reading the same concealed revision on reconnect is not a new copy
            QCOMPARE(shared.changes(), before + 1);
            QVERIFY([board.types containsObject:@"org.nspasteboard.ConcealedType"]);
        }
        clipboard->set(Clipboard::toMime({true, {{"texto", "other"}}}));
        QVERIFY([board.types containsObject:@"org.nspasteboard.ConcealedType"]);
        clipboard->read([](const QMimeData *m) { QVERIFY(!m); });
        QImage image(20, 10, QImage::Format_RGB32);
        image.fill(Qt::red);
        QBuffer png;
        QVERIFY(png.open(QIODevice::WriteOnly));
        QVERIFY(image.save(&png, "PNG"));
        [board clearContents];
        QVERIFY([board setData:png.data().toNSData() forType:NSPasteboardTypePNG]);
        clipboard->read([&](const QMimeData *m) {
            QVERIFY(m);
            QCOMPARE(m->data("image/png"), png.data());
        });
        // TIFF is decoded away from the UI thread and handed to Clipboard as a QImage for compression.
        // Four distinct corner colours catch flips and channel swaps independently.
        QImage gradient(20, 10, QImage::Format_RGB32);
        for (int y = 0; y < gradient.height(); ++y)
            for (int x = 0; x < gradient.width(); ++x)
                gradient.setPixelColor(x, y, y < 5 ? (x < 10 ? QColor(Qt::red) : QColor(Qt::green)) : (x < 10 ? QColor(Qt::blue) : QColor(Qt::yellow)));
        QBuffer gradientPng;
        QVERIFY(gradientPng.open(QIODevice::WriteOnly));
        QVERIFY(gradient.save(&gradientPng, "PNG"));
        NSBitmapImageRep *source = [NSBitmapImageRep imageRepWithData:gradientPng.data().toNSData()];
        NSData *tiff = [source representationUsingType:NSBitmapImageFileTypeTIFF properties:@{}];
        QVERIFY(tiff.length > 0);
        [board clearContents];
        QVERIFY([board setData:tiff forType:NSPasteboardTypeTIFF]);
        bool gotImage = false;
        QImage decoded;
        clipboard->read([&](const QMimeData *m) {
            gotImage = true;
            if (m && m->hasImage()) decoded = qvariant_cast<QImage>(m->imageData());
        });
        QTRY_VERIFY_WITH_TIMEOUT(gotImage, 5000);
        QVERIFY(gotImage);
        QCOMPARE(decoded.size(), QSize(20, 10));
        const auto topLeft = decoded.pixelColor(2, 2), topRight = decoded.pixelColor(17, 2);
        const auto bottomLeft = decoded.pixelColor(2, 7), bottomRight = decoded.pixelColor(17, 7);
        QVERIFY(topLeft.red() > 200 && topLeft.green() < 60 && topLeft.blue() < 60);
        QVERIFY(topRight.green() > 200 && topRight.red() < 60 && topRight.blue() < 60);
        QVERIFY(bottomLeft.blue() > 200 && bottomLeft.red() < 70 && bottomLeft.green() < 70);
        QVERIFY(bottomRight.red() > 200 && bottomRight.green() > 200 && bottomRight.blue() < 80);
        clipboard->set(Clipboard::toMime({false, {{"png", png.data()}}}));
        QCOMPARE(QByteArray::fromNSData([board dataForType:NSPasteboardTypePNG]), png.data());
        const auto paths = QStringList{"/prueba/archivo uno", "/prueba/ñ"};
        clipboard->set(Clipboard::toMime({}, paths));
        QCOMPARE(board.pasteboardItems.count, 2u);
        [board clearContents];
        [board writeObjects:@[[NSURL fileURLWithPath:@"/prueba/archivo uno"], [NSURL fileURLWithPath:@"/prueba/ñ"]]];
        QStringList pathsRead;
        // macOS can decompose ñ into n and a combining tilde.
        clipboard->read([&](const QMimeData *m) { if (m) for (auto u : m->urls()) pathsRead << u.toLocalFile().normalized(QString::NormalizationForm_C); });
        QCOMPARE(pathsRead, paths);
    }

    void home_data()
    {
        QTest::addColumn<QString>("language");
        QTest::newRow("en") << QString("en");
        for (const char *code : Language::All) QTest::newRow(code) << QString::fromLatin1(code);
    }

    void home()
    {
        QFETCH(QString, language);
        const QLocale prevLocale;
        Language::apply(language);
        const auto removeTranslator = qScopeGuard([prevLocale] { delete qApp->findChild<QTranslator *>(); QLocale::setDefault(prevLocale); });
        QTemporaryDir d;
        Identity self(d.path());
        self.m_name = language == "es" ? "Mac del estudio" : "Studio Mac";
        QString error;
        QVERIFY(self.prepare(&error));
        Network net(&self);
        Session::Parts parts;
        parts.camera = [] { return std::unique_ptr<Camera>{}; };
        Window window(&self, &net, parts);
        window.m_queryPermissions = [] { return Window::MacPermissions{false, false}; };
        window.show();
        QVERIFY(window.m_camCombo->isVisible());
        QCOMPARE(window.m_camCombo->currentText(), Window::tr("System default"));
        QPushButton *permissions = nullptr;
        const QString name = Window::tr("Mac permissions");
        if (language == "es") QCOMPARE(name, QStringLiteral("Permisos del Mac"));
        if (language != "en") QVERIFY(name != "Mac permissions");
        for (auto *b : window.findChildren<QPushButton *>()) if (b->text() == name) permissions = b;
        QVERIFY(permissions && permissions->isVisible());
        auto *bar = window.findChild<QMenuBar *>();
        QVERIFY(bar && !window.m_checkNow && !window.m_autoCheck);
        if (QGuiApplication::platformName() == "cocoa") QVERIFY(bar->isNativeMenuBar());
        QAction *access = nullptr, *about = nullptr;
        for (auto *action : bar->findChildren<QAction *>()) {
            if (action->text() == name) access = action;
            if (action->menuRole() == QAction::AboutRole) about = action;
        }
        QVERIFY(access && access->isEnabled() && about);
        const auto dir = qEnvironmentVariable("PONTELLA_SCREENSHOTS");
        if (!dir.isEmpty()) window.grab().save(dir + "/mac-home-" + language + ".png");
        access->trigger();
        QPointer<QDialog> dialog = window.findChild<QDialog *>("macPermissions");
        QVERIFY(dialog && dialog->isVisible());
        QTest::qWait(50);
        const auto shot = dialog->grab();
        if (!dir.isEmpty()) shot.save(dir + "/mac-permissions-" + language + ".png");
        QCOMPARE(shot.toImage().pixelColor(8, 8), colors().bg);
        for (auto *l : dialog->findChildren<QLabel *>())
            QVERIFY2(l->height() >= l->heightForWidth(l->width()), qPrintable(l->text()));
        auto buttons = dialog->findChildren<QPushButton *>();
        QCOMPARE(buttons.size(), 3);
        std::sort(buttons.begin(), buttons.end(), [](const auto *a, const auto *b) { return a->y() < b->y(); });
        QVERIFY(buttons[1]->y() - (buttons[0]->y() + buttons[0]->height()) >= 8);
        dialog->reject();
        QTRY_VERIFY(!dialog);
        permissions->click();
        dialog = window.findChild<QDialog *>("macPermissions");
        QVERIFY(dialog && dialog->isVisible());
        dialog->reject();
        QTRY_VERIFY(!dialog);
        about->trigger();
        auto *info = window.findChild<QMessageBox *>();
        QVERIFY(info && info->text().contains(PONTELLA_VERSION) && !info->iconPixmap().isNull());
        info->accept();
    }
};

QTEST_MAIN(MacTests)
#include "mac.moc"
