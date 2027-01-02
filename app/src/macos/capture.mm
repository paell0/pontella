#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <IOKit/hidsystem/IOLLEvent.h>
#import <IOKit/pwr_mgt/IOPMLib.h>
#include "mac.h"
#include "input.h"
#include "capture.h"
#include "clipboard.h"
#include "local_input.h"
#include "keys.h"
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWindow>
#include <cmath>

quint32 Mac::displayId(QScreen *s)
{
    const auto *c = s->nativeInterface<QNativeInterface::QCocoaScreen>();
    return c ? [c->nativeScreen().deviceDescription[@"NSScreenNumber"] unsignedIntValue] : 0;
}

void Mac::cover(QWindow *v)
{
    NSWindow *w = ((__bridge NSView *)reinterpret_cast<void *>(v->winId())).window;
    w.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary;
    w.acceptsMouseMovedEvents = YES;
    w.level = NSMainMenuWindowLevel + 1;
}

std::shared_ptr<void> Mac::keepAwake()
{
    IOPMAssertionID a;
    if (IOPMAssertionCreateWithName(kIOPMAssertionTypePreventUserIdleDisplaySleep,
        kIOPMAssertionLevelOn, CFSTR("Pontella"), &a) != kIOReturnSuccess) return {};
    return std::shared_ptr<void>(nullptr, [a](void *) { IOPMAssertionRelease(a); });
}

// Place displays relative to their neighbours, including an intermediate Retina display.
QList<Monitor> Mac::arrange(const QList<Output> &l)
{
    QList<Monitor> r;
    if (l.isEmpty()) return r;
    for (const auto &s : l) r << Monitor{0, 0, s.pixels.width(), s.pixels.height(), QString::number(s.id)};
    QList<int> placed{0};
    int rightEdge = r[0].w;
    while (placed.size() < l.size()) {
        int next = -1, shared = 0;
        QPoint pos;
        for (int i = 1; i < l.size(); ++i) {
            if (placed.contains(i)) continue;
            if (next < 0) { next = i; pos = {rightEdge, 0}; } // keep an isolated display reachable
            const auto &b = l[i].points;
            for (const int j : std::as_const(placed)) {
                const auto &a = l[j].points;
                const auto &m = r[j];
                const int x = qMin(a.right(), b.right()) - qMax(a.left(), b.left()) + 1;
                const int y = qMin(a.bottom(), b.bottom()) - qMax(a.top(), b.top()) + 1;
                // Align the shared edge, even across different scales.
                const auto offset = [](int d, int pa, int pb, int la, int lb) {
                    if (!d) return 0;
                    if (d + lb == la) return pa - pb;
                    return qRound(d * (d < 0 ? double(pb)/lb : double(pa)/la));
                };
                if (!x && y > shared) {
                    shared = y;
                    next = i;
                    pos = {m.x + (b.x() > a.x() ? m.w : -r[i].w),
                           m.y + offset(b.y() - a.y(), m.h, r[i].h, a.height(), b.height())};
                } else if (!y && x > shared) {
                    shared = x;
                    next = i;
                    pos = {m.x + offset(b.x() - a.x(), m.w, r[i].w, a.width(), b.width()),
                           m.y + (b.y() > a.y() ? m.h : -r[i].h)};
                }
            }
        }
        r[next].x = pos.x();
        r[next].y = pos.y();
        rightEdge = qMax(rightEdge, pos.x() + r[next].w);
        placed << next;
    }
    return r;
}

QPointF Mac::toPoints(QPointF position, const QRectF &pixels, const QRectF &points)
{
    const auto p = position - pixels.topLeft();
    return points.topLeft() + QPointF(std::clamp(p.x() * points.width() / pixels.width(), 0., points.width() - 1),
                                     std::clamp(p.y() * points.height() / pixels.height(), 0., points.height() - 1));
}

QList<Monitor> Capture::monitors()
{
    QList<Mac::Output> outputs;
    for (QScreen *s : QGuiApplication::screens()) {
        const auto id = Mac::displayId(s);
        if (!id || !CGDisplayIsActive(id) || CGDisplayMirrorsDisplay(id) || s->name().startsWith("Pontella-")) continue;
        const auto r = CGDisplayBounds(id);
        if (CGRectIsEmpty(r)) continue;
        const auto points = QRectF::fromCGRect(r).toRect();
        const QSize p = points.size() * s->devicePixelRatio();
        if (p.width() < 320 || p.height() < 320 || p.width() > 8192 || p.height() > 8192) continue;
        Mac::Output m{id, points, p};
        if (s == QGuiApplication::primaryScreen()) outputs.prepend(m); else outputs << m;
    }
    return Mac::arrange(outputs.first(qMin(qsizetype(Monitor::Max), outputs.size())));
}

static bool isPressed(quint16 code, NSUInteger f, bool before)
{
    // Keyboards without side-specific flags only report which modifier changed.
    const auto pressedSide = [f, before](NSUInteger side, NSUInteger opposite, NSUInteger shared) {
        if (f & (side | opposite)) return bool(f & side);
        return bool(f & shared) && !before;
    };
    switch (code) {
    case 29:  return pressedSide(NX_DEVICELCTLKEYMASK, NX_DEVICERCTLKEYMASK, NSEventModifierFlagControl);
    case 97:  return pressedSide(NX_DEVICERCTLKEYMASK, NX_DEVICELCTLKEYMASK, NSEventModifierFlagControl);
    case 42:  return pressedSide(NX_DEVICELSHIFTKEYMASK, NX_DEVICERSHIFTKEYMASK, NSEventModifierFlagShift);
    case 54:  return pressedSide(NX_DEVICERSHIFTKEYMASK, NX_DEVICELSHIFTKEYMASK, NSEventModifierFlagShift);
    case 56:  return pressedSide(NX_DEVICELALTKEYMASK, NX_DEVICERALTKEYMASK, NSEventModifierFlagOption);
    case 100: return pressedSide(NX_DEVICERALTKEYMASK, NX_DEVICELALTKEYMASK, NSEventModifierFlagOption);
    case 125: return pressedSide(NX_DEVICELCMDKEYMASK, NX_DEVICERCMDKEYMASK, NSEventModifierFlagCommand);
    case 126: return pressedSide(NX_DEVICERCMDKEYMASK, NX_DEVICELCMDKEYMASK, NSEventModifierFlagCommand);
    default: return false;
    }
}

void Mac::Input::releaseAll()
{
    // End a Shift-drag before releasing Shift.
    while (!m_pressed.isEmpty()) {
        const auto c = m_pressed.takeLast();
        if (c >= 0x110) Q_EMIT m_capture.mouseButton(c, false);
        else Q_EMIT m_capture.keyEvent(c, false);
    }
    m_remainder = {};
}

bool Mac::Input::process(NSEvent *e, double scale)
{
    switch (e.type) {
    case NSEventTypeKeyDown: case NSEventTypeKeyUp: case NSEventTypeFlagsChanged: {
        if (e.keyCode >= Mac::keys.size()) return false;
        const auto c = Mac::keys[Mac::isoCode(e.keyCode, KBGetLayoutType(LMGetKbdType()) == kKeyboardISO)];
        if (!c) return false;
        // The receiver repeats keys. Ignore repeats started before switching.
        if (e.type == NSEventTypeKeyDown && e.isARepeat) return true;
        const auto f = e.modifierFlags;
        const bool before = m_pressed.contains(c);
        const bool on = e.type == NSEventTypeFlagsChanged ? isPressed(c, f, before) : e.type == NSEventTypeKeyDown;
        const bool bothCtrl = ((f & NX_DEVICELCTLKEYMASK) && (f & NX_DEVICERCTLKEYMASK)) ||
                             (c == 29 && m_pressed.contains(97)) || (c == 97 && m_pressed.contains(29));
        if (on && Mac::isShortcut(f & NSEventModifierFlagControl, f & NSEventModifierFlagOption, bothCtrl, c)) {
            m_capture.switchControl(false);
        } else if (c == 58) {
            Q_EMIT m_capture.keyEvent(c, true);
            Q_EMIT m_capture.keyEvent(c, false);
        } else if (on != before) {
            if (on) m_pressed.append(c); else m_pressed.removeOne(c);
            Q_EMIT m_capture.keyEvent(c, on);
        }
        return true;
    }
    case NSEventTypeMouseMoved: case NSEventTypeLeftMouseDragged:
    case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged: {
        m_remainder += QPointF(e.deltaX, e.deltaY) * scale;
        const QPoint p = m_remainder.toPoint();
        m_remainder -= p;
        if (!p.isNull()) Q_EMIT m_capture.mouseMoved(p.x(), p.y());
        return true;
    }
    case NSEventTypeLeftMouseDown: case NSEventTypeLeftMouseUp: case NSEventTypeRightMouseDown:
    case NSEventTypeRightMouseUp: case NSEventTypeOtherMouseDown: case NSEventTypeOtherMouseUp: {
        if (e.buttonNumber < 0 || e.buttonNumber > 7) return false;
        const quint16 c = 0x110 + e.buttonNumber;
        const bool on = e.type == NSEventTypeLeftMouseDown || e.type == NSEventTypeRightMouseDown || e.type == NSEventTypeOtherMouseDown;
        if (on == m_pressed.contains(c)) return true;
        if (on) m_pressed.append(c); else m_pressed.removeOne(c);
        Q_EMIT m_capture.mouseButton(c, on);
        return true;
    }
    case NSEventTypeScrollWheel: {
        const double k = e.hasPreciseScrollingDeltas ? 3.0 : 120.0;
        Q_EMIT m_capture.mouseWheel(qRound(e.scrollingDeltaY * k), -qRound(e.scrollingDeltaX * k));
        return true;
    }
    default: return false;
    }
}

// Only intercept input in a focused display window of this app.
class MacCapture final : public Capture
{
public:
    MacCapture()
    {
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
            if (s != Qt::ApplicationActive) switchControl(false);
        });
        connect(qGuiApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow *v) {
            if (v && !m_windows.contains(v)) switchControl(false);
            if (!v && m_events) QTimer::singleShot(0, this, [this] {
                if (m_events && !inFront()) switchControl(false);
            });
        });
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { switchControl(false); });
    }
    ~MacCapture() override { stop(); }
    ClipboardBackend *clipboardBackend() override { return m_clipboard.get(); }
    void setWindows(const QList<QWindow *> &v) override { m_windows = v; }
    bool start(const Monitor &m) override
    {
        if (!m.name.toUInt() || !CGDisplayIsActive(m.name.toUInt())) return false;
        m_display = m.name.toUInt();
        m_awake = Mac::keepAwake();
        return true;
    }
    void stop() override
    {
        releaseAll();
        m_awake.reset();
    }
    void switchControl(bool remote) override
    {
        if (m_remote == remote) return;
        if (!remote) {
            releaseAll();
            Q_EMIT controlChanged(false);
            return;
        }
        if (m_windows.isEmpty() || !CGDisplayIsActive(m_display)) return;
        m_remote = true;
        Q_EMIT controlChanged(true);
        if (!m_remote) return;
        // An incoming request may arrive in the background. Wait for focus before grabbing input.
        QTimer::singleShot(150, this, [this] {
            if (!m_remote || m_events) return;
            if (!inFront() || !CGDisplayIsActive(m_display)) { switchControl(false); return; }
            const auto r = CGDisplayBounds(m_display);
            m_scale = m_windows.front()->devicePixelRatio();
            m_savedPos = QCursor::pos();
            m_events = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskAny handler:^NSEvent *(NSEvent *e) {
                if (!m_remote || !inFront()) return e;
                return m_input.process(e, m_scale) ? nil : e;
            }];
            if (!m_events) { switchControl(false); return; }
            [NSCursor hide];
            if (CGWarpMouseCursorPosition(CGPointMake(CGRectGetMidX(r), CGRectGetMidY(r))) != kCGErrorSuccess ||
                CGAssociateMouseAndMouseCursorPosition(false) != kCGErrorSuccess) {
                switchControl(false);
                return;
            }
            m_detached = true;
        });
    }
private:
    bool inFront() const { return NSApp.active && m_windows.contains(QGuiApplication::focusWindow()); }
    void releaseAll()
    {
        m_remote = false;
        if (m_events) {
            [NSEvent removeMonitor:m_events];
            m_events = nil;
            if (std::exchange(m_detached, false)) CGAssociateMouseAndMouseCursorPosition(true);
            [NSCursor unhide];
            if (NSApp.active) QCursor::setPos(m_savedPos);
        }
        m_input.releaseAll();
    }
    id m_events = nil;
    bool m_remote = false, m_detached = false;
    CGDirectDisplayID m_display = 0;
    QList<QWindow *> m_windows;
    Mac::Input m_input{*this};
    QPoint m_savedPos;
    double m_scale = 1;
    std::shared_ptr<void> m_awake;
    std::unique_ptr<ClipboardBackend> m_clipboard = Mac::clipboard();
};

bool Capture::available() { return QGuiApplication::platformName() == "cocoa"; }
bool Capture::supportsBothCtrl() { return false; }
std::unique_ptr<Capture> Capture::create() { return std::make_unique<MacCapture>(); }

// Count physical HID events only. Remote input is posted later at the session tap.
class MacLocalInput final : public LocalInput
{
public:
    MacLocalInput()
    {
        connect(&m_poll, &QTimer::timeout, this, [this] {
            const auto current = counter();
            if (std::exchange(m_previous, current) != current) Q_EMIT used();
        });
        m_poll.start(40);
    }
private:
    static quint32 counter() { return CGEventSourceCounterForEventType(kCGEventSourceStateHIDSystemState, kCGAnyInputEventType); }
    quint32 m_previous = counter();
    QTimer m_poll;
};
std::unique_ptr<LocalInput> LocalInput::create() { return std::make_unique<MacLocalInput>(); }
