// Lending side on Linux with Wayland. No app can grab keyboard and mouse from outside, so it is done from
// the windows covering the monitors: the pointer is locked and desktop shortcuts are inhibited.
// Keys aren't visible from this side; to switch to the other peer with both Ctrl keys we use pontella-dosctrl (../install-system.sh).
#include "capture.h"
#include "clipboard.h"
#include "local_input.h"
#include "target_linux.h"
#include "wl-constraints.h"
#include "wl-outputs.h"
#include "wl-relative.h"
#include "wl-shortcuts.h"
#include <QElapsedTimer>
#include <QExposeEvent>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QProcess>
#include <QScreen>
#include <QSet>
#include <QTimer>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <wayland-client.h>
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
#include <qpa/qplatformnativeinterface.h>
#endif

namespace {
wl_display *waylandDisplay()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
    if (!QGuiApplication::platformName().startsWith("wayland")) return nullptr;
    return static_cast<wl_display *>(QGuiApplication::platformNativeInterface()->nativeResourceForIntegration("wl_display"));
#else
    auto *n = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return n ? n->display() : nullptr;
#endif
}
wl_surface *waylandSurface(QWindow *w)
{
    if (!w->handle()) return nullptr;
#if QT_VERSION < QT_VERSION_CHECK(6, 5, 0)
    return static_cast<wl_surface *>(QGuiApplication::platformNativeInterface()->nativeResourceForWindow("surface", w)); // winId() is just a sequence number
#else
    return reinterpret_cast<wl_surface *>(w->winId());
#endif
}

class WaylandCapture : public Capture
{
public:
    WaylandCapture()
    {
        m_focusTimer.setSingleShot(true);
        m_focusTimer.setInterval(400);
        // Session locked or a prompt popped up in front: return control
        connect(&m_focusTimer, &QTimer::timeout, this, [this] { if (m_remote && !m_windows.contains(QGuiApplication::focusWindow())) switchControl(false); });
    }
    ~WaylandCapture() override { stop(); }
    void setWindows(const QList<QWindow *> &l) override { m_windows = l; }
    ClipboardBackend *clipboardBackend() override
    {
        if (!m_clip) {
#ifdef PONTELLA_HYPRLAND
            if (hasHyprland()) m_clip = createHyprClipboard();
            else
#endif
            if (hasGnome()) m_clip = createGnomeClipboard();
        }
        return m_clip.get();
    }

    bool start(const Monitor &) override
    {
        auto *d = waylandDisplay();
        if (!d || m_running) return false;
        static const wl_registry_listener regListener = {[](void *y, wl_registry *r, uint32_t id, const char *i, uint32_t) {
            auto *t = static_cast<WaylandCapture *>(y);
            const auto bind = [&](auto *&slot, const wl_interface &iface, uint32_t v) { if (!slot && !std::strcmp(i, iface.name)) slot = static_cast<std::remove_reference_t<decltype(slot)>>(wl_registry_bind(r, id, &iface, v)); };
            bind(t->m_seat, wl_seat_interface, 1);
            bind(t->m_constraints, zwp_pointer_constraints_v1_interface, 1);
            bind(t->m_relativeMgr, zwp_relative_pointer_manager_v1_interface, 1);
            bind(t->m_shortcutMgr, zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1);
        }, [](void *, wl_registry *, uint32_t) {}};
        if (!m_seat) {
            auto *r = wl_display_get_registry(d);
            wl_registry_add_listener(r, &regListener, this);
            wl_display_roundtrip(d);
            wl_registry_destroy(r);
        }
        if (!m_seat || !m_constraints || !m_relativeMgr) return false;
        if (!m_shortcutMgr) qWarning("capture: this desktop keeps its own shortcuts");
        m_pointer = wl_seat_get_pointer(m_seat);
        m_relPointer = zwp_relative_pointer_manager_v1_get_relative_pointer(m_relativeMgr, m_pointer);
        static const zwp_relative_pointer_v1_listener relListener = {[](void *y, zwp_relative_pointer_v1 *, uint32_t, uint32_t, wl_fixed_t dx, wl_fixed_t dy, wl_fixed_t, wl_fixed_t) { static_cast<WaylandCapture *>(y)->onMotion(wl_fixed_to_double(dx), wl_fixed_to_double(dy)); }};
        zwp_relative_pointer_v1_add_listener(m_relPointer, &relListener, this);
        qApp->installEventFilter(this);
        m_running = true;
        connect(&m_ctrlProc, &QProcess::readyReadStandardOutput, this, [this] {
            m_ctrlProc.readAllStandardOutput();
            // When returning, the same keys arrive via both paths
            if (!m_remote && m_switchClock.elapsed() > 500) switchControl(true);
        });
        if (supportsBothCtrl()) m_ctrlProc.start(bothCtrlPath(), QStringList());
        return true;
    }
    void stop() override
    {
        if (!std::exchange(m_running, false)) return;
        qApp->removeEventFilter(this);
        m_focusTimer.stop();
        releaseGrabs();
        m_remote = false;
        m_keys.clear();
        m_buttons.clear();
        zwp_relative_pointer_v1_destroy(m_relPointer);
        wl_pointer_destroy(m_pointer);
        m_ctrlProc.disconnect(this);
        m_ctrlProc.closeWriteChannel();
        if (m_ctrlProc.state() != QProcess::NotRunning && !m_ctrlProc.waitForFinished(500)) m_ctrlProc.kill();
        m_clip.reset();
    }
    void switchControl(bool remote) override
    {
        if (!m_running || m_remote == remote) return;
        m_switchClock.start();
        m_leftCtrl = m_rightCtrl = false;
        if (!remote) { // don't leave anything held down on the other peer
            flushMotion();
            for (const auto c : std::exchange(m_keys, {})) Q_EMIT keyEvent(c, false);
            for (const auto c : std::exchange(m_buttons, {})) Q_EMIT mouseButton(c, false);
            releaseGrabs(); // before the windows hide
        }
        m_remote = remote;
        if (remote) m_focusTimer.start(focusWait(3000)); else m_focusTimer.stop();
        Q_EMIT controlChanged(remote);
    }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        auto *w = qobject_cast<QWindow *>(o);
        if (!m_remote || !w || !m_windows.contains(w)) return false;
        switch (e->type()) {
        case QEvent::Expose: if (w->isExposed()) grabWindow(w); return false;
        case QEvent::FocusIn: m_focusTimer.stop(); m_answered = m_answered || m_lostFocus; return false;
        case QEvent::FocusOut: m_focusTimer.start(focusWait(400)); m_lostFocus = true; return false;
        case QEvent::ShortcutOverride: return true;
        case QEvent::KeyPress: case QEvent::KeyRelease: {
            const auto *k = static_cast<QKeyEvent *>(e);
            const bool pressed = e->type() == QEvent::KeyPress;
            if (k->isAutoRepeat() || k->nativeScanCode() < 9) return true; // key repeat is handled by the other peer
            const auto c = quint16(k->nativeScanCode() - 8); // physical position: the layout is set by the other peer
            if (c == 29) m_leftCtrl = pressed;
            if (c == 97) m_rightCtrl = pressed;
            flushMotion();
            if (pressed && m_leftCtrl && m_rightCtrl && (c == 29 || c == 97)) { QMetaObject::invokeMethod(this, [this] { switchControl(false); }, Qt::QueuedConnection); return true; }
            if (pressed == m_keys.contains(c)) return true;
            if (pressed) m_keys << c; else m_keys.remove(c);
            Q_EMIT keyEvent(c, pressed);
            return true;
        }
        case QEvent::MouseButtonPress: case QEvent::MouseButtonRelease: case QEvent::MouseButtonDblClick: {
            const bool pressed = e->type() != QEvent::MouseButtonRelease;
            quint16 b = 0;
            switch (static_cast<QMouseEvent *>(e)->button()) {
            case Qt::LeftButton: b = 272; break;
            case Qt::RightButton: b = 273; break;
            case Qt::MiddleButton: b = 274; break;
            case Qt::ExtraButton1: b = 275; break;
            case Qt::ExtraButton2: b = 276; break;
            default: return true;
            }
            if (pressed == m_buttons.contains(b)) return true;
            flushMotion();
            if (pressed) m_buttons << b; else m_buttons.remove(b);
            Q_EMIT mouseButton(b, pressed);
            return true;
        }
        case QEvent::Wheel: {
            const auto p = static_cast<QWheelEvent *>(e)->angleDelta();
            flushMotion();
            if (!p.isNull()) Q_EMIT mouseWheel(p.y(), -p.x());
            return true;
        }
        default: return false;
        }
    }

private:
    struct Grab { zwp_locked_pointer_v1 *pointer = nullptr; zwp_keyboard_shortcuts_inhibitor_v1 *shortcuts = nullptr; };
    // First time GNOME asks whether shortcuts can be inhibited, and meanwhile the windows lose focus
    int focusWait(int ms) const { return m_shortcutMgr && !m_answered ? 60000 : ms; }
    void grabWindow(QWindow *w)
    {
        auto *s = waylandSurface(w);
        if (!s || m_grabs.contains(w)) return;
        Grab g;
        g.pointer = zwp_pointer_constraints_v1_lock_pointer(m_constraints, s, m_pointer, nullptr, ZWP_POINTER_CONSTRAINTS_V1_LIFETIME_PERSISTENT);
        if (m_shortcutMgr) g.shortcuts = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(m_shortcutMgr, s, m_seat);
        static const zwp_keyboard_shortcuts_inhibitor_v1_listener listener = {[](void *y, zwp_keyboard_shortcuts_inhibitor_v1 *) { static_cast<WaylandCapture *>(y)->m_answered = true; }, [](void *, zwp_keyboard_shortcuts_inhibitor_v1 *) {}};
        if (g.shortcuts) zwp_keyboard_shortcuts_inhibitor_v1_add_listener(g.shortcuts, &listener, this);
        m_grabs[w] = g;
        wl_display_flush(waylandDisplay());
    }
    void releaseGrabs()
    {
        for (const auto &g : std::exchange(m_grabs, {})) {
            if (g.pointer) zwp_locked_pointer_v1_destroy(g.pointer);
            if (g.shortcuts) zwp_keyboard_shortcuts_inhibitor_v1_destroy(g.shortcuts);
        }
        if (auto *d = waylandDisplay()) wl_display_flush(d);
    }
    // A gaming mouse sends a thousand reports per second: coalesce consecutive ones without losing sub-pixel fractions
    void onMotion(double dx, double dy)
    {
        if (!m_remote || !m_windows.contains(QGuiApplication::focusWindow())) return;
        m_dx += dx;
        m_dy += dy;
        if (!std::exchange(m_posted, true)) QMetaObject::invokeMethod(this, [this] { m_posted = false; flushMotion(); }, Qt::QueuedConnection);
    }
    void flushMotion()
    {
        const double x = std::trunc(m_dx), y = std::trunc(m_dy);
        m_dx -= x;
        m_dy -= y;
        if (x || y) Q_EMIT mouseMoved(int(x), int(y));
    }

    QList<QWindow *> m_windows;
    QHash<QWindow *, Grab> m_grabs;
    std::unique_ptr<ClipboardBackend> m_clip;
    wl_seat *m_seat = nullptr;
    zwp_pointer_constraints_v1 *m_constraints = nullptr;
    zwp_relative_pointer_manager_v1 *m_relativeMgr = nullptr;
    zwp_keyboard_shortcuts_inhibit_manager_v1 *m_shortcutMgr = nullptr;
    wl_pointer *m_pointer = nullptr;
    zwp_relative_pointer_v1 *m_relPointer = nullptr;
    QProcess m_ctrlProc;
    QTimer m_focusTimer;
    QElapsedTimer m_switchClock;
    QSet<quint16> m_keys, m_buttons;
    double m_dx = 0, m_dy = 0;
    bool m_running = false, m_remote = false, m_posted = false, m_leftCtrl = false, m_rightCtrl = false, m_answered = false, m_lostFocus = false;
};

struct FrameCallback { void (*fn)(void *); void *ctx; };
struct Output {
    wl_output *out = nullptr;
    zxdg_output_v1 *xdg = nullptr;
    QString name;
    int w = 0, h = 0, transform = 0;
    QRect rect; // in desktop coordinates, already scaled
};
}

// On our own connection: Qt doesn't report true pixels when scaling is fractional
QList<Monitor> Capture::monitors()
{
    if (!available()) return {};
    struct State { std::vector<std::unique_ptr<Output>> list; zxdg_output_manager_v1 *mgr = nullptr; } st;
    auto *d = wl_display_connect(nullptr);
    if (!d) return {};
    static const wl_registry_listener regListener = {[](void *y, wl_registry *r, uint32_t id, const char *i, uint32_t v) {
        auto *st = static_cast<State *>(y);
        if (!std::strcmp(i, wl_output_interface.name) && v >= 2) { auto &s = st->list.emplace_back(new Output); s->out = static_cast<wl_output *>(wl_registry_bind(r, id, &wl_output_interface, std::min(v, 4u))); }
        if (!std::strcmp(i, zxdg_output_manager_v1_interface.name)) st->mgr = static_cast<zxdg_output_manager_v1 *>(wl_registry_bind(r, id, &zxdg_output_manager_v1_interface, std::min(v, 3u)));
    }, [](void *, wl_registry *, uint32_t) {}};
    static const wl_output_listener outListener = {
        [](void *y, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t tr) { static_cast<Output *>(y)->transform = tr; },
        [](void *y, wl_output *, uint32_t f, int32_t w, int32_t h, int32_t) { if (f & WL_OUTPUT_MODE_CURRENT) { static_cast<Output *>(y)->w = w; static_cast<Output *>(y)->h = h; } },
        [](void *, wl_output *) {}, [](void *, wl_output *, int32_t) {},
        [](void *y, wl_output *, const char *n) { static_cast<Output *>(y)->name = QString::fromUtf8(n); }, [](void *, wl_output *, const char *) {}};
    static const zxdg_output_v1_listener xdgListener = {
        [](void *y, zxdg_output_v1 *, int32_t a, int32_t b) { static_cast<Output *>(y)->rect.moveTo(a, b); }, [](void *y, zxdg_output_v1 *, int32_t a, int32_t b) { static_cast<Output *>(y)->rect.setSize({a, b}); },
        [](void *, zxdg_output_v1 *) {}, [](void *, zxdg_output_v1 *, const char *) {}, [](void *, zxdg_output_v1 *, const char *) {}};
    auto *r = wl_display_get_registry(d);
    wl_registry_add_listener(r, &regListener, &st);
    wl_display_roundtrip(d);
    for (auto &s : st.list) {
        wl_output_add_listener(s->out, &outListener, s.get());
        if (st.mgr) { s->xdg = zxdg_output_manager_v1_get_xdg_output(st.mgr, s->out); zxdg_output_v1_add_listener(s->xdg, &xdgListener, s.get()); }
    }
    wl_display_roundtrip(d);
    wl_display_roundtrip(d);
    wl_display_disconnect(d);

    QString primary = hasGnome() ? gnomePrimaryMonitor() : QString();
    if (primary.isEmpty() && qGuiApp->primaryScreen()) primary = qGuiApp->primaryScreen()->name();
    std::erase_if(st.list, [](const auto &s) { return s->w < 320 || s->h < 320 || s->rect.isEmpty(); });
    for (auto &s : st.list) if (s->transform % 2) std::swap(s->w, s->h);
    std::stable_sort(st.list.begin(), st.list.end(), [&](const auto &a, const auto &b) { return (a->name == primary) > (b->name == primary); });
    QList<Monitor> l;
    bool uniformScale = true;
    for (const auto &s : st.list) {
        if (l.size() == Monitor::Max) break;
        const double k = double(s->w) / s->rect.width(), k0 = double(st.list[0]->w) / st.list[0]->rect.width();
        uniformScale = uniformScale && std::abs(k - k0) < .01;
        l << Monitor{int(std::lround((s->rect.x() - st.list[0]->rect.x()) * k0)), int(std::lround((s->rect.y() - st.list[0]->rect.y()) * k0)), s->w, s->h, s->name};
    }
    // Different scales would leave gaps or overlap: line them up in a row in their existing order
    if (!uniformScale) {
        QList<int> order;
        for (int i = 0; i < l.size(); ++i) order << i;
        std::sort(order.begin(), order.end(), [&](int a, int b) { return st.list[size_t(a)]->rect.x() < st.list[size_t(b)]->rect.x(); });
        int x = 0;
        for (const int i : order) { l[i].x = x; l[i].y = 0; x += l[i].w; }
        const int shift = l[0].x;
        for (auto &m : l) m.x -= shift;
    }
    return l;
}

// Paint only when the compositor asks: with the screen off it won't return frames, and waiting would hang Pontella
wl_callback *requestWaylandFrame(QWindow *w, void (*fn)(void *), void *ctx)
{
    auto *s = waylandDisplay() ? waylandSurface(w) : nullptr;
    if (!s) return nullptr;
    static const wl_callback_listener listener = {[](void *y, wl_callback *, uint32_t) { auto *a = static_cast<FrameCallback *>(y); a->fn(a->ctx); }};
    auto *c = wl_surface_frame(s);
    wl_callback_add_listener(c, &listener, new FrameCallback{fn, ctx});
    return c;
}
void releaseWaylandFrame(wl_callback *c)
{
    if (!c) return;
    delete static_cast<FrameCallback *>(wl_callback_get_user_data(c));
    wl_callback_destroy(c);
}

bool Capture::supportsBothCtrl() { return !bothCtrlPath().isEmpty(); }
bool Capture::available() { return waylandDisplay(); }
std::unique_ptr<Capture> Capture::create() { return std::make_unique<WaylandCapture>(); }
