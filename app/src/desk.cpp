#include "desk.h"
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QVariantAnimation>
#include <cmath>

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

Landscape landscapeFor(const QString &system)
{
    if (system == "macos") return Landscape::Sunset;
    if (system == "linux") return Landscape::Pines;
    return Landscape::Bridge;
}

static void bridge(QPainter &p)
{
    // The two offset arches from the app icon, with the deck between them.
    const auto arch = [&](QPointF a, QPointF peak, QPointF b, QColor silver, QColor blue, qreal weight) {
        const auto half = [&](QPointF start, QColor color) {
            QPainterPath arc(start);
            arc.quadTo({(start.x() + peak.x()) / 2, peak.y()}, peak);
            p.setPen(QPen(QColor(0x102F49), weight + 2, Qt::SolidLine, Qt::FlatCap));
            p.drawPath(arc);
            p.setPen(QPen(color, weight, Qt::SolidLine, Qt::FlatCap));
            p.drawPath(arc);
        };
        p.setPen(QPen(silver, 1.8));
        for (qreal x = a.x() + 21; x < b.x() - 12; x += 21) {
            const QPointF end = x < peak.x() ? a : b;
            const qreal u = (x - peak.x()) / (end.x() - peak.x());
            const qreal top = peak.y() + u * u * (end.y() - peak.y()), base = 136 - .195 * x;
            if (top < base) p.drawLine(QPointF(x, top), QPointF(x, base));
        }
        half(a, silver);
        half(b, blue);
    };
    arch({10, 134}, {115, 30}, {217, 96}, 0xA8BFCE, 0x5795B3, 5);
    p.setPen(QPen(QColor(0x0A253C), 10));
    p.drawLine(-5, 142, 300, 83);
    p.setPen(QPen(QColor(0xB8D3E2), 5));
    p.drawLine(-5, 136, 302, 77);
    p.setPen(QPen(QColor(0x519FC5), 2));
    p.drawLine(-5, 143, 302, 84);
    arch({40, 150}, {154, 26}, {261, 126}, 0xE1EDF6, 0x38BDF8, 8);
}

static void landscape(QPainter &p, Landscape scene)
{
    const bool day = colors().bg.lightness() > 128;
    const bool sunset = scene == Landscape::Sunset, pines = scene == Landscape::Pines;
    const bool light = scene == Landscape::Lighthouse;
    const auto polygon = [&](QRgb color, const QPolygonF &points) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(color));
        p.drawPolygon(points);
    };
    p.fillRect(0, 0, 320, 200, QColor(sunset ? 0xFFC987 : pines ? 0x99E3D8 : day ? 0x9AE1F7 : 0x134A73));
    p.setPen(Qt::NoPen);
    if (!light) {
        p.setBrush(QColor(day ? 0xFFF5BF : 0xFFCE77));
        p.drawEllipse(QPointF(pines ? 93 : 240, 68), 32, 32);
    }
    p.setBrush(QColor(230, 248, 255, day ? 195 : 75));
    p.drawEllipse(QRectF(30, 34, 58, 9));
    p.drawEllipse(QRectF(46, 28, 27, 14));
    polygon(sunset ? 0xE48B68 : pines ? 0x4CAAA9 : day ? 0x5EBDD8 : 0x216B93,
        {{0, 76}, {32, 58}, {97, 105}, {151, 70}, {203, 100}, {231, 82}, {265, 108}, {320, 76}, {320, 145}, {0, 145}});
    polygon(sunset ? 0x884758 : pines ? 0x176278 : day ? 0x2489A9 : 0x14507A,
        {{0, 104}, {80, 57}, {134, 111}, {178, 94}, {221, 110}, {290, 92}, {320, 104}, {320, 145}, {0, 145}});
    polygon(0x103B59, {{0, 117}, {98, 134}, {176, 118}, {210, 135}, {280, 100}, {320, 117}, {320, 145}, {0, 145}});
    p.fillRect(0, 137, 320, 63, QColor(sunset ? 0xC96A59 : day ? 0x25AFC3 : 0x0A86A5));
    for (int i = 0; i < 21; ++i)
        p.fillRect(i * 83 % 320, 140 + i * 19 % 57 + i % 8, 9 + i * 7 % 27, 2, QColor(165, 235, 248, 135));
    if (scene == Landscape::Bridge) {
        bridge(p);
        polygon(0x09253E, {{239, 141}, {280, 80}, {304, 76}, {320, 96}, {320, 141}});
        for (int i = 0; i < 4; ++i) p.fillRect(219 + i * 5, 140 + i * 6, 41 - i * 8, 2, QColor(0xFFE0A2));
    } else if (light) {
        polygon(0x0A2C46, {{92, 139}, {144, 124}, {182, 126}, {227, 137}});
        polygon(0xF5F6EC, {{153, 126}, {159, 75}, {169, 75}, {176, 126}});
        p.fillRect(156, 96, 16, 11, QColor(0xEC8560));
        p.fillRect(153, 64, 22, 16, QColor(0x0A2C46));
        p.fillRect(156, 67, 16, 9, QColor(0xFFD684));
        polygon(0x0A2C46, {{149, 64}, {164, 53}, {179, 64}});
    } else {
        polygon(0xFAF6E9, {{56, 80}, {80, 57}, {108, 85}, {86, 74}, {78, 80}, {70, 75}});
    }
    p.save();
    p.translate(light ? 72 : 171, 165);
    polygon(0x08263B, {{0, 0}, {32, 0}, {25, 6}, {5, 6}});
    polygon(0xF3FBFF, {{15, -34}, {15, -3}, {0, -3}});
    polygon(0xFFD887, {{18, -25}, {18, -3}, {30, -3}});
    p.restore();
    if (light) { p.translate(320, 0); p.scale(-1, 1); }
    polygon(0x0B3D51, {{0, 110}, {53, 147}, {109, 176}, {183, 200}, {0, 200}});
    for (int i = 0; i < (pines ? 7 : 4); ++i) {
        p.save();
        p.translate(11 + i * 21, (light ? 63 : 92) + 18 * i);
        p.scale(2.2 - .24 * i, 2.2 - .24 * i);
        polygon(0x081F31, {{0, 0}, {-10, 21}, {-5, 21}, {-15, 34}, {-8, 34}, {-18, 53}, {18, 53}, {8, 34}, {15, 34}, {5, 21}, {10, 21}});
        p.restore();
    }
}

void drawComputer(QPainter &p, const QRectF &bounds, Landscape scene, bool laptop)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal scale = qMin(bounds.width() / 360, bounds.height() / 248);
    p.translate(bounds.center().x() - 180 * scale, bounds.bottom() - 248 * scale);
    p.scale(scale, scale);
    p.setPen(Qt::NoPen);
    p.setBrush(colors().field);
    if (laptop) {
        p.drawRoundedRect(QRectF(0, 234, 360, 13), 7, 7);
        p.translate(0, 18);
    } else {
        p.drawPolygon(QPolygonF{{165, 212}, {195, 212}, {199, 240}, {231, 244}, {231, 248}, {129, 248}, {129, 244}, {161, 240}});
    }
    p.setPen(QPen(QColor(0x71869D), 1.5));
    p.setBrush(QColor(0x0B1524));
    p.drawRoundedRect(QRectF(12, 0, 336, 216), 10, 10);
    p.translate(20, 8);
    p.setClipRect(QRectF(0, 0, 320, 200), Qt::IntersectClip);
    landscape(p, scene);
    p.restore();
}

ComputerArt::ComputerArt(int w, int h)
{
    setMaximumSize(w, h);
    setMinimumSize(56, qMin(h, 92));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void ComputerArt::setScene(Landscape scene, bool online)
{
    m_scene = scene;
    m_online = online;
    update();
}

void ComputerArt::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (!m_online) p.setOpacity(.63);
    const qreal h = qMin(qreal(height()), width() * 248. / 360);
    drawComputer(p, {0, (height() - h) / 2, qreal(width()), h}, m_scene);
}

Desk::Desk() : m_reveal(new QVariantAnimation(this))
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_reveal->setDuration(240);
    m_reveal->setEasingCurve(QEasingCurve::OutCubic);
    m_reveal->setStartValue(0.);
    m_reveal->setEndValue(1.);
    connect(m_reveal, &QVariantAnimation::valueChanged, this, [this] { update(); });
}

void Desk::showLayout(const QString &self, const QString &peer, Role role, Mode mode, int count, bool preview)
{
    const bool changed = mode != m_mode || (role == Role::Lend) != m_lending;
    m_mode = mode;
    m_lending = role == Role::Lend;
    m_source = m_lending ? peer : self;
    m_destination = m_lending ? self : peer;
    // The remote count isn't known yet. Show an example, not a measured layout.
    m_count = preview && !m_lending ? (mode == Mode::Mixed ? 2 : 1) : qMax(1, count);
    if (preview && changed && isVisible() && style()->styleHint(QStyle::SH_Widget_Animate, nullptr, this)) {
        m_reveal->stop();
        m_reveal->start();
    }
    update();
}

void Desk::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setFont(makeFont(font(), 14, true));
    const QFontMetricsF fm(p.font());
    const int shown = qMin(m_count, Monitor::Max);
    const qreal gap = 12, unit = qMin(292., (width() - gap) / (shown + 1));
    const qreal left = (width() - (shown + 1) * unit - gap) / 2;
    const qreal h = qMin(height() - 32., unit * 248 / 360);
    const qreal y = (height() - h - 28) / 2;
    drawComputer(p, {left, y, unit, h}, Landscape::Bridge, !m_lending);
    const qreal x = left + unit + gap;
    for (int i = 0; i < shown; ++i) {
        const bool extra = m_mode == Mode::Extend || (i && m_mode == Mode::Mixed);
        const QRectF screen(x + i * unit, y, unit, h);
        p.save();
        if (m_reveal->state() == QAbstractAnimation::Running)
            p.setClipRect(screen.adjusted(0, 0, -unit * (1 - m_reveal->currentValue().toReal()), 0));
        drawComputer(p, screen, extra ? Landscape::Lighthouse : Landscape::Bridge, m_lending && !i);
        p.restore();
    }
    p.setPen(colors().text);
    const auto label = [&](qreal start, qreal w, const QString &name) {
        p.drawText(QRectF(start, y + h + 6, w, 22), Qt::AlignCenter, fm.elidedText(name, Qt::ElideRight, w));
    };
    label(left, unit, m_source);
    label(x, shown * unit, m_destination);
}
