// Windows using another computer's monitors. Monitors are created by a driver (virtual_displays_win.*); here we arrange them,
// send their video and drive keyboard and mouse. Does not reach elevated windows or the lock screen.
#include "keys_win.h"
#include "layout.h"
#include "target.h"
#include "video_win.h"
#include "virtual_displays_win.h"
#include <QRect>
#include <QTimer>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {
struct LocalDisplay { QString name, id; QRect rect; bool primary; };

// Monitors currently forming the desktop. "id" stays stable when others are unplugged; the name does not
QList<LocalDisplay> activeDisplays()
{
    QList<LocalDisplay> l;
    DISPLAY_DEVICEW d{};
    d.cb = sizeof d;
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &d, 0); ++i) {
        DEVMODEW m{};
        m.dmSize = sizeof m;
        if (!(d.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) || !EnumDisplaySettingsExW(d.DeviceName, ENUM_CURRENT_SETTINGS, &m, 0)) continue;
        DISPLAY_DEVICEW n{};
        n.cb = sizeof n;
        EnumDisplayDevicesW(d.DeviceName, 0, &n, EDD_GET_DEVICE_INTERFACE_NAME);
        l << LocalDisplay{QString::fromWCharArray(d.DeviceName), QString::fromWCharArray(n.DeviceID), QRect(m.dmPosition.x, m.dmPosition.y, int(m.dmPelsWidth), int(m.dmPelsHeight)), bool(d.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)};
    }
    return l;
}

class WinTarget : public Target
{
    Q_OBJECT
public:
    explicit WinTarget(const QString &dir) : m_layouts(dir)
    {
        m_arrangeTimer.setInterval(250);
        connect(&m_arrangeTimer, &QTimer::timeout, this, [this] { arrange(); });
        m_fenceTimer.setInterval(2000); // in case they move or change resolution
        connect(&m_fenceTimer, &QTimer::timeout, this, [this] { updateFence(); });
        m_repeatTimer.setTimerType(Qt::PreciseTimer);
        connect(&m_repeatTimer, &QTimer::timeout, this, [this] {
            DWORD v = 31;
            SystemParametersInfoW(SPI_GETKEYBOARDSPEED, 0, &v, 0);
            m_repeatTimer.setInterval(int(1000 / (2.5 + std::min<DWORD>(v, 31) * 27.5 / 31)));
            sendKey(m_lastKey, true);
        });
    }
    ~WinTarget() override { close(); }
    bool hasPermission() override { return true; } // mirroring needs nothing; creating displays requires the service

    bool open(const QList<Monitor> &l, QString *error) override
    {
        close();
        QList<Monitor> toCreate;
        for (const auto &m : l) if (m.name.isEmpty()) toCreate << m;
        m_mirrorCount = l.size() - toCreate.size();
        if (m_mirrorCount < l.size()) m_virtuals = VirtualDisplays::create();
        if (m_mirrorCount < l.size() && (!m_virtuals || !m_virtuals->request(toCreate, error))) { m_virtuals.reset(); if (error->isEmpty()) *error = tr("The virtual display driver is missing. Reinstall Pontella, or choose Mirror."); return false; }
        for (const auto &m : l) m_slots.emplace_back(new Slot{m, m.name, nullptr, false});
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
        m_here = m_arranged = false;
        m_fence.clear();
        if (m_mirrorCount) m_fenceTimer.start();
        m_attempts = 0;
        m_arrangeTimer.start();
        return true;
    }
    void close() override
    {
        if (m_slots.empty()) return;
        saveLayout();
        m_arrangeTimer.stop();
        m_fenceTimer.stop();
        m_repeatTimer.stop();
        for (const auto c : std::exchange(m_keys, {})) sendKey(c, false);
        for (const auto c : std::exchange(m_buttons, {})) sendButton(c, false);
        if (std::exchange(m_here, false)) centerPointer();
        m_slots.clear();
        m_virtuals.reset();
        SetThreadExecutionState(ES_CONTINUOUS);
    }
    void startVideo(int n) override { if (auto *p = slot(n)) { p->active = true; if (p->video) p->video->setActive(true); } }
    void stopVideo(int n) override { if (auto *p = slot(n)) { p->active = false; if (p->video) p->video->setActive(false); } }
    void setPaused(int n, bool on) override { if (auto *p = slot(n); p && p->video) p->video->setPaused(on); }
    void setCompatibleEncode(bool on) override { m_baseline = on; }

    void movePointer(int dx, int dy) override
    {
        if (!m_arranged) return;
        POINT p;
        if (GetCursorPos(&p)) moveTo(p.x + dx, p.y + dy); // pointer speed was already applied by the other computer
    }
    void mouseButton(quint16 c, bool pressed) override { if (m_slots.empty()) return; m_buttons.removeAll(c); if (pressed) m_buttons << c; sendButton(c, pressed); }
    void mouseWheel(int v, int h) override
    {
        if (m_slots.empty()) return;
        INPUT i{};
        i.type = INPUT_MOUSE;
        i.mi.dwFlags = MOUSEEVENTF_WHEEL;
        i.mi.mouseData = DWORD(v);
        if (v) SendInput(1, &i, sizeof i);
        i.mi.dwFlags = MOUSEEVENTF_HWHEEL;
        i.mi.mouseData = DWORD(h);
        if (h) SendInput(1, &i, sizeof i);
    }
    void keyEvent(quint16 c, bool pressed) override
    {
        if (m_slots.empty()) return;
        m_keys.removeAll(c);
        if (pressed) m_keys << c;
        sendKey(c, pressed);
        // Windows does not auto-repeat keys injected by a program
        static const QList<quint16> noRepeat{29, 97, 42, 54, 56, 100, 125, 126, 58, 69, 70, 99, 119, 113, 163, 164, 165, 166};
        if (pressed && !noRepeat.contains(c)) {
            DWORD delay = 1;
            SystemParametersInfoW(SPI_GETKEYBOARDDELAY, 0, &delay, 0);
            m_lastKey = c;
            m_repeatTimer.start(int(250 * (std::min<DWORD>(delay, 3) + 1)));
        } else if (pressed || c == m_lastKey) m_repeatTimer.stop();
    }
    void setControl(bool here) override
    {
        if (m_slots.empty() || m_here == here) return;
        m_here = here;
        if (!here) m_repeatTimer.stop();
        centerPointer();
    }

private:
    struct Slot { Monitor mon; QString name; std::unique_ptr<WinVideo> video; bool active; };
    Slot *slot(int n) { return n >= 0 && n < int(m_slots.size()) ? m_slots[size_t(n)].get() : nullptr; }
    QString layoutSig() const { QList<Monitor> l; for (const auto &p : m_slots) l << p->mon; return Layouts::signature(l); }

    void moveTo(LONG x, LONG y)
    {
        const LONG vx = GetSystemMetrics(SM_XVIRTUALSCREEN), vy = GetSystemMetrics(SM_YVIRTUALSCREEN), w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        // Where there is no monitor, clamp to the nearest edge
        const HMONITOR q = MonitorFromPoint({x, y}, MONITOR_DEFAULTTONEAREST);
        MONITORINFO i{};
        i.cbSize = sizeof i;
        if (GetMonitorInfoW(q, &i)) { x = std::clamp(x, i.rcMonitor.left, i.rcMonitor.right - 1); y = std::clamp(y, i.rcMonitor.top, i.rcMonitor.bottom - 1); }
        if (!m_fence.isEmpty()) { // some monitors aren't shown on the other computer: the pointer would get lost there
            POINT p{x, y};
            GetCursorPos(&p);
            int which;
            const auto r = PointerFence::clamp(m_fence, QPointF(p.x, p.y), QPointF(x, y), &which);
            x = LONG(r.x());
            y = LONG(r.y());
        }
        INPUT e{};
        e.type = INPUT_MOUSE;
        e.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        // 0 to 65535 across the whole desktop; half-pixel lands on the exact pixel
        e.mi.dx = LONG(((x - vx) * 65536LL + 32768) / std::max(1L, w));
        e.mi.dy = LONG(((y - vy) * 65536LL + 32768) / std::max(1L, h));
        SendInput(1, &e, sizeof e);
    }
    static void sendButton(quint16 c, bool pressed)
    {
        INPUT i{};
        i.type = INPUT_MOUSE;
        // evdev reports which physical button was pressed; Windows expects primary, and swaps it for left-handed users
        const bool swapped = GetSystemMetrics(SM_SWAPBUTTON);
        if (swapped && (c == 272 || c == 273)) c = quint16(545 - c);
        switch (c) {
        case 272: i.mi.dwFlags = pressed ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
        case 273: i.mi.dwFlags = pressed ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
        case 274: i.mi.dwFlags = pressed ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
        case 275: case 276: i.mi.dwFlags = pressed ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP; i.mi.mouseData = c == 275 ? XBUTTON1 : XBUTTON2; break;
        default: return;
        }
        SendInput(1, &i, sizeof i);
    }
    static void sendKey(quint16 c, bool pressed)
    {
        const auto t = fromEvdev(c);
        if (!t.vk && !t.scan) return;
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = t.vk;
        i.ki.wScan = t.vk ? WORD(MapVirtualKeyW(t.vk, MAPVK_VK_TO_VSC)) : t.scan;
        i.ki.dwFlags = (t.vk ? 0 : KEYEVENTF_SCANCODE) | (t.ext ? KEYEVENTF_EXTENDEDKEY : 0) | (pressed ? 0 : KEYEVENTF_KEYUP);
        SendInput(1, &i, sizeof i);
    }
    // On arrival, to the peer's primary monitor; on leaving, to a local one where it's visible
    void centerPointer()
    {
        if (!m_arranged) return;
        for (const auto &p : activeDisplays()) if (m_here || m_mirrorCount ? p.name == m_slots[0]->name : p.primary) { const auto c = p.rect.center(); moveTo(c.x(), c.y()); }
    }

    // As arranged on the desk, to the right of local ones aligned with the bottom edge; or where the user left them
    void arrange()
    {
        if (m_mirrorCount == qsizetype(m_slots.size())) { onArranged(); return; }
        const auto n = m_virtuals->names();
        if (n.size() != qsizetype(m_slots.size()) - m_mirrorCount) {
            if (++m_attempts > 120) { m_arrangeTimer.stop(); Q_EMIT lost(tr("Windows did not create the displays.")); }
            return;
        }
        for (qsizetype i = 0; i < n.size(); ++i) m_slots[size_t(i + m_mirrorCount)]->name = n[i];
        const auto now = activeDisplays();
        QRect localBounds, peerBounds;
        QRect mirrorRect;
        QList<QRect> allLocal;
        QList<Monitor> requested;
        QHash<QString, QPoint> pos;
        for (const auto &p : now) if (!n.contains(p.name)) { allLocal << p.rect; if (p.name == m_slots[0]->name) mirrorRect = p.rect; localBounds |= p.rect; pos[p.name] = p.rect.topLeft(); }
        for (const auto &p : m_slots) peerBounds |= QRect(p->mon.x, p->mon.y, p->mon.w, p->mon.h);
        for (const auto &p : m_slots) requested << p->mon;
        const auto beside = m_mirrorCount ? Layouts::placeBeside(requested, mirrorRect, allLocal) : QList<QPoint>();
        const auto saved = m_layouts.get(layoutSig());
        for (size_t i = size_t(m_mirrorCount); i < m_slots.size(); ++i) {
            const auto &m = m_slots[i]->mon;
            const auto q = saved[QString::number(i)].toObject();
            pos[m_slots[i]->name] = q.isEmpty() && m_mirrorCount ? beside[qsizetype(i) - m_mirrorCount] : q.isEmpty() ? QPoint(localBounds.right() + 1 + m.x - peerBounds.left(), localBounds.bottom() + 1 - m_slots[0]->mon.h + m.y) : QPoint(q["x"].toInt(), q["y"].toInt());
        }
        bool ok = true;
        for (const auto &p : m_slots) {
            if (!p->mon.name.isEmpty()) continue; // this computer's own aren't touched
            const auto w = reinterpret_cast<const wchar_t *>(p->name.utf16());
            DEVMODEW m{}, e{};
            m.dmSize = e.dmSize = sizeof m;
            m.dmFields = DM_POSITION | DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY | DM_DISPLAYORIENTATION;
            m.dmPosition = {pos[p->name].x(), pos[p->name].y()};
            m.dmPelsWidth = DWORD(p->mon.w);
            m.dmPelsHeight = DWORD(p->mon.h);
            m.dmBitsPerPel = 32;
            for (DWORD i = 0; EnumDisplaySettingsExW(w, i, &e, 0); ++i) if (e.dmPelsWidth == m.dmPelsWidth && e.dmPelsHeight == m.dmPelsHeight) m.dmDisplayFrequency = std::max(m.dmDisplayFrequency, std::min(e.dmDisplayFrequency, DWORD(120)));
            const auto r = m.dmDisplayFrequency ? ChangeDisplaySettingsExW(w, &m, nullptr, CDS_UPDATEREGISTRY | CDS_NORESET, nullptr) : DISP_CHANGE_BADMODE;
            if (r != DISP_CHANGE_SUCCESSFUL) { ok = false; if (m_attempts == 20) qWarning("displays: Windows won't set %s to %dx%d (%ld)", qPrintable(p->name), p->mon.w, p->mon.h, r); }
        }
        if (!ok || ChangeDisplaySettingsExW(nullptr, nullptr, nullptr, 0, nullptr) != DISP_CHANGE_SUCCESSFUL) {
            if (++m_attempts > 120) { m_arrangeTimer.stop(); Q_EMIT lost(tr("Windows won't let the displays be arranged.")); }
            return;
        }
        onArranged();
    }
    void updateFence()
    {
        if (!m_arranged) return;
        m_fence.clear();
        const auto now = activeDisplays();
        if (m_mirrorCount && now.size() > qsizetype(m_slots.size())) for (const auto &p : m_slots) for (const auto &q : now) if (q.name == p->name) m_fence << QRectF(q.rect);
    }
    void onArranged()
    {
        m_arrangeTimer.stop();
        m_arranged = true;
        updateFence();
        for (size_t i = 0; i < m_slots.size(); ++i) {
            auto &p = *m_slots[i];
            p.video = std::make_unique<WinVideo>(p.name, p.mon.name.isEmpty() ? QSize(p.mon.w, p.mon.h) : QSize(), m_baseline);
            connect(p.video.get(), &WinVideo::packet, this, [this, k = int(i)](bool c, const QByteArray &d) { Q_EMIT packet(k, c, d); });
            connect(p.video.get(), &WinVideo::pointer, this, [this](int x, int y, bool vis) { Q_EMIT cursor(x, y, vis); });
            if (p.active) p.video->setActive(true);
        }
        centerPointer();
    }
    void saveLayout()
    {
        if (!std::exchange(m_arranged, false) || m_mirrorCount == qsizetype(m_slots.size())) return;
        QJsonObject o;
        const auto now = activeDisplays();
        for (size_t i = size_t(m_mirrorCount); i < m_slots.size(); ++i) for (const auto &p : now) if (p.name == m_slots[i]->name) o[QString::number(i)] = QJsonObject{{"x", p.rect.x()}, {"y", p.rect.y()}};
        if (o.size() == qsizetype(m_slots.size()) - m_mirrorCount) m_layouts.save(layoutSig(), o);
    }

    const Layouts m_layouts;
    std::unique_ptr<VirtualDisplays> m_virtuals;
    std::vector<std::unique_ptr<Slot>> m_slots;
    QList<quint16> m_keys, m_buttons;
    QTimer m_arrangeTimer, m_repeatTimer, m_fenceTimer;
    quint16 m_lastKey = 0;
    qsizetype m_mirrorCount = 0; // how many are mirrors; they go first
    QList<QRectF> m_fence;
    int m_attempts = 0;
    bool m_here = false, m_arranged = false, m_baseline = false;
};
}

bool Target::available() { return true; }
std::unique_ptr<Target> Target::create(const QString &dir) { return std::make_unique<WinTarget>(dir); }
#include "target_win.moc"
