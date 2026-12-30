#include "desk.h"
#include <QPainter>
#include <QPainterPath>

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
        scale(60, 60);
        p.setPen(QPen(c.accentBorder, 2));
        p.setBrush(c.accentSoft);
        p.drawRoundedRect(QRectF(1, 1, 58, 58), 12, 12);
        p.setBrush(Qt::NoBrush);
        pen(c.*m_color, 2.5);
        p.drawRoundedRect(QRectF(18.75, 20, 22.5, 16.25), 2.5, 2.5);
        p.drawLine(QPointF(25, 40), QPointF(35, 40));
        p.drawLine(QPointF(30, 36.25), QPointF(30, 40));
        break;
    case Empty:
        scale(84, 44);
        pen(c.*m_color, 1.8);
        p.setBrush(c.card);
        p.drawRoundedRect(QRectF(4, 3, 30, 22), 4, 4);
        p.drawLine(QPointF(13, 30), QPointF(25, 30));
        p.drawLine(QPointF(19, 25), QPointF(19, 30));
        pen(c.field, 1.8);
        p.drawLine(QPointF(59, 38), QPointF(71, 38));
        p.drawLine(QPointF(65, 33), QPointF(65, 38));
        p.setPen(QPen(c.field, 1.8, Qt::DashLine));
        p.setBrush(c.side);
        p.drawRoundedRect(QRectF(50, 11, 30, 22), 4, 4);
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

void Desk::setSlots(bool preview, Role role, const QList<Slot> &top, const QList<Slot> &bottom)
{
    m_preview = preview;
    m_role = role;
    m_top = top;
    m_bottom = bottom;
    updateGeometry();
    update();
}

void Desk::showPreview(const QString &self, const QString &peer, Role role, Mode mode, int localCount)
{
    QList<Slot> top, bottom;
    const auto num = [](int i) { return tr("Monitor %1").arg(i + 1); };
    if (role == Role::Lend) {
        m_topLabel = tr("%1 · the other computer").arg(peer);
        m_bottomLabel = tr("%1 · this computer").arg(self);
        top << Slot{tr("Its screen"), {}, SlotKind::Normal};
        for (int i = 0; i < localCount; ++i) {
            if (mode == Mode::Extend) bottom << Slot{num(i), tr("New display"), SlotKind::Extra};
            else if (!i) bottom << Slot{num(i), tr("Same as its screen"), SlotKind::Mirror};
            else if (mode == Mode::Mixed) bottom << Slot{num(i), tr("Extends its desktop"), SlotKind::Extra};
            else bottom << Slot{num(i), tr("If it has more screens"), SlotKind::Normal}; // mirror only if the other side has one to show
        }
        if (bottom.isEmpty()) bottom << Slot{tr("Your monitors"), {}, SlotKind::Normal};
    } else {
        m_topLabel = tr("%1 · this computer").arg(self);
        m_bottomLabel = tr("%1 · the other computer").arg(peer);
        for (int i = 0; i < localCount; ++i) top << Slot{num(i), {}, SlotKind::Normal};
        if (top.isEmpty()) top << Slot{tr("Your screen"), {}, SlotKind::Normal};
        if (mode == Mode::Extend) bottom << Slot{tr("Its monitors"), tr("New displays for this computer"), SlotKind::Extra};
        else if (mode == Mode::Mirror) bottom << Slot{tr("Its monitors"), tr("Same as here"), SlotKind::Mirror};
        else bottom << Slot{tr("The main one"), tr("Same as your screen"), SlotKind::Mirror} << Slot{tr("The rest"), tr("If it has more than one"), SlotKind::Extra};
    }
    setSlots(true, role, top, bottom);
}

void Desk::showActive(Role role, Mode mode, int count)
{
    QList<Slot> bottom;
    const bool lending = role == Role::Lend;
    for (int i = 0; i < count; ++i) {
        const bool extra = mode == Mode::Extend || (mode == Mode::Mixed && i);
        bottom << Slot{tr("Monitor %1").arg(i + 1), extra ? lending ? tr("Extends its desktop") : tr("Extends your desktop") : lending ? tr("Same as its screen") : tr("Same as your screen"), extra ? SlotKind::Extra : SlotKind::Mirror};
    }
    setSlots(false, role, {}, bottom);
}

void Desk::drawSlot(QPainter &p, const QRectF &r, const Slot &s) const
{
    const auto &c = colors();
    const bool mirror = s.kind == SlotKind::Mirror, extra = s.kind == SlotKind::Extra;
    p.setPen(mirror ? QPen(c.fill, 1.8) : extra ? QPen(c.accent, 1.8, Qt::CustomDashLine) : QPen(c.field, 1.5));
    if (extra) { auto pen = p.pen(); pen.setDashPattern({3, 2}); pen.setCapStyle(Qt::FlatCap); p.setPen(pen); }
    p.setBrush(mirror ? c.fill : c.bg);
    p.drawRoundedRect(r, 5, 5);
    // Whatever fits: if not everything fits, show name first and whether it's mirror or extra
    const QFont bold = makeFont(font(), 12, true), regular = makeFont(font(), 12, false);
    const QFontMetricsF mb(bold), mr(regular);
    const qreal avail = r.width() - 8;
    const QString tag = mirror ? tr("Mirror") : extra ? tr("Extra") : QString(), combined = tag.isEmpty() ? s.name : s.name + " · " + tag;
    const bool fits = mb.horizontalAdvance(combined) <= avail;
    const QString line1 = fits ? combined : s.name, line2 = fits ? s.detail : tag;
    const auto draw = [&](const QFont &f, const QFontMetricsF &m, const QString &t, const QColor &col, const QRectF &rect) {
        p.setFont(f);
        p.setPen(col);
        p.drawText(rect, Qt::AlignCenter, m.elidedText(t, Qt::ElideRight, avail));
    };
    const QColor fg = mirror ? c.onFill : extra ? c.accentText : c.text;
    if (line2.isEmpty()) { draw(bold, mb, line1, fg, r); return; }
    const qreal mid = r.center().y();
    draw(bold, mb, line1, fg, {r.x(), mid - 18, r.width(), 18});
    draw(regular, mr, line2, mirror ? c.onFill : c.muted, {r.x(), mid, r.width(), 17});
}

void Desk::drawRow(QPainter &p, const QRectF &r, const QList<Slot> &l, qreal maxW) const
{
    const qreal gap = l.size() > 2 ? 6 : 14, w = qMin(maxW, (r.width() - gap * (l.size() - 1)) / qMax<qsizetype>(1, l.size()));
    qreal x = r.center().x() - (w * l.size() + gap * (l.size() - 1)) / 2;
    for (const auto &s : l) { drawSlot(p, {x, r.y(), w, r.height()}, s); x += w + gap; }
}

void Desk::paintEvent(QPaintEvent *)
{
    const auto &c = colors();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = width();
    if (!m_preview) { drawRow(p, {1, 3, w - 2, 48}, m_bottom, 240); return; }
    const auto box = [&](const QRectF &r, const QString &label, bool active) {
        p.setPen(QPen(active ? c.accent : c.borderStrong, active ? 1.8 : 1.5));
        p.setBrush(active ? c.accentSoft : c.bg);
        p.drawRoundedRect(r, 9, 9);
        const QFont f = makeFont(font(), 12, true);
        p.setFont(f);
        p.setPen(active ? c.text : c.muted);
        // The ending says which computer it is: if it doesn't fit, elide the name
        const auto sep = label.lastIndexOf(" · ");
        const QFontMetricsF m(f);
        const QString drawn = sep < 0 ? m.elidedText(label, Qt::ElideRight, r.width() - 20)
            : m.elidedText(label.left(sep), Qt::ElideRight, r.width() - 20 - m.horizontalAdvance(label.mid(sep))) + label.mid(sep);
        p.drawText(QRectF(r.x(), r.y() + 7, r.width(), 18), Qt::AlignCenter, drawn);
    };
    const qreal topW = qMin(w - 2, qMax<qreal>(250, m_top.size() * 90 + 20));
    const QRectF topRect((w - topW) / 2, 4, topW, 70), botRect(1, 120, w - 2, 114);
    box(topRect, m_topLabel, false);
    drawRow(p, {topRect.x() + 10, topRect.y() + 29, topRect.width() - 20, 32}, m_top, 104);
    const qreal x = w / 2;
    p.setPen(QPen(c.accent, 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(x, 79), QPointF(x, 114));
    p.drawPolyline(QPolygonF({{x - 7, 106}, {x, 115}, {x + 7, 106}}));
    const QString t = m_role == Role::Lend ? tr("Shown on your monitors") : tr("Shown on its monitors");
    const QFont f = makeFont(font(), 12, true);
    const QFontMetricsF fm(f);
    const QRectF note(x + 13, 84, qMin(w / 2 - 14, fm.horizontalAdvance(t) + 18), 24);
    p.setPen(QPen(c.accentBorder, 1));
    p.setBrush(c.accentSoft);
    p.drawRoundedRect(note, 5, 5);
    p.setFont(f);
    p.setPen(c.accentText);
    p.drawText(note, Qt::AlignCenter, fm.elidedText(t, Qt::ElideRight, note.width() - 8));
    box(botRect, m_bottomLabel, true);
    drawRow(p, {botRect.x() + 10, botRect.y() + 30, botRect.width() - 20, 48}, m_bottom, m_bottom.size() == 1 ? 230 : 160);
    const QString badges[] = {m_role == Role::Lend ? tr("Your keyboard") : tr("Its keyboard"), m_role == Role::Lend ? tr("Your mouse") : tr("Its mouse")};
    const QFont bf = makeFont(font(), 12, false);
    const QFontMetricsF bm(bf);
    const qreal bw[2] = {qMax<qreal>(106, bm.horizontalAdvance(badges[0]) + 18), qMax<qreal>(78, bm.horizontalAdvance(badges[1]) + 18)};
    qreal px = x - (bw[0] + 8 + bw[1]) / 2;
    p.setFont(bf);
    for (int i = 0; i < 2; ++i) {
        const QRectF r(px, botRect.y() + 86, bw[i], 20);
        p.setPen(QPen(c.borderStrong, 1));
        p.setBrush(c.raised);
        p.drawRoundedRect(r, i ? 10 : 4, i ? 10 : 4);
        p.setPen(c.text);
        p.drawText(r, Qt::AlignCenter, badges[i]);
        px += bw[i] + 8;
    }
}
