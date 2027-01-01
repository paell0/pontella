#include "desk.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

static const Colors Dark{
    .bg = 0x111926, .side = 0x162131, .card = 0x1B283C, .raised = 0x23334B, .border = 0x2B3E59, .borderStrong = 0x3E5678, .field = 0x5B789F,
    .text = 0xF2F7FC, .muted = 0xA5B7D0,
    .accent = 0x38BDF8, .accentText = 0x38BDF8, .fill = 0x38BDF8, .onFill = 0x08131E, .accentSoft = 0x122E44, .accentBorder = 0x257CA8, .screen = 0x257CA8,
    .online = 0x34D399, .onlineText = 0x34D399, .onlineSoft = 0x10322B, .offline = 0x8899B0, .offlineSoft = 0x1E293B,
    .danger = 0xE11D48, .dangerSoft = 0x381423, .dangerBorder = 0xBE185D, .dangerText = 0xFDA4AF, .white = 0xFFFFFF,
    .warn = 0xF59E0B, .warnText = 0xF59E0B, .warnSoft = 0x332510, .warnBorder = 0xB45309, .focus = 0x7DD3FC};
// Where accent holds text, or is text, go a shade darker than in highlights for readability (4.5:1)
static const Colors Light{
    .bg = 0xF4F7FB, .side = 0xE9EFF7, .card = 0xFFFFFF, .raised = 0xE2E8F0, .border = 0xCBD5E1, .borderStrong = 0x94A3B8, .field = 0x7C8CA3,
    .text = 0x0F172A, .muted = 0x475569,
    .accent = 0x0284C7, .accentText = 0x0369A1, .fill = 0x0277B3, .onFill = 0xFFFFFF, .accentSoft = 0xE0F2FE, .accentBorder = 0x7DB9DE, .screen = 0x0277B3,
    .online = 0x059669, .onlineText = 0x047857, .onlineSoft = 0xD1FAE5, .offline = 0x64748B, .offlineSoft = 0xE2E8F0,
    .danger = 0xBE123C, .dangerSoft = 0xFFE4E6, .dangerBorder = 0xBE123C, .dangerText = 0x9F1239, .white = 0xFFFFFF,
    .warn = 0xD97706, .warnText = 0x92400E, .warnSoft = 0xFEF3C7, .warnBorder = 0xD97706, .focus = 0x0F172A};
static const Colors *current = &Dark;
const Colors &colors() { return *current; }
void setColors(bool dark) { current = dark ? &Dark : &Light; }

QFont makeFont(QFont f, int px, bool bold)
{
    f.setPixelSize(px);
    f.setWeight(bold ? QFont::Bold : QFont::Normal);
    return f;
}

void drawMonitor(QPainter &p, const QRectF &bounds, QColor color)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(bounds.center());
    const qreal side = qMin(bounds.width(), bounds.height());
    p.scale(side / 32, side / 32);
    p.setPen(QPen(color, side > 40 ? 1.2 : 1.8, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(-14, -12, 28, 19), 2, 2);
    p.drawLine(QPointF(0, 7), QPointF(0, 12));
    p.drawLine(QPointF(-6, 12), QPointF(6, 12));
    p.restore();
}

void Icon::paintEvent(QPaintEvent *)
{
    const auto &c = colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto pen = [&p](const QColor &t, qreal w) { p.setPen(QPen(t, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)); };
    const auto scale = [&](qreal w, qreal h) { p.scale(width() / w, height() / h); };
    pen(c.*m_color, 2);
    switch (m_kind) {
    case Computer:
        drawMonitor(p, rect(), c.*m_color);
        break;
    case Warning:
        scale(24, 24);
        p.drawPolygon(QPolygonF({{12, 3}, {22, 20}, {2, 20}}));
        p.drawLine(QPointF(12, 10), QPointF(12, 14));
        p.drawLine(QPointF(12, 17), QPointF(12, 17.3));
        break;
    case Camera:
        scale(16, 16);
        pen(c.*m_color, 1.6);
        p.drawRoundedRect(QRectF(1.5, 4, 9.5, 8), 1.5, 1.5);
        p.drawPolyline(QPolygonF({{11, 6.5}, {14.5, 4.5}, {14.5, 11.5}, {11, 9.5}}));
        break;
    case Mic: {
        scale(16, 16);
        pen(c.*m_color, 1.6);
        p.drawRoundedRect(QRectF(5.5, 1.5, 5, 8), 2.5, 2.5);
        QPainterPath s({3, 7.5});
        s.cubicTo(3, 10.2, 5.2, 12, 8, 12);
        s.cubicTo(10.8, 12, 13, 10.2, 13, 7.5);
        p.drawPath(s);
        p.drawLine(QPointF(8, 12), QPointF(8, 14.5));
        break;
    }
    case Arrow:
        p.translate(width() / 2., height() / 2.);
        if (m_horizontal) p.rotate(90);
        p.drawLine(QPointF(0, -7), QPointF(0, 7));
        p.drawPolyline(QPolygonF({{-3.5, -3.5}, {0, -7}, {3.5, -3.5}}));
        p.drawPolyline(QPolygonF({{-3.5, 3.5}, {0, 7}, {3.5, 3.5}}));
        break;
    }
}

Desk::Desk()
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void Desk::showLayout(const QString &self, const QString &peer, Role role, Mode mode, int count, bool preview)
{
    m_lending = role == Role::Lend;
    m_source = m_lending ? peer : self;
    m_destination = m_lending ? self : peer;
    m_left = {1};
    m_right.clear();
    const int shown = preview ? (mode == Mode::Mixed && count >= 2 ? 2 : 1) : qBound(0, count, Monitor::Max);
    for (int i = 0; i < shown; ++i) {
        if (mode == Mode::Mirror && i > 0) m_left << i + 1;
        m_right << i + (mode == Mode::Extend ? 2 : 1);
    }
    const auto numbers = [](const QList<int> &group) {
        QStringList result;
        for (int n : group) result << QString::number(n);
        return result.join(", ");
    };
    setAccessibleDescription(m_source + " · " + numbers(m_left) + " / " + m_destination + " · " + numbers(m_right));
    update();
}

void Desk::paintEvent(QPaintEvent *)
{
    if (m_left.isEmpty() || m_right.isEmpty()) return;
    const auto &c = colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int total = int(m_left.size() + m_right.size());
    const qreal gap = width() < 440 ? 6 : 9;
    const qreal divide = width() < 440 ? 18 : 30;
    const qreal w = std::min({230., (height() - 34.) * 1.65, (width() - 4. - divide - gap * (total - 2)) / total});
    if (w < 1) return;
    const qreal h = w / 1.65, y = (height() - h - 31) / 2;
    const qreal left = (width() - w * total - divide - gap * (total - 2)) / 2;
    const auto group = [&](qreal x, const QList<int> &numbers, const QString &name, bool other) {
        const qreal start = x;
        p.setFont(makeFont(font(), qBound(12, qRound(h * .48), 64), true));
        for (int n : numbers) {
            const QRectF screen(x, y, w, h);
            p.setPen(QPen(other ? c.accent : c.field, 1.5));
            p.setBrush(other ? c.accentSoft : c.raised);
            p.drawRoundedRect(screen, 6, 6);
            p.setPen(other ? c.accentText : c.text);
            p.drawText(screen, Qt::AlignCenter, QString::number(n));
            x += w + gap;
        }
        p.setFont(makeFont(font(), width() < 440 ? 13 : 14, true));
        p.setPen(c.text);
        const QRectF label(start, y + h + 8, x - gap - start, 22);
        p.drawText(label, Qt::AlignCenter, p.fontMetrics().elidedText(name, Qt::ElideRight, int(label.width())));
        return x - gap;
    };
    const qreal end = group(left, m_left, m_source, m_lending);
    group(end + divide, m_right, m_destination, !m_lending);
}
