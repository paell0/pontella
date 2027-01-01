#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#include "target.h"
#include "mac.h"
#include "clipboard.h"
#include "layout.h"
#include "keys.h"
#include "video.h"
#include <QGuiApplication>
#include <QMetaMethod>
#include <QTimer>
#include <cmath>

bool Mac::canControl() { return CGPreflightPostEventAccess(); }
bool Mac::canRecord() { return CGPreflightScreenCaptureAccess(); }
void Mac::requestControl()
{
    if (!canControl() && !CGRequestPostEventAccess())
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility"]];
}
void Mac::requestRecording()
{
    if (!canRecord() && !CGRequestScreenCaptureAccess())
        [NSWorkspace.sharedWorkspace openURL:[NSURL URLWithString:@"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"]];
}

static bool screenUnavailable(CGDirectDisplayID display)
{
    if (CGDisplayIsAsleep(display)) return true;
    CFDictionaryRef session = CGSessionCopyCurrentDictionary();
    if (!session) return false;
    const void *locked = CFDictionaryGetValue(session, CFSTR("CGSSessionScreenIsLocked"));
    const bool result = locked && CFGetTypeID(locked) == CFBooleanGetTypeID() && CFBooleanGetValue(static_cast<CFBooleanRef>(locked));
    CFRelease(session);
    return result;
}

static void discardFrame(CVPixelBufferRef &last, bool &pending)
{
    if (last) {
        CVPixelBufferRelease(last);
        last = nullptr;
    }
    pending = false;
}

// Serialize access to the encoder and the last frame. An idle display may only emit one.
@interface PontellaStream : NSObject <SCStreamOutput, SCStreamDelegate> {
    Mac::VideoEncoder _encoder;
    CVPixelBufferRef _last;
    bool _watching, _paused, _pending, _keyframe, _retryScheduled;
}
@property(strong) dispatch_queue_t queue;
@property(strong) SCStream *stream;
@property CGDirectDisplayID displayID;
@property(copy) void (^frame)(bool, QByteArray);
@property(copy) void (^systemAudio)(QByteArray);
@property(copy) void (^fail)(QString);
- (void)startVideo:(bool)on;
- (void)setPaused:(bool)on;
- (void)sendFrame;
- (void)scheduleRetry;
- (void)close;
@end

@implementation PontellaStream
- (void)dealloc { if (_last) CVPixelBufferRelease(_last); }
- (void)close
{
    SCStream *s = self.stream;
    self.stream = nil;
    [self startVideo:false];
    [s removeStreamOutput:self type:SCStreamOutputTypeScreen error:nil];
    if (self.systemAudio) [s removeStreamOutput:self type:SCStreamOutputTypeAudio error:nil];
    [s stopCaptureWithCompletionHandler:nil];
}
- (void)sendFrame
{
    if (_paused || !_watching || !_last) return;
    if (screenUnavailable(self.displayID)) {
        discardFrame(_last, _pending);
        _watching = false;
        self.fail(Target::tr("The Mac is locked or asleep. Unlock it and try again."));
        return;
    }
    const bool keyframe = _keyframe;
    bool error = false;
    auto t = _encoder.encode(_last, keyframe, &error);
    if (!t.data.isEmpty()) {
        if (keyframe && !t.keyframe) {
            [self scheduleRetry];
            return;
        }
        _pending = false;
        if (t.keyframe) _keyframe = false;
        self.frame(t.keyframe, std::move(t.data));
    } else if (error) {
        _pending = false;
        _watching = false;
        self.fail(Target::tr("Could not encode the display. Try a lower resolution."));
    } else {
        // Encoder dropped this frame: keep _pending and any requested keyframe until one is actually sent.
        [self scheduleRetry];
    }
}
- (void)scheduleRetry
{
    if (_retryScheduled || _paused || !_watching || !_pending || !_last) return;
    _retryScheduled = true;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_MSEC), self.queue, ^{
        self->_retryScheduled = false;
        if (self->_paused || !self->_watching || !self->_pending || !self->_last) return;
        [self sendFrame];
    });
}
- (void)startVideo:(bool)on
{
    dispatch_async(self.queue, ^{
        self->_watching = on;
        if (on) {
            self->_keyframe = true;
            self->_pending = self->_last != nullptr;
            [self sendFrame];
        }
    });
}
- (void)setPaused:(bool)on
{
    dispatch_async(self.queue, ^{
        self->_paused = on;
        // Resending a large keyframe on every resume can cause an endless pause loop.
        if (!on && self->_pending) [self sendFrame];
    });
}
- (void)stream:(SCStream *)s didStopWithError:(NSError *)error
{
    self.fail(QString::fromNSString(error.localizedDescription));
}
- (void)stream:(SCStream *)s didOutputSampleBuffer:(CMSampleBufferRef)b ofType:(SCStreamOutputType)type
{
    if (!CMSampleBufferIsValid(b) || !CMSampleBufferDataIsReady(b)) return;
    if (type == SCStreamOutputTypeAudio && self.systemAudio) {
        auto d = Mac::audio(b);
        if (!d.isEmpty()) self.systemAudio(std::move(d));
        return;
    }
    if (type != SCStreamOutputTypeScreen) return;
    NSArray *a = (__bridge NSArray *)CMSampleBufferGetSampleAttachmentsArray(b, false);
    if (a.count) {
        const auto status = [a.firstObject[SCStreamFrameInfoStatus] integerValue];
        if (status == SCFrameStatusBlank || status == SCFrameStatusSuspended || status == SCFrameStatusStopped) {
            discardFrame(_last, _pending);
            if (screenUnavailable(self.displayID)) {
                _watching = false;
                self.fail(Target::tr("The Mac is locked or asleep. Unlock it and try again."));
            }
            return;
        }
        if (status != SCFrameStatusComplete && status != SCFrameStatusStarted) return;
    }
    auto *p = CMSampleBufferGetImageBuffer(b);
    if (!p) return;
    if (_last) CVPixelBufferRelease(_last);
    _last = CVPixelBufferRetain(p);
    _pending = true;
    [self sendFrame];
}
@end

namespace {
CGEventFlags modifier(int c)
{
    switch (c) {
    case 29: case 97: return kCGEventFlagMaskControl;
    case 42: case 54: return kCGEventFlagMaskShift;
    case 56: case 100: return kCGEventFlagMaskAlternate;
    case 125: case 126: return kCGEventFlagMaskCommand;
    default: return 0;
    }
}

class MacTarget final : public Target
{
public:
    using CursorQuery = std::function<QPointF()>;
    explicit MacTarget(std::function<void(CGEventRef)> collect = {}, CursorQuery cursor = {})
        : m_collect(std::move(collect)), m_cursor(std::move(cursor))
    {
        m_repeat.setTimerType(Qt::PreciseTimer);
        connect(&m_repeat, &QTimer::timeout, this, [this] {
            if (m_here && m_keys.contains(m_lastKey)) {
                press(m_lastKey, true, true);
                m_repeat.setInterval(qMax(10, qRound(NSEvent.keyRepeatInterval * 1000)));
            } else m_repeat.stop();
        });
        connect(&m_watchdog, &QTimer::timeout, this, [this] {
            if (m_ready && !geometry()) Q_EMIT lost(Target::tr("A display was disconnected. Please reconnect."));
        });
    }
    ~MacTarget() override { close(); }
    bool hasPermission() override { return Mac::canRecord() && Mac::canControl(); }
    ClipboardBackend *clipboardBackend() override { return m_clipboard.get(); }
    bool open(const QList<Monitor> &l, QString *error) override
    {
        close();
        if (l.isEmpty() || l.size() > Monitor::Max) { *error = Target::tr("Displays are missing."); return false; }
        if (!hasPermission()) {
            *error = Target::tr("In Mac permissions, allow Screen Recording and Accessibility for Pontella. Quit and reopen the app.");
            return false;
        }
        m_lifetime = std::make_shared<int>(0);
        for (const auto &m : l) {
            if (m.w < 320 || m.h < 320 || m.w > 8192 || m.h > 8192) {
                *error = Target::tr("macOS could not create that display. Choose Mirror or lower the resolution.");
                close();
                return false;
            }
            auto p = m.name.isEmpty() ? Mac::createVirtual(int(m_displays.size()), m)
                                       : Mac::Display{m.name.toUInt(), QSize(m.w, m.h), {}};
            if (!p.id) {
                *error = Target::tr("macOS could not create that display. Choose Mirror or lower the resolution.");
                close();
                return false;
            }
            m_displays << p;
            // The peer’s layout may differ from the one macOS chose for virtual displays.
            QRectF r(m.x, m.y, m.w, m.h);
            if (std::any_of(m_bounds.cbegin(), m_bounds.cend(), [&](const QRectF &a) { return r.intersects(a); })) {
                QRectF bounds;
                for (const auto &a : std::as_const(m_bounds)) bounds |= a;
                r.moveTopLeft(bounds.topRight());
            }
            m_bounds << r;
        }
        m_awake = Mac::keepAwake();
        m_clipboard = Mac::clipboard();
        queryDisplays(0);
        m_watchdog.start(1500);
        QTimer::singleShot(18000, this, [this, lifetime = std::weak_ptr(m_lifetime)] {
            if (lifetime.expired() || m_first) return;
            if (std::any_of(m_displays.cbegin(), m_displays.cend(), [](const auto &d) { return screenUnavailable(d.id); }))
                Q_EMIT lost(Target::tr("The Mac is locked or asleep. Unlock it and try again."));
            else
                Q_EMIT lost(Target::tr("No video received from macOS. Check Screen Recording access."));
        });
        return true;
    }
    void close() override
    {
        m_lifetime.reset();
        m_watchdog.stop();
        setControl(false);
        m_here = m_pointer = m_ready = m_first = false;
        for (auto &s : m_streams) { [s close]; s = nil; }
        m_watching.fill(false);
        m_displays.clear();
        m_rects.clear();
        m_bounds.clear();
        m_awake.reset();
        m_clipboard.reset();
    }
    void startVideo(int n) override
    {
        if (n < 0 || n >= m_displays.size()) return;
        m_watching[n] = true;
        [m_streams[n] startVideo:true];
    }
    void stopVideo(int n) override
    {
        if (n < 0 || n >= m_displays.size()) return;
        m_watching[n] = false;
        [m_streams[n] startVideo:false];
    }
    void setPaused(int n, bool on) override
    {
        if (n >= 0 && n < m_displays.size()) [m_streams[n] setPaused:on];
    }

    void setControl(bool here) override { setRemoteInput(here, true); }
    void setRemoteInput(bool here, bool mouse) override
    {
        if (!here) releaseAll();
        const bool wasHere = std::exchange(m_here, here);
        const bool moving = std::exchange(m_pointer, here && mouse);
        if (m_pointer && !moving && m_ready) {
            // Sync only if the physical pointer is over a shared display, or place it on arrival.
            if (syncPointer() || !wasHere) movePointer(0, 0);
        } else if (!here && moving && m_ready && !m_collect) {
            // Move the pointer back only if it is still on a virtual display.
            if (auto ev = CGEventCreate(nullptr)) {
                const auto p = CGEventGetLocation(ev);
                CFRelease(ev);
                for (const auto &m : std::as_const(m_displays))
                    if (m.virtualDisplay && CGRectContainsPoint(CGDisplayBounds(m.id), p)) {
                        const auto r = CGDisplayBounds(CGMainDisplayID());
                        CGWarpMouseCursorPosition(CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r)));
                        break;
                    }
            }
        }
    }

    void movePointer(int dx, int dy) override
    {
        if (!m_pointer || !m_ready) return;
        m_pos = PointerFence::clamp(m_bounds, m_pos, m_pos + QPointF(dx, dy), &m_index);
        const auto &r = m_rects[m_index];
        const auto &size = m_bounds[m_index];
        const QPointF d(dx * r.width()/size.width(), dy * r.height()/size.height());
        const int c = m_buttons.isEmpty() ? -1 : m_buttons.last() - 0x110;
        const auto type = c < 0 ? kCGEventMouseMoved : c == 0 ? kCGEventLeftMouseDragged :
                          c == 1 ? kCGEventRightMouseDragged : kCGEventOtherMouseDragged;
        auto ev = CGEventCreateMouseEvent(nullptr, type, point(), CGMouseButton(std::max(c, 0)));
        if (!ev) return;
        CGEventSetIntegerValueField(ev, kCGMouseEventDeltaX, qRound(d.x()));
        CGEventSetIntegerValueField(ev, kCGMouseEventDeltaY, qRound(d.y()));
        post(ev);
    }
    void mouseButton(quint16 code, bool on) override
    {
        if (!m_pointer || !m_ready || code < 0x110 || code > 0x117) return;
        const int c = code - 0x110;
        if (m_buttons.contains(code) == on) return;
        if (on) {
            m_buttons << code;
            const auto now = CFAbsoluteTimeGetCurrent();
            m_clicks = m_lastButton == c && now - m_lastClick <= NSEvent.doubleClickInterval &&
                      (m_pos - m_previous).manhattanLength() < 5 ? m_clicks + 1 : 1;
            m_lastClick = now;
            m_previous = m_pos;
            m_lastButton = c;
        } else m_buttons.removeAll(code);
        const auto type = c == 0 ? (on ? kCGEventLeftMouseDown : kCGEventLeftMouseUp)
                        : c == 1 ? (on ? kCGEventRightMouseDown : kCGEventRightMouseUp)
                                 : (on ? kCGEventOtherMouseDown : kCGEventOtherMouseUp);
        auto ev = CGEventCreateMouseEvent(nullptr, type, point(), CGMouseButton(c));
        if (!ev) return;
        CGEventSetIntegerValueField(ev, kCGMouseEventClickState, m_clicks);
        post(ev);
    }
    void mouseWheel(int v, int h) override
    {
        if (!m_pointer || !m_ready) return;
        m_wheel += QPointF(-h / 3., v / 3.);
        const QPoint p = m_wheel.toPoint();
        m_wheel -= p;
        if (p.isNull()) return;
        // Wheel events have no position: bring the pointer back before scrolling the owner's own screen.
        const auto at = cursorPosition();
        const bool shared = std::any_of(m_rects.cbegin(), m_rects.cend(), [&](const QRectF &r) {
            return at.x() >= r.left() && at.x() < r.right() && at.y() >= r.top() && at.y() < r.bottom();
        });
        if (!shared) movePointer(0, 0);
        post(CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitPixel, 2, p.y(), p.x()));
    }
    void keyEvent(quint16 c, bool on) override
    {
        if (!m_ready || !m_here || Mac::macKey(c) < 0 || m_keys.contains(c) == on) return;
        if (on) m_keys << c; else m_keys.removeAll(c);
        press(c, on, false);
        if (on && !modifier(c) && c != 58 && !(flags() & kCGEventFlagMaskCommand)) {
            m_lastKey = c;
            m_repeat.start(qMax(100, qRound(1000 * NSEvent.keyRepeatDelay)));
        } else if (c == m_lastKey || on) m_repeat.stop();
    }

private:
    CGPoint point() const { return Mac::toPoints(m_pos, m_bounds[m_index], m_rects[m_index]).toCGPoint(); }
    QPointF cursorPosition() const
    {
        if (m_cursor) return m_cursor();
        if (auto ev = CGEventCreate(nullptr)) {
            const auto p = QPointF::fromCGPoint(CGEventGetLocation(ev));
            CFRelease(ev);
            return p;
        }
        return {};
    }
    // Control can return after the Mac's owner moved the pointer. Continue from that display position.
    bool syncPointer()
    {
        if (m_bounds.isEmpty() || m_rects.size() != m_bounds.size()) return false;
        const QPointF actual = cursorPosition();
        for (int i = 0; i < m_rects.size(); ++i) {
            const auto &r = m_rects[i];
            const auto &b = m_bounds[i];
            if (actual.x() < r.left() || actual.x() >= r.right() || actual.y() < r.top() || actual.y() >= r.bottom()) continue;
            m_index = i;
            m_pos = QPointF(b.x() + (actual.x() - r.x()) * b.width() / r.width(),
                            b.y() + (actual.y() - r.y()) * b.height() / r.height());
            return true;
        }
        return false;
    }
    CGEventFlags flags() const
    {
        CGEventFlags f = 0;
        for (auto c : m_keys) f |= modifier(c);
        return f;
    }
    void post(CGEventRef ev)
    {
        if (!ev) return;
        // Keep Caps Lock and the key-specific keypad/function flags; replace only remote modifiers.
        constexpr CGEventFlags modifiers = kCGEventFlagMaskControl | kCGEventFlagMaskShift |
            kCGEventFlagMaskAlternate | kCGEventFlagMaskCommand;
        CGEventSetFlags(ev, (CGEventGetFlags(ev) & ~modifiers) | flags());
        if (m_collect) m_collect(ev);
        else CGEventPost(kCGSessionEventTap, ev);
        CFRelease(ev);
    }
    void press(quint16 c, bool on, bool repeat)
    {
        auto ev = CGEventCreateKeyboardEvent(nullptr, CGKeyCode(Mac::macKey(c, KBGetLayoutType(LMGetKbdType()) == kKeyboardISO)), on);
        if (!ev) return;
        if (repeat) CGEventSetIntegerValueField(ev, kCGKeyboardEventAutorepeat, 1);
        post(ev);
    }
    void releaseAll()
    {
        m_repeat.stop();
        // Release keys in reverse order, e.g. A before Shift.
        const auto keys = m_keys;
        const auto buttons = m_buttons;
        for (auto i = keys.crbegin(); i != keys.crend(); ++i) keyEvent(*i, false);
        for (auto c : buttons) mouseButton(c, false);
        m_wheel = {};
        m_lastButton = -1;
    }

    bool geometry()
    {
        QList<QRectF> rects;
        for (const auto &p : m_displays) {
            if (!CGDisplayIsActive(p.id) || (p.virtualDisplay && (CGDisplayIsMain(p.id) || CGDisplayIsInMirrorSet(p.id)))) return false;
            const auto r = CGDisplayBounds(p.id);
            if (r.size.width <= 1 || r.size.height <= 1) return false;
            // Virtual displays are created without HiDPI. Wait for the requested mode
            // before starting capture or mapping pointer coordinates.
            if (p.virtualDisplay && (r.size.width != p.pixels.width() || r.size.height != p.pixels.height())) return false;
            rects << QRectF(r.origin.x, r.origin.y, r.size.width, r.size.height);
        }
        if (m_rects != rects) {
            m_rects = rects;
            if (!syncPointer()) {
                m_index = 0;
                m_pos = m_bounds.first().center();
            }
        }
        return true;
    }

    void queryDisplays(int attempt)
    {
        // Wait for newly created displays. Falling back to the main display could expose a different desktop.
        std::weak_ptr lifetime(m_lifetime);
        [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:YES
            completionHandler:^(SCShareableContent *content, NSError *error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (lifetime.expired()) return;
                if (error) { Q_EMIT lost(QString::fromNSString(error.localizedDescription)); return; }
                QHash<quint32, SCDisplay *> found;
                for (SCDisplay *d in content.displays) found.insert(d.displayID, d);
                if (!geometry() || std::any_of(m_displays.cbegin(), m_displays.cend(), [&](const auto &p) { return !found.contains(p.id); })) {
                    if (attempt < 25) QTimer::singleShot(200, this, [this, lifetime, attempt] {
                        if (!lifetime.expired()) queryDisplays(attempt + 1);
                    });
                    else Q_EMIT lost(Target::tr("The requested display is unavailable. Try mirroring."));
                    return;
                }
                m_ready = true;
                for (int i = 0; i < m_displays.size(); ++i)
                    if (!start(i, found.value(m_displays[i].id))) return;
            });
        }];
    }

    bool start(int n, SCDisplay *screen)
    {
        std::weak_ptr lifetime(m_lifetime);
        auto *f = [PontellaStream new];
        m_streams[n] = f;
        f.displayID = screen.displayID;
        f.queue = dispatch_queue_create("Pontella.display", DISPATCH_QUEUE_SERIAL);
        f.fail = ^(QString error) {
            dispatch_async(dispatch_get_main_queue(), ^{ if (!lifetime.expired()) Q_EMIT lost(error); });
        };
        f.frame = ^(bool keyframe, QByteArray d) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (lifetime.expired() || !m_watching[n]) return;
                if (!n) m_first = true;
                Q_EMIT packet(n, keyframe, d);
            });
        };
        SCStreamConfiguration *cfg = [SCStreamConfiguration new];
        cfg.width = m_displays[n].pixels.width() & ~1;
        cfg.height = m_displays[n].pixels.height() & ~1;
        cfg.showsCursor = YES;
        cfg.minimumFrameInterval = CMTimeMake(1, 60);
        cfg.queueDepth = 5;
        cfg.pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
        cfg.colorMatrix = kCGDisplayStreamYCbCrMatrix_ITU_R_601_4;
        cfg.colorSpaceName = kCGColorSpaceSRGB;
        // Tests without an audio receiver must not capture system sound.
        if (!n && isSignalConnected(QMetaMethod::fromSignal(&Target::systemAudio))) {
            cfg.capturesAudio = YES;
            cfg.sampleRate = 48000;
            cfg.channelCount = 2;
            cfg.excludesCurrentProcessAudio = YES;
            f.systemAudio = ^(QByteArray d) {
                dispatch_async(dispatch_get_main_queue(), ^{ if (!lifetime.expired()) Q_EMIT systemAudio(d); });
            };
        }
        SCContentFilter *filter = [[SCContentFilter alloc] initWithDisplay:screen excludingWindows:@[]];
        f.stream = [[SCStream alloc] initWithFilter:filter configuration:cfg delegate:f];
        NSError *e = nil;
        if (![f.stream addStreamOutput:f type:SCStreamOutputTypeScreen sampleHandlerQueue:f.queue error:&e]) {
            f.fail(QString::fromNSString(e.localizedDescription));
            return false;
        }
        if (f.systemAudio && ![f.stream addStreamOutput:f type:SCStreamOutputTypeAudio sampleHandlerQueue:f.queue error:&e]) {
            f.fail(QString::fromNSString(e.localizedDescription));
            return false;
        }
        [f startVideo:m_watching[n]];
        auto *s = f.stream;
        [s startCaptureWithCompletionHandler:^(NSError *error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                // The user can disconnect while macOS is starting capture.
                if (lifetime.expired()) {
                    if (!error) [s stopCaptureWithCompletionHandler:nil];
                } else if (error) f.fail(QString::fromNSString(error.localizedDescription));
            });
        }];
        return true;
    }

    std::shared_ptr<int> m_lifetime;
    std::shared_ptr<void> m_awake;
    std::unique_ptr<ClipboardBackend> m_clipboard;
    QList<Mac::Display> m_displays;
    QList<QRectF> m_rects, m_bounds;
    PontellaStream *m_streams[Monitor::Max] = {};
    std::array<bool, Monitor::Max> m_watching{};
    std::function<void(CGEventRef)> m_collect;
    CursorQuery m_cursor;
    bool m_here = false, m_pointer = false, m_ready = false, m_first = false;
    QPointF m_pos, m_wheel, m_previous;
    int m_index = 0, m_clicks = 0, m_lastButton = -1;
    CFAbsoluteTime m_lastClick = 0;
    QList<quint16> m_keys, m_buttons;
    quint16 m_lastKey = 0;
    QTimer m_repeat, m_watchdog;
};
}

bool Target::available() { return QGuiApplication::platformName() == "cocoa"; }
std::unique_ptr<Target> Target::create(const QString &) { return std::make_unique<MacTarget>(); }
std::unique_ptr<Target> Mac::targetWithoutInput(std::function<void(CGEventRef)> collect, std::function<QPointF()> cursor)
{
    if (!collect) collect = [](CGEventRef) {};
    return std::make_unique<MacTarget>(std::move(collect), std::move(cursor));
}
