#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QRect>
#include <algorithm>
#include <cmath>

// What appears on lent monitors. Mixed: primary mirrors the peer's screen and the rest extend it
enum class Mode { Extend, Mirror, Mixed };

// Sacred prefix of virtual outputs created by Pontella. Cleanup depends on it: never reuse it for
// anything else and only remove outputs whose names start with it
inline const QString kOutputPrefix = QStringLiteral("Pontella-");
inline bool isPontellaOutput(const QString &name) { return name.startsWith(kOutputPrefix); }

// Logical Hyprland/output geometry: divide by scale first, then swap axes for odd transforms
inline QSize logicalMonitorSize(int width, int height, double scale, int transform)
{
    if (scale <= 0) scale = 1;
    QSize s(int(std::lround(width / scale)), int(std::lround(height / scale)));
    if (transform & 1) s.transpose();
    return s;
}

// In real pixels, with the primary at 0,0 and first in the list.
// In the list passed to Target, named ones already exist and are mirrored; unnamed ones are created
struct Monitor {
    int x = 0, y = 0, w = 0, h = 0;
    QString name = {}; // what this computer calls it; not sent
    bool operator==(const Monitor &) const = default;
    static constexpr int Max = 4;
    static QJsonArray toJson(const QList<Monitor> &l)
    {
        QJsonArray a;
        for (const auto &m : l) a << QJsonObject{{"x", m.x}, {"y", m.y}, {"w", m.w}, {"h", m.h}};
        return a;
    }
    // From the peer: empty list if invalid
    static QList<Monitor> fromJson(const QJsonArray &a)
    {
        QList<Monitor> l;
        for (const auto &v : a) {
            const auto o = v.toObject();
            const Monitor m{o["x"].toInt(), o["y"].toInt(), o["w"].toInt(), o["h"].toInt()};
            if (l.size() == Max || m.w < 320 || m.h < 320 || m.w > 8192 || m.h > 8192 || qAbs(m.x) > 32768 || qAbs(m.y) > 32768) return {};
            l << m;
        }
        return l;
    }
    static QString toText(Mode m) { return m == Mode::Mirror ? "replicar" : m == Mode::Mixed ? "mixto" : "extender"; }
    static Mode toMode(const QString &t) { return t == "replicar" ? Mode::Mirror : t == "mixto" ? Mode::Mixed : Mode::Extend; }
    // Where an image fits inside a monitor without distortion. If nearly exact, fill it: odd scales can be off by a pixel
    static QRect fit(QSize image, QSize area)
    {
        const QSize s = image.scaled(area, Qt::KeepAspectRatio);
        if (image.isEmpty() || s.isEmpty() || (area.width() - s.width() <= area.width() / 100 && area.height() - s.height() <= area.height() / 100)) return {QPoint(), area};
        return {QPoint((area.width() - s.width()) / 2, (area.height() - s.height()) / 2), s};
    }
    // If "m" sits next to a monitor of size "from", where to put it to match next to "to"
    static QPoint beside(const Monitor &m, QSize from, const QRect &to)
    {
        int x = m.x >= from.width() ? to.width() + m.x - from.width() : m.x, y = m.y >= from.height() ? to.height() + m.y - from.height() : m.y;
        // Keep them touching, or the pointer couldn't cross
        if (m.x >= from.width() || m.x + m.w <= 0) y = std::clamp(y, std::min(100 - m.h, to.height() - 100), std::max(100 - m.h, to.height() - 100));
        else x = std::clamp(x, std::min(100 - m.w, to.width() - 100), std::max(100 - m.w, to.width() - 100));
        return to.topLeft() + QPoint(x, y);
    }
};
