#pragma once
#include "monitor.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <climits>

// Where the user placed each display, for each set of peer monitors
class Layouts
{
public:
    explicit Layouts(const QString &dir) : m_file(dir + "/sitio.json") {}
    static QString signature(const QList<Monitor> &l) { QString f; for (const auto &m : l) f += (m.name.isEmpty() ? "" : "=") + QStringLiteral("%1x%2,%3,%4;").arg(m.w).arg(m.h).arg(m.x).arg(m.y); return f; }
    QJsonObject get(const QString &sig) const { return all()[sig].toObject(); }
    void save(const QString &sig, const QJsonObject &o) const
    {
        auto t = all();
        t[sig] = o;
        QSaveFile w(m_file);
        if (w.open(QIODevice::WriteOnly)) { w.write(QJsonDocument(t).toJson()); w.commit(); }
    }
    // Initial placement of new monitors when the first in the list is a mirror at "to". "local": all local monitors
    static QList<QPoint> placeBeside(const QList<Monitor> &l, const QRect &to, const QList<QRect> &local)
    {
        QList<QPoint> p;
        QRect bounds, added;
        bool overlaps = false;
        for (const auto &r : local) bounds |= r;
        for (const auto &m : l) {
            if (!m.name.isEmpty()) continue;
            const QRect r(Monitor::beside(m, {l[0].w, l[0].h}, to), QSize(m.w, m.h));
            p << r.topLeft();
            added |= r;
            for (const auto &q : local) overlaps = overlaps || q.intersects(r);
        }
        if (overlaps) for (auto &q : p) q += QPoint(bounds.right() + 1 - added.left(), to.top() - added.top()); // that spot is already taken
        return p;
    }
    // Where unnamed displays go when extending: to the right of the local monitors, keeping their relative placement
    static QList<QPoint> extendPositions(const QList<Monitor> &l, const QList<QRect> &local)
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
private:
    QJsonObject all() const { QFile f(m_file); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }
    const QString m_file;
};

// When local monitors aren't shown on the peer, the pointer must not enter them or it would get lost.
// Empty rectangles are ignored so a failed slot can stay in the list without shifting slot indices.
class PointerFence
{
public:
    void setBounds(const QList<QRectF> &l)
    {
        m_rects = l;
        m_pos = {};
        for (const auto &r : l) if (!r.isEmpty()) { m_pos = r.center(); break; }
    }
    bool active() const { for (const auto &r : m_rects) if (!r.isEmpty()) return true; return false; }
    void center() { for (const auto &r : m_rects) if (!r.isEmpty()) { m_pos = r.center(); return; } }
    const QList<QRectF> &bounds() const { return m_rects; }
    QPointF move(double dx, double dy, int *which) { return m_pos = clamp(m_rects, m_pos, m_pos + QPointF(dx, dy), which); }
    // From "p" to "q" without leaving: if "q" is empty, clamp to the edge of the current monitor
    static QPointF clamp(const QList<QRectF> &l, const QPointF &p, const QPointF &q, int *which)
    {
        const auto valid = [&l](int i) { return i >= 0 && i < l.size() && !l[i].isEmpty(); };
        const auto in = [&l](const QPointF &a) { for (int i = 0; i < l.size(); ++i) if (const auto &r = l[i]; !r.isEmpty() && a.x() >= r.left() && a.x() < r.right() && a.y() >= r.top() && a.y() < r.bottom()) return i; return -1; };
        int i = in(q);
        if (i < 0) i = in(p);
        if (!valid(i)) {
            i = -1;
            for (int k = 0; k < l.size(); ++k) if (valid(k)) { i = k; break; }
        }
        if (i < 0) {
            if (which) *which = -1;
            return q;
        }
        if (which) *which = i;
        return {std::clamp(q.x(), l[i].left(), l[i].right() - 1), std::clamp(q.y(), l[i].top(), l[i].bottom() - 1)};
    }
private:
    QList<QRectF> m_rects;
    QPointF m_pos;
};
