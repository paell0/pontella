#pragma once
#include "layout.h"
#include <climits>
#include <cmath>

#ifdef PONTELLA_HYPRLAND
QString hyprSocketPath();
QString hyprIpc(const QByteArray &cmd);
#endif

// A still desktop may never send another change. Always deliver a new stream's first picture.
inline bool hyprWaitForDamage(unsigned version, QSize lastFrame, QSize nextFrame, bool keyframe)
{
    return version >= 2 && !keyframe && !lastFrame.isEmpty() && lastFrame == nextFrame;
}

// Only the numbered headless outputs that this backend can create.
inline const QString kOutputPrefix = QStringLiteral("Pontella-");
inline bool isPontellaOutput(const QString &name)
{
    if (!name.startsWith(kOutputPrefix)) return false;
    const auto suffix = name.sliced(kOutputPrefix.size());
    const int n = suffix.toInt();
    return n >= 1 && n <= Monitor::Max && suffix == QString::number(n);
}

inline bool hyprOwnsOutput(const QString &name, int createdId, int currentId)
{
    return isPontellaOutput(name) && createdId >= 0 && currentId == createdId;
}

// Logical Hyprland/output geometry: divide by scale first, then swap axes for odd transforms
inline QSize logicalMonitorSize(int width, int height, double scale, int transform)
{
    if (scale <= 0) scale = 1;
    QSize s(int(std::lround(width / scale)), int(std::lround(height / scale)));
    if (transform & 1) s.transpose();
    return s;
}

// Where unnamed displays go when extending: to the right of the local monitors, keeping their relative placement
inline QList<QPoint> extendPositions(const QList<Monitor> &l, const QList<QRect> &local)
{
    QPoint minPeer(INT_MAX, INT_MAX);
    for (const auto &m : l) if (m.name.isEmpty()) {
        minPeer.setX(std::min(minPeer.x(), m.x));
        minPeer.setY(std::min(minPeer.y(), m.y));
    }
    if (minPeer.x() == INT_MAX) return {};
    QRect bounds;
    for (const auto &r : local) if (!r.isEmpty()) bounds |= r;
    const QPoint origin = bounds.isEmpty() ? QPoint(0, 0) : QPoint(bounds.right() + 1, bounds.top());
    QList<QPoint> p;
    for (const auto &m : l) if (m.name.isEmpty()) p << origin + QPoint(m.x - minPeer.x(), m.y - minPeer.y());
    return p;
}

// Keep slot indices stable when Hyprland disables one of the outputs.
class HyprPointerFence
{
public:
    void setBounds(const QList<QRectF> &bounds)
    {
        m_bounds = bounds;
        m_indices.clear();
        QList<QRectF> active;
        for (int i = 0; i < bounds.size(); ++i) {
            if (bounds[i].isEmpty()) continue;
            active << bounds[i];
            m_indices << i;
        }
        m_fence.setBounds(active);
    }
    bool active() const { return m_fence.active(); }
    void center() { m_fence.center(); }
    const QList<QRectF> &bounds() const { return m_bounds; }
    QPointF move(double dx, double dy, int *which)
    {
        if (!active()) { *which = -1; return {dx, dy}; }
        int index;
        const auto p = m_fence.move(dx, dy, &index);
        *which = m_indices[index];
        return p;
    }
private:
    PointerFence m_fence;
    QList<QRectF> m_bounds;
    QList<int> m_indices;
};
