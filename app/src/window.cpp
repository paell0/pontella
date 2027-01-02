#include "window.h"
#include "desk.h"
#include "language.h"
#ifdef Q_OS_MACOS
#include "macos/mac.h"
#include <QCloseEvent>
#include <QDialog>
#include <QFontDatabase>
#endif
#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenuBar>
#include <QNetworkInterface>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTextLayout>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>
#include <type_traits>

// Almost everything is painted manually with colors(); only Qt built-ins here
static QString stylesheet()
{
    const auto &c = colors();
    QString s = QStringLiteral(R"(
QDialog#macPermissions, QMessageBox { background: @bg; color: @text; }
QMessageBox QLabel { color: @text; }
QMessageBox QPushButton { color: @onFill; background: @fill; padding: 8px 18px; border-radius: 8px; }
QWidget#localComputer { background: @card; border-top: 1px solid @border; }
QLineEdit { background: @bg; color: @text; border: 2px solid @field; border-radius: 7px; padding: 5px 8px; selection-background-color: @fill; selection-color: @onFill; }
QLineEdit:focus { border-color: @focus; }
QLabel#code { color: @accentText; selection-background-color: @fill; selection-color: @onFill; }
QComboBox QAbstractItemView { background: @card; color: @text; border: 1px solid @field; outline: 0; selection-background-color: @fill; selection-color: @onFill; }
QMenuBar { background: @side; color: @text; border-bottom: 1px solid @border; padding: 2px 6px; }
QMenuBar::item { background: transparent; padding: 4px 9px; border-radius: 5px; }
QMenuBar::item:selected, QMenuBar::item:pressed { background: @card; }
QMenu { background: @card; color: @text; border: 1px solid @field; padding: 4px; }
QMenu::item { padding: 6px 24px 6px 28px; border-radius: 5px; }
QMenu::item:selected { background: @fill; color: @onFill; }
QMenu::item:disabled { background: transparent; color: @muted; }
QMenu::separator { height: 1px; background: @border; margin: 4px 6px; }
QProgressBar { background: @bg; border: 1px solid @field; border-radius: 4px; }
QProgressBar::chunk { background: @warn; border-radius: 3px; }
QProgressBar#files::chunk { background: @fill; }
QScrollArea { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @field; border-radius: 3px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)");
    // Longer names first: "@accent" would be a prefix of "@accentText"
    const std::pair<const char *, QColor> l[] = {{"@accentText", c.accentText}, {"@fill", c.fill}, {"@onFill", c.onFill}, {"@card", c.card}, {"@bg", c.bg}, {"@text", c.text}, {"@field", c.field}, {"@warn", c.warn}, {"@focus", c.focus}, {"@side", c.side}, {"@border", c.border}, {"@muted", c.muted}};
    for (const auto &[n, q] : l) s.replace(QLatin1String(n), q.name());
    return s;
}

// Text that always fits: wraps wherever needed, even mid-word for very long words.
// Peer names come from the other computer: always plain text, never HTML. Quoted names are highlighted
class Label : public QLabel
{
public:
    Label(const QString &t, int px, bool bold, ColorMember color = &Colors::text) : QLabel(t), m_color(color), m_px(px)
    {
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setFont(makeFont(font(), px, bold));
    }
    void setColor(ColorMember c) { m_color = c; update(); }
    QSize sizeHint() const override { return {measure(1e6).width(), measure(1e6).height()}; }
    QSize minimumSizeHint() const override { return {qMin(60, sizeHint().width()), QFontMetrics(font()).height()}; }
    int heightForWidth(int w) const override { return measure(w).height(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(colors().*m_color);
        QTextLayout l;
        const qreal h = layoutText(l, width());
        l.draw(&p, {0, qMax(0., (height() - h) / 2)});
    }
private:
    QSize measure(qreal w) const
    {
        QTextLayout l;
        const qreal h = layoutText(l, w);
        qreal width = 0;
        for (int i = 0; i < l.lineCount(); ++i) width = qMax(width, l.lineAt(i).naturalTextWidth());
        return {int(std::ceil(width)) + 1, int(std::ceil(h))};
    }
    qreal layoutText(QTextLayout &l, qreal width) const
    {
        QString t = text();
        l.setFont(font());
        l.setText(t.replace('\n', QChar::LineSeparator));
        QTextOption o(width > 1e5 ? Qt::AlignLeft : alignment() & Qt::AlignHorizontal_Mask);
        o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        l.setTextOption(o);
        QList<QTextLayout::FormatRange> f;
        const QString qm = Window::tr("“%1”");
        const QChar open = qm.size() >= 2 ? qm.front() : QChar(0x201c), close = qm.size() >= 2 ? qm.back() : QChar(0x201d);
        for (qsizetype a = t.indexOf(open), b; a >= 0 && (b = t.indexOf(close, a + 1)) > 0; a = t.indexOf(open, b + 1)) {
            QTextCharFormat q;
            q.setFontWeight(QFont::Bold);
            if (m_color == &Colors::muted) q.setForeground(colors().text);
            f << QTextLayout::FormatRange{int(a), int(b - a + 1), q};
        }
        l.setFormats(f);
        const qreal leading = m_px < 16 ? 1.05 : 1;
        qreal y = 0;
        l.beginLayout();
        for (auto r = l.createLine(); r.isValid(); r = l.createLine()) {
            r.setLineWidth(width);
            r.setPosition({0, y});
            y += r.height() * leading;
        }
        l.endLayout();
        return y;
    }
    ColorMember m_color;
    int m_px;
};

class Badge : public QLabel
{
public:
    Badge(const QString &t, ColorMember color, ColorMember bg, bool dot, ColorMember border = nullptr) : QLabel(t), m_color(color), m_bg(bg), m_border(border), m_dot(dot)
    {
        setTextFormat(Qt::PlainText);
        setFont(makeFont(font(), 13, true));
        setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    }
    void set(const QString &t, ColorMember color, ColorMember bg) { m_color = color; m_bg = bg; setText(t); update(); }
    QSize sizeHint() const override { return {fontMetrics().horizontalAdvance(text()) + 18 + (m_dot ? 12 : 0), fontMetrics().height() + 4}; }
    QSize minimumSizeHint() const override { return {qMin(50, sizeHint().width()), sizeHint().height()}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(m_border ? QPen(c.*m_border, 1) : QPen(Qt::NoPen));
        p.setBrush(c.*m_bg);
        const qreal r = m_border ? 5 : height() / 2.;
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), r, r);
        auto t = rect().adjusted(8, 0, -8, 0);
        if (m_dot) { p.setPen(Qt::NoPen); p.setBrush(c.*m_color); p.drawEllipse(QRectF(9, height() / 2. - 3.5, 7, 7)); t.setLeft(21); }
        p.setPen(c.*m_color);
        p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(text(), Qt::ElideRight, t.width()));
    }
private:
    ColorMember m_color, m_bg, m_border;
    bool m_dot;
};

class Keycap : public QLabel
{
public:
    explicit Keycap(const QString &t) : QLabel(t) { setFont(makeFont(font(), 13, true)); setAlignment(Qt::AlignCenter); setFixedSize(fontMetrics().horizontalAdvance(t) + 22, 30); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c.field, 1));
        p.setBrush(c.field);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
        p.setBrush(c.bg);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -2.5), 5, 5);
        p.setPen(c.text);
        p.drawText(rect().adjusted(0, 0, 0, -2), Qt::AlignCenter, text());
    }
};

class CardBox : public QWidget
{
public:
    explicit CardBox(ColorMember bg = &Colors::card, ColorMember border = &Colors::border, ColorMember stripe = nullptr, bool dashed = false, qreal penWidth = 1) : m_bg(bg), m_border(border), m_stripe(stripe), m_dashed(dashed), m_penWidth(penWidth) {}
    void set(ColorMember bg, ColorMember border) { m_bg = bg; m_border = border; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal g = m_penWidth / 2;
        const QRectF r = QRectF(rect()).adjusted(g, g, -g, -g);
        p.setPen(QPen(c.*m_border, m_penWidth, m_dashed ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(c.*m_bg);
        p.drawRoundedRect(r, 8, 8);
        if (!m_stripe) return;
        p.setClipRect(0, 0, 4, height());
        p.setPen(Qt::NoPen);
        p.setBrush(c.*m_stripe);
        p.drawRoundedRect(rect(), 8, 8);
    }
private:
    ColorMember m_bg, m_border, m_stripe;
    bool m_dashed;
    qreal m_penWidth;
};

// When focused, draw an outer ring and inset the rest so size doesn't change and it stays visible on any background
static QRectF focusRing(QPainter &p, const QWidget *w)
{
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(w->rect());
    if (!w->hasFocus()) return r.adjusted(.5, .5, -.5, -.5);
    p.setPen(QPen(colors().focus, 2.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r.adjusted(1.25, 1.25, -1.25, -1.25), 8, 8);
    return r.adjusted(4.5, 4.5, -4.5, -4.5);
}
static QColor blend(const QColor &a, const QColor &b, qreal t) { return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t), float(a.blueF() * (1 - t) + b.blueF() * t)); }

static void initControl(QWidget *w)
{
    w->setCursor(Qt::PointingHandCursor);
    w->setAttribute(Qt::WA_Hover);
#ifdef Q_OS_MACOS
    // These controls paint their own focus ring and fill the entire widget.
    w->setAttribute(Qt::WA_MacShowFocusRect, false);
    w->setAttribute(Qt::WA_LayoutUsesWidgetRect);
#endif
}

class Button : public QPushButton
{
public:
    enum Kind { Normal, Primary, Flat, Danger };
    explicit Button(const QString &t, Kind k = Normal, bool wide = false) : QPushButton(t), m_kind(k)
    {
        initControl(this);
        setFont(makeFont(font(), wide ? 14 : 13, true));
        setAutoDefault(true); // Enter activates the focused button
        setSizePolicy(wide ? QSizePolicy::Expanding : QSizePolicy::Preferred, QSizePolicy::Fixed);
    }
    QSize sizeHint() const override { return {fontMetrics().size(Qt::TextShowMnemonic, text()).width() + (m_kind == Flat ? 20 : 30), fontMetrics().height() + 20}; }
    QSize minimumSizeHint() const override { return {qMin(200, sizeHint().width()), sizeHint().height()}; } // only elide if it contains a long name
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        QPainter p(this);
        const QRectF r = focusRing(p, this);
        QColor bg = m_kind == Primary ? c.fill : m_kind == Danger ? c.dangerSoft : m_kind == Flat ? Qt::transparent : c.raised;
        QColor border = m_kind == Primary ? c.fill : m_kind == Danger ? c.dangerBorder : m_kind == Flat ? Qt::transparent : c.borderStrong, fg = m_kind == Primary ? c.onFill : m_kind == Danger ? c.dangerText : m_kind == Flat ? c.muted : c.text;
        if (!isEnabled()) { bg = c.card; border = c.border; fg = c.muted; }
        else if (isDown() || underMouse()) { bg = m_kind == Flat ? c.raised : blend(bg, m_kind == Primary ? c.onFill : c.text, isDown() ? .16 : .08); if (m_kind == Flat) fg = c.text; }
        p.setPen(QPen(border, 1));
        p.setBrush(bg);
        p.drawRoundedRect(r, 9, 9);
        p.setPen(fg);
        p.drawText(rect().adjusted(8, 0, -8, 0), Qt::AlignCenter | Qt::TextShowMnemonic, fontMetrics().elidedText(text(), Qt::ElideRight, width() - 16, Qt::TextShowMnemonic));
    }
private:
    Kind m_kind;
};

class ComputerButton : public QPushButton
{
public:
    ComputerButton(const QString &name, const QString &detail, ColorMember status)
        : QPushButton(escape(name)), m_name(name), m_detail(detail), m_status(status)
    {
        initControl(this);
        setFont(makeFont(font(), 15, true));
        setCheckable(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setToolTip("<qt>" + name.toHtmlEscaped() + "<br>" + detail.toHtmlEscaped() + "</qt>");
        setAccessibleName(name);
        setAccessibleDescription(detail);
    }
    void setCompact(bool compact) { m_compact = compact; updateGeometry(); update(); }
    QSize sizeHint() const override { return m_compact ? QSize(132, 90) : QSize(215, 72); }
    QSize minimumSizeHint() const override { return m_compact ? QSize(115, 90) : QSize(140, 72); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const auto &c = colors();
        const auto r = focusRing(p, this);
        p.setPen(isChecked() ? QPen(c.accent) : QPen(Qt::NoPen));
        p.setBrush(isChecked() ? c.accentSoft : underMouse() ? c.raised : c.side);
        p.drawRoundedRect(r, 10, 10);
        const QRectF icon = m_compact ? QRectF(width() / 2. - 14, 8, 28, 28) : QRectF(13, 21, 30, 30);
        drawMonitor(p, icon, isChecked() ? c.accentText : c.muted);
        p.setPen(c.text);
        const int space = width() - (m_compact ? 14 : 81);
        const int x = m_compact ? 7 : 55;
        const int flags = m_compact ? Qt::AlignCenter : Qt::AlignVCenter;
        if (m_compact) p.setFont(makeFont(font(), 13, true));
        p.drawText(x, m_compact ? 39 : 11, space, 24, flags, p.fontMetrics().elidedText(m_name, Qt::ElideRight, space));
        p.setFont(makeFont(font(), 12, false));
        p.setPen(c.muted);
        const int detailWidth = space + (m_compact ? 0 : 15);
        p.drawText(x, m_compact ? 60 : 36, detailWidth, 22, flags, p.fontMetrics().elidedText(m_detail, Qt::ElideRight, detailWidth));
        p.setPen(Qt::NoPen);
        p.setBrush(c.*m_status);
        p.drawEllipse(QPointF(width() - 15, 25), 4, 4);
    }
private:
    static QString escape(QString name) { return name.replace('&', "&&"); }
    QString m_name, m_detail;
    ColorMember m_status;
    bool m_compact = false;
};

// Session controls use the same symbols in both directions.
enum InputIcon { MouseIcon, KeyboardIcon, ClipboardIcon };
static void drawInputIcon(QPainter &p, int icon, qreal y)
{
    p.save();
    p.translate(7, y - 9);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(colors().muted, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (icon == MouseIcon) {
        p.drawRoundedRect(QRectF(4, 1, 10, 16), 5, 5);
        p.drawLine(9, 4, 9, 7);
    } else if (icon == KeyboardIcon) {
        p.drawRoundedRect(QRectF(1, 3, 17, 12), 2, 2);
        for (int x = 4; x <= 16; x += 3)
            for (int row : {6, 9}) p.drawPoint(x, row);
        p.drawLine(6, 12, 13, 12);
    } else {
        p.drawRoundedRect(QRectF(3, 3, 12, 14), 2, 2);
        p.setBrush(colors().side);
        p.drawRoundedRect(QRectF(6, 1, 6, 4), 1, 1);
        p.drawLine(6, 9, 12, 9);
        p.drawLine(6, 12, 10, 12);
    }
    p.restore();
}

// Direction buttons, display modes and session switches share the same focus treatment.
template<class T> class Option : public T
{
public:
    explicit Option(const QString &t, bool indicator = true, int glyph = -1) : T(t), m_indicator(indicator), m_glyph(glyph)
    {
        initControl(this);
        this->setFont(makeFont(this->font(), 13, true));
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }
    QSize sizeHint() const override { return {LeftPad + 12 + this->fontMetrics().horizontalAdvance(this->text()), m_glyph >= 0 ? 46 : 40}; }
    QSize minimumSizeHint() const override { return {90, sizeHint().height()}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return qMax(sizeHint().height(), this->fontMetrics().boundingRect(QRect(0, 0, qMax(1, w - margin()), 1000), Qt::TextWordWrap, this->text()).height() + 14); }
protected:
    bool hitButton(const QPoint &pt) const override { return this->rect().contains(pt); }
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        constexpr bool isCheck = std::is_same_v<T, QCheckBox>;
        const bool checked = this->isChecked(), selected = checked && !isCheck;
        QPainter p(this);
        QRectF r = focusRing(p, this);
        if (m_glyph >= 0 && isCheck) {
            if (this->underMouse()) p.fillRect(r, c.raised);
            p.setPen(c.border);
            p.drawLine(4, this->height() - 1, this->width() - 4, this->height() - 1);
            const QRectF track(this->width() - 41, r.center().y() - 10, 35, 20);
            p.setPen(Qt::NoPen);
            p.setBrush(checked ? c.fill : c.field);
            p.drawRoundedRect(track, 10, 10);
            p.setBrush(checked ? c.onFill : c.bg);
            p.drawEllipse(track.center() + QPointF(checked ? 7.5 : -7.5, 0), 7, 7);
            drawInputIcon(p, m_glyph, r.center().y());
            p.setPen(c.text);
            p.drawText(this->rect().adjusted(34, 0, -50, 0), Qt::AlignVCenter | Qt::TextWordWrap, this->text());
            return;
        }
        if (selected) r.adjust(.5, .5, -.5, -.5);
        p.setPen(QPen(selected ? c.accent : this->underMouse() ? c.field : c.border, selected ? 2 : 1));
        p.setBrush(selected ? c.accentSoft : c.card);
        p.drawRoundedRect(r, this->hasFocus() ? 5 : 7, this->hasFocus() ? 5 : 7);
        if (m_glyph >= 0) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(selected ? c.accentText : c.muted, 1.6));
            const qreal y = r.center().y();
            if (selected && this->width() >= this->fontMetrics().horizontalAdvance(this->text()) + LeftPad + 34) {
                const qreal x = this->width() - 25.;
                p.drawPolyline(QPolygonF{{x, y}, {x + 4, y + 4}, {x + 11, y - 4}});
            }
            if (m_glyph == int(Mode::Mirror)) {
                p.drawRect(QRectF(11, y - 9, 14, 11));
                p.drawPolyline(QPolygonF{{18, y + 2}, {18, y + 8}, {31, y + 8}, {31, y - 3}, {25, y - 3}});
            } else {
                p.drawRect(QRectF(10, y - 7, 10, 14));
                p.drawRect(QRectF(23, y - 7, 9, 14));
                if (m_glyph == int(Mode::Mixed)) p.drawLine(QPointF(13, y + 10), QPointF(24, y + 10));
            }
        } else if (m_indicator) {
            const QRectF m(11.5, this->height() / 2. - 7.5, 15, 15);
            p.setPen(QPen(checked ? c.accent : c.field, 2));
            p.setBrush(isCheck ? checked ? c.fill : c.bg : QColor(Qt::transparent));
            if constexpr (isCheck) {
                p.drawRoundedRect(m, 3, 3);
                p.setPen(QPen(c.onFill, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                if (checked) p.drawPolyline(QPolygonF({m.topLeft() + QPointF(3.5, 7.5), m.topLeft() + QPointF(6.5, 10.5), m.topLeft() + QPointF(11.5, 4.5)}));
            } else {
                p.drawEllipse(m);
                p.setPen(Qt::NoPen);
                p.setBrush(c.accent);
                if (checked) p.drawEllipse(m.center(), 3.5, 3.5);
            }
        }
        p.setPen(!this->isEnabled() ? c.offline : selected ? c.accentText : checked || m_indicator ? c.text : c.muted);
        p.drawText(m_indicator ? this->rect().adjusted(LeftPad, 0, -8, 0) : this->rect().adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::TextWordWrap | (m_indicator ? Qt::AlignLeft : Qt::AlignHCenter), this->text());
    }
private:
    static constexpr int LeftPad = 40;
    int margin() const { return m_glyph >= 0 && std::is_same_v<T, QCheckBox> ? 84 : m_indicator ? LeftPad + 8 : 16; }
    bool m_indicator;
    int m_glyph;
};

class ComboBox : public QComboBox
{
public:
    ComboBox()
    {
#ifdef Q_OS_MACOS
        initControl(this);
#endif
        setFont(makeFont(font(), 13, true));
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(6);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(36);
    }
#ifdef Q_OS_MACOS
    std::function<void()> refresh;
    void showPopup() override
    {
        if (refresh) refresh();
        QComboBox::showPopup();
    }
#endif
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colors();
        QPainter p(this);
        const QRectF r = focusRing(p, this);
        p.setPen(QPen(c.field, 1));
        p.setBrush(c.bg);
        p.drawRoundedRect(r, 7, 7);
        p.setPen(c.text);
        p.drawText(rect().adjusted(11, 0, -30, 0), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(currentText(), Qt::ElideRight, width() - 41));
        p.setPen(QPen(c.muted, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF m(width() - 18, height() / 2. + 1);
        p.drawPolyline(QPolygonF({m + QPointF(-4, -2), m + QPointF(0, 2), m + QPointF(4, -2)}));
    }
};

static void clearLayout(QLayout *l)
{
    while (auto *i = l->takeAt(0)) {
        if (auto *w = i->widget()) { w->hide(); w->deleteLater(); }
        delete i;
    }
}
static QBoxLayout *boxLayout(QWidget *w, QBoxLayout::Direction d, int spacing, QMargins m = {})
{
    auto *l = new QBoxLayout(d, w);
    l->setContentsMargins(m);
    l->setSpacing(spacing);
    return l;
}

// Two panes: left stays constant; right is the current screen. On narrow windows, a single
// column: "top", "body" and "bottom", which can pin to the bottom so buttons stay within reach
class Sheet : public QWidget
{
public:
    QWidget *top = new QWidget, *body = new QWidget, *bottom = new QWidget;
    QBoxLayout *topLayout = boxLayout(top, QBoxLayout::TopToBottom, 14), *bodyLayout = boxLayout(body, QBoxLayout::TopToBottom, 14), *bottomLayout = boxLayout(bottom, QBoxLayout::TopToBottom, 8);
    std::function<void(bool)> onResizeMode;
    Sheet(int sideWidth, bool stickyFooter, bool right = false) : m_stickyFooter(stickyFooter), m_right(right)
    {
        auto *side = new QWidget, *inner = new QWidget;
        m_side = boxLayout(side, QBoxLayout::TopToBottom, 14, {14, 14, 14, 14});
        m_side->addStretch();
        m_side->addStretch(1);
        m_inner = boxLayout(inner, QBoxLayout::TopToBottom, 14, {18, 16, 18, 16});
        m_inner->addWidget(body, 1);
        m_base = boxLayout(this, QBoxLayout::TopToBottom, 0);
        auto *row = new QHBoxLayout;
        row->setSpacing(0);
        m_base->addLayout(row, 1);
        for (auto [r, w] : {std::pair{&m_sideScroll, side}, std::pair{&m_mainScroll, inner}}) {
            row->addWidget(*r = new QScrollArea);
            (*r)->setWidget(w);
            (*r)->setWidgetResizable(true);
            (*r)->setFrameShape(QFrame::NoFrame);
            (*r)->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            (*r)->setFocusPolicy(Qt::NoFocus);
            (*r)->viewport()->setAutoFillBackground(false);
            w->setAutoFillBackground(false);
        }
        if (right) row->setDirection(QBoxLayout::RightToLeft);
        m_sideScroll->setFixedWidth(sideWidth);
    }
    void insetMessage()
    {
        const int x = qMax(0, (window()->width() - 790) / 2);
        const int y = isNarrow() ? 0 : qMax(0, (window()->height() - 458) / 2);
        m_base->setContentsMargins(x, y, x, y);
    }
    void addFooter(QWidget *footer) { m_base->addWidget(footer); }
    void setCentered(bool on) { m_side->setStretch(0, on ? 1 : 0); }
    void reveal(QWidget *w) { m_mainScroll->ensureWidgetVisible(w, 0, 12); }
    void scrollTop() { m_mainScroll->verticalScrollBar()->setValue(0); m_sideScroll->verticalScrollBar()->setValue(0); }
    bool isNarrow() const { return m_narrow == 1; }
    void setNarrow(bool narrow)
    {
        if (m_narrow == int(narrow)) return;
        m_narrow = narrow;
        auto *focused = window()->focusWidget();
        const bool mine = focused && isAncestorOf(focused);
        if (narrow) {
            m_inner->insertWidget(0, top);
            if (m_stickyFooter) m_base->addWidget(bottom);
            else m_inner->addWidget(bottom);
        } else {
            m_side->insertWidget(1, top);
            m_side->addWidget(bottom);
        }
        bottomLayout->setContentsMargins(narrow && m_stickyFooter ? QMargins(18, 12, 18, 12) : QMargins());
        bottomLayout->setDirection(narrow && m_stickyFooter ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        top->show();
        bottom->show();
        m_sideScroll->setVisible(!narrow);
        if (onResizeMode) onResizeMode(narrow);
        if (mine) focused->setFocus(); // lost it when reparented
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &k = colors();
        QPainter p(this);
        const auto margins = m_base->contentsMargins();
        const bool inset = !margins.isNull();
        p.fillRect(rect(), inset ? k.side : k.bg);
        if (inset) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(k.borderStrong);
            p.setBrush(k.card);
            p.drawRoundedRect(rect().marginsRemoved(margins).adjusted(-1, -1, 1, 1), 14, 14);
            QPainterPath clip;
            clip.addRoundedRect(rect().marginsRemoved(margins), 14, 14);
            p.setClipPath(clip);
        }
        if (!isNarrow()) {
            const QRect side = m_sideScroll->geometry();
            p.fillRect(side, inset ? k.bg : k.side);
            p.fillRect(m_right ? side.left() : side.right(), side.top(), 1, side.height(), k.border);
        } else if (m_stickyFooter) {
            p.fillRect(bottom->geometry(), k.side);
            p.fillRect(0, bottom->y(), width(), 1, k.border);
        }
    }
private:
    QBoxLayout *m_side, *m_inner, *m_base;
    QScrollArea *m_sideScroll, *m_mainScroll;
    bool m_stickyFooter, m_right;
    int m_narrow = -1;
};

static QString systemLabel(const QString &s) { return s.isEmpty() ? QString() : s == "windows" ? QStringLiteral("Windows") : s == "macos" ? QStringLiteral("macOS") : s == "android" ? QStringLiteral("Android") : QStringLiteral("Linux"); }
static QString localSystem()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("macOS");
#else
    const auto s = QSysInfo::prettyProductName();
    return s.left(s.indexOf(" Version ")); // "Windows 11 Version 25H2"
#endif
}
static QString quote(const QString &n) { return Window::tr("“%1”").arg(n); }
static QString monitorCountText(qsizetype n) { return n == 1 ? Window::tr("1 monitor") : Window::tr("%1 monitors").arg(n); }
static QString modeName(Mode m) { return m == Mode::Extend ? Window::tr("Extend") : m == Mode::Mirror ? Window::tr("Mirror") : Window::tr("Mirror and extend"); }
// On a button, "&" marks the mnemonic
static QString escapeMnemonic(QString s) { return s.replace('&', "&&"); }

Window::Card Window::makeCard(const QString &label, const QString &name, const QString &detail)
{
    Card c;
    c.box = new CardBox;
    auto *v = boxLayout(c.box, QBoxLayout::TopToBottom, 4, {12, 11, 12, 11});
    v->addWidget(c.label = new Label(label, 13, true, &Colors::muted));
    v->addWidget(c.name = new Label(name, 15, true));
    v->addWidget(c.detail = new Label(detail, 13, false, &Colors::muted));
    v->addStretch();
    return c;
}

static QWidget *buildStatusRow(Window::StatusRow &q, Button *b)
{
    auto *row = boxLayout(q.box = new QWidget, QBoxLayout::LeftToRight, 12);
    auto *t = new QVBoxLayout;
    t->setSpacing(5);
    t->addWidget(q.text = new Label({}, 14, false));
    t->addWidget(q.bar = new QProgressBar);
    t->addWidget(q.detail = new Label({}, 13, false, &Colors::muted));
    q.bar->setObjectName("files");
    q.bar->setTextVisible(false);
    q.bar->setFixedHeight(8);
    q.bar->setRange(0, 1000);
    row->addLayout(t, 1);
    row->addWidget(q.button = b, 0, Qt::AlignVCenter);
    return q.box;
}

Window::Window(Identity *self, Network *net, const Session::Parts &parts, Updater *updater) : m_self(self), m_net(net), m_parts(parts), m_updater(updater)
{
    setWindowTitle("Pontella");
    m_pages = new QStackedWidget;
    boxLayout(this, QBoxLayout::TopToBottom, 0)->addWidget(m_pages);
    buildMenu();
    buildHome();
    buildSetup();
    buildMessage();
    buildConnected();
    for (auto *h : m_sheets) { m_pages->addWidget(h); h->setNarrow(false); }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme s) { applyTheme(s != Qt::ColorScheme::Light); });
    applyTheme(QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light);
#else
    applyTheme(true);
#endif

    connect(self, &Identity::changed, this, &Window::rebuildLists);
    connect(net, &Network::discoveredChanged, this, &Window::rebuildLists);
    connect(net, &Network::code, this, &Window::promptCode);
    connect(net, &Network::requested, this, &Window::promptRequest);
    connect(net, &Network::opened, this, &Window::onOpened);
    connect(net, &Network::paired, this, [this](const QString &n) { showHome(tr("You can now connect to “%1” from My computers.").arg(n)); });
    connect(net, &Network::closed, this, &Window::onClosed);
    m_retryTimer.setSingleShot(true);
    m_retryTimer.setInterval(700);
    connect(&m_retryTimer, &QTimer::timeout, this, [this] { m_net->connectTo(m_lastPeer, m_lastRole, m_lastMode); });
    m_progressTimer.setInterval(200);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        if (!m_dropClock.isValid() || m_kind != Kind::Dropped || m_pages->currentIndex() != Message) { m_progressTimer.stop(); return; }
        m_retryBar->setValue(int(qMin<qint64>(m_dropClock.elapsed(), RetryMs)));
    });
    // If a monitor is plugged or unplugged while choosing, update the diagram
    const auto screens = [this] { if (m_pages->currentIndex() == Setup) refreshDesk(); };
    connect(qGuiApp, &QGuiApplication::screenAdded, this, screens, Qt::QueuedConnection);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, screens, Qt::QueuedConnection);
    rebuildLists();
    setMinimumSize(480, 480);
    resize(QSize(960, 600).boundedTo(screen()->availableSize() - QSize(40, 80))); // fit on small screens too
}

void Window::applyTheme(bool dark)
{
    setColors(dark);
    setStyleSheet(stylesheet());
    for (auto *w : findChildren<QWidget *>()) w->update();
}

void Window::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    for (auto *h : m_sheets) h->setNarrow(width() < 720);
    m_sheets[Message]->insetMessage();
    updateTabOrder();
}

void Window::buildMenu()
{
    auto *bar = new QMenuBar(this);
    bar->setFont(makeFont(font(), 13, false));
    layout()->setMenuBar(bar);
    auto *settings = bar->addMenu(tr("&Settings"));
    settings->setFont(bar->font());
    m_languages = settings->addMenu(tr("&Language"));
    m_languages->setFont(bar->font());
    auto *group = new QActionGroup(this);
    const auto addLanguage = [&](const QString &name, const QString &code) {
        auto *l = group->addAction(m_languages->addAction(name));
        l->setCheckable(true);
        l->setChecked(m_self->language() == code);
        connect(l, &QAction::triggered, this, [this, code] { if (m_self->language() != code) { m_self->setLanguage(code); Q_EMIT languageChosen(); } });
    };
    addLanguage(tr("Automatic (system language)"), {});
    m_languages->addSeparator();
    for (const auto &l : Language::Names) addLanguage(QString::fromUtf8(l.name), QString::fromLatin1(l.code));
    connect(m_pages, &QStackedWidget::currentChanged, this, &Window::refreshMenu);
    auto *help = bar->addMenu(tr("&Help"));
    help->setFont(bar->font());
#ifdef Q_OS_MACOS
    if (!m_parts.hidden) {
        auto *permissions = help->addAction(tr("Mac permissions"), this, &Window::showMacPermissions);
        connect(m_pages, &QStackedWidget::currentChanged, permissions, [permissions](int page) {
            permissions->setEnabled(page == Home || page == Setup);
        });
        help->addSeparator();
    }
#endif
    if (m_updater && m_updater->available()) {
        m_checkNow = help->addAction(tr("Check for &updates"), this, [this] {
            showHome(tr("Checking for updates…"));
            m_updater->checkNow();
        });
        m_autoCheck = settings->addAction(tr("Check for &updates automatically"));
        m_autoCheck->setCheckable(true);
        m_autoCheck->setChecked(m_self->checkUpdates());
        help->addSeparator();
        connect(m_autoCheck, &QAction::toggled, this, [this](bool on) { m_self->setCheckUpdates(on); m_updater->setEnabled(on); });
        connect(m_updater, &Updater::checked, this, [this](Updater::CheckResult r) {
            if (m_pages->currentIndex() != Home) return;
            if (r == Updater::CheckResult::Failed) { showHome(tr("Could not check for updates. Check the internet connection."), true); return; }
            showHome(r == Updater::CheckResult::UpToDate ? tr("You're up to date: Pontella %1 is the latest version.").arg(QStringLiteral(PONTELLA_VERSION)) : QString());
            m_bannerTimer.start();
        });
        connect(m_updater, &Updater::changed, this, &Window::refreshMenu);
        m_bannerTimer.setSingleShot(true);
        m_bannerTimer.setInterval(8000);
        connect(&m_bannerTimer, &QTimer::timeout, m_pages, [this] { m_banner->hide(); });
    }
    help->addAction(tr("&Report a problem"), this, [] { QDesktopServices::openUrl(QUrl("https://github.com/paell0/pontella/issues/new/choose")); });
    auto *about = new QAction(tr("A&bout Pontella"), help);
    about->setMenuRole(QAction::AboutRole);
    help->addAction(about);
    connect(about, &QAction::triggered, this, [this] {
        auto *b = new QMessageBox(QMessageBox::NoIcon, tr("About Pontella"), "Pontella " PONTELLA_VERSION, QMessageBox::Ok, this);
        b->setInformativeText(tr("Use the monitors, keyboard and mouse of another computer.") + "<br><br><a href=\"https://github.com/paell0/pontella\">github.com/paell0/pontella</a><br>GPL-3.0-or-later");
        QPixmap logo(":/icons/pontella-256.png");
        logo.setDevicePixelRatio(logo.width() / 56.);
        b->setIconPixmap(logo);
        b->setAttribute(Qt::WA_DeleteOnClose);
        b->open();
    });
}

// Never during a session or while pairing: it would leave that screen
void Window::refreshMenu()
{
    m_languages->setEnabled(m_pages->currentIndex() == Home);
    if (m_checkNow) m_checkNow->setEnabled(m_pages->currentIndex() == Home && m_updater->state() != Updater::State::Downloading && m_updater->state() != Updater::State::Installing);
}

#ifdef Q_OS_MACOS
void Window::closeEvent(QCloseEvent *e)
{
    // Independent video windows must not keep an unattended session alive.
    m_retryTimer.stop();
    m_dropClock.invalidate();
    if (m_net->link()) m_net->closeLink();
    QWidget::closeEvent(e);
}

bool Window::checkMacPermissions(Role role)
{
    if (role != Role::Use || !m_queryPermissions) return true;
    const auto [screen, control] = m_queryPermissions();
    if (screen && control) return true;
    showMacPermissions();
    return false;
}

void Window::showMacPermissions()
{
    auto *d = new QDialog(this);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->setObjectName("macPermissions");
    d->setWindowTitle(tr("Mac permissions"));
    d->setFixedWidth(480);
    auto *v = boxLayout(d, QBoxLayout::TopToBottom, 12, {20, 20, 20, 20});
    v->addWidget(new Label(tr("Use another computer’s monitors"), 16, true));
    v->addWidget(new Label(tr("Screen Recording shares your Mac’s screen and audio. Accessibility lets the other computer control your Mac during the session."), 14, false, &Colors::muted));
    auto *screen = new Button({});
    auto *control = new Button({});
    v->addWidget(screen);
    v->addWidget(control);
    const auto refresh = [this, screen, control] {
        const auto [recording, access] = m_queryPermissions();
        screen->setEnabled(!recording);
        control->setEnabled(!access);
        screen->setText(recording ? tr("Screen recording allowed") : tr("Allow screen recording"));
        control->setText(access ? tr("Accessibility allowed") : tr("Allow accessibility"));
    };
    connect(screen, &QPushButton::clicked, d, &Mac::requestRecording);
    connect(control, &QPushButton::clicked, d, &Mac::requestControl);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, d, [refresh](Qt::ApplicationState s) {
        if (s == Qt::ApplicationActive) refresh();
    });
    refresh();
    v->addWidget(new Label(tr("Quit and reopen Pontella after changing permissions."), 13, false, &Colors::muted));
    v->addWidget(new Label(tr("Lend your Mac’s monitors"), 16, true));
    v->addWidget(new Label(tr("Press Control + Option + Esc to return to your Mac. Camera and microphone access will be requested when needed."), 14, false, &Colors::muted));
    auto *done = new Button(tr("Close"), Button::Primary);
    v->addWidget(done);
    connect(done, &QPushButton::clicked, d, &QDialog::accept);
    done->setDefault(true);
    done->setFocus();
    d->ensurePolished();
    d->setFixedHeight(v->totalHeightForWidth(d->width()));
    d->open();
}
#endif

void Window::buildHome()
{
    auto *h = new Sheet(302, false);
    m_sheets << h;
    auto *footer = new QWidget;
    footer->setObjectName("localComputer");
    auto *row = boxLayout(footer, QBoxLayout::LeftToRight, 12, {20, 12, 20, 12});
    auto *local = new QHBoxLayout;
    local->addWidget(new Icon(Icon::Computer, {25, 25}, &Colors::muted));
    auto *name = new Label(m_self->name(), 14, true);
    name->setToolTip("<qt>" + m_self->name().toHtmlEscaped() + "</qt>");
    local->addWidget(name, 1);
    local->addWidget(m_addresses = new Label({}, 12, false, &Colors::muted), 1);
    row->addLayout(local, 1);
    h->addFooter(footer);
    refreshAddresses();
    m_addressTimer.setInterval(10000);
    connect(&m_addressTimer, &QTimer::timeout, this, &Window::refreshAddresses);
    m_addressTimer.start();
#ifdef Q_OS_MACOS
    if (!m_parts.hidden) {
        m_queryPermissions = [] { return MacPermissions{Mac::canRecord(), Mac::canControl()}; };
        local->addWidget(m_permissionsBtn = new Button(tr("Mac permissions")));
        connect(m_permissionsBtn, &QPushButton::clicked, this, &Window::showMacPermissions);
    }
#endif
    auto *vc = boxLayout(m_camBox = new QWidget, QBoxLayout::LeftToRight, 9);
    vc->addWidget(new Icon(Icon::Camera, {16, 16}, &Colors::muted));
    vc->addWidget(new Label(tr("Camera you lend"), 13, false, &Colors::muted));
    auto *combo = new ComboBox;
    m_camCombo = combo;
    vc->addWidget(combo, 1);
    m_camCombo->setAccessibleName(tr("Camera you lend"));
#ifdef Q_OS_MACOS
    // Discover devices only when choosing one or restoring an explicit choice.
    if (m_net->canDo(Role::Lend) && m_parts.camera) {
        combo->refresh = [this, combo] {
            combo->clear();
            combo->addItem(tr("System default"), QString());
            for (const auto &u : Camera::list()) combo->addItem(u.name, u.id);
            const auto saved = m_self->camera();
            if (!saved.isEmpty() && combo->findData(saved) < 0)
                combo->addItem(tr("Selected camera unavailable"), saved);
            combo->setCurrentIndex(saved.isEmpty() ? 0 : combo->findData(saved));
        };
        if (m_self->camera().isEmpty()) combo->addItem(tr("System default"), QString());
        else combo->refresh();
    }
    m_camBox->setVisible(combo->count() > 0);
#else
    if (m_net->canDo(Role::Lend) && m_parts.camera) for (const auto &u : Camera::list()) m_camCombo->addItem(u.name, u.id);
    m_camCombo->setCurrentIndex(m_camCombo->count() ? qMax(0, m_camCombo->findData(m_self->camera())) : -1);
    m_camBox->setVisible(m_camCombo->count() > 1);
#endif
    connect(m_camCombo, &QComboBox::activated, this, [this] { m_self->selectCamera(m_camCombo->currentData().toString()); });
    row->addWidget(m_camBox, 1);
    auto *vb = boxLayout(m_banner = new CardBox, QBoxLayout::LeftToRight, 10, {12, 10, 12, 10});
    vb->addWidget(m_bannerText = new Label({}, 13, false));
    m_banner->hide();
    h->bodyLayout->addWidget(m_banner);
    if (m_updater && m_updater->available()) {
        auto *t = new CardBox(&Colors::accentSoft, &Colors::accentBorder);
        boxLayout(t, QBoxLayout::TopToBottom, 0, {12, 12, 12, 12})->addWidget(buildStatusRow(m_updateRow, new Button({}, Button::Primary)));
        h->bodyLayout->addWidget(t);
        connect(m_updateRow.button, &QPushButton::clicked, this, [this] { if (m_updater->state() == Updater::State::Downloading) m_updater->cancel(); else if (!m_net->link()) m_updater->install(); });
        connect(m_updater, &Updater::changed, this, &Window::refreshUpdate);
        connect(m_net, &Network::opened, m_updater, &Updater::cancel, Qt::UniqueConnection); // never during a session
    }
    const auto addSection = [h](QWidget *&box, const QString &t, QLabel *&count, QVBoxLayout *&list) {
        auto *v = boxLayout(box = new QWidget, QBoxLayout::TopToBottom, 8);
        auto *heading = new QWidget;
        auto *f = boxLayout(heading, QBoxLayout::LeftToRight, 4);
        f->addWidget(new Label(t, 17, true), 1);
        f->addWidget(count = new Label({}, 13, false, &Colors::muted));
        v->addWidget(heading);
        v->addLayout(list = new QVBoxLayout);
        list->setSpacing(4);
        h->topLayout->addWidget(box);
    };
    addSection(m_pairedBox, tr("My computers"), m_pairedCount, m_pairedList);
    addSection(m_nearbyBox, tr("On this network"), m_nearbyCount, m_nearbyList);
    auto *ve = boxLayout(m_empty = new QWidget, QBoxLayout::TopToBottom, 12, {10, 10, 10, 10});
    ve->addStretch();
    for (auto *l : {new Label(tr("No computers in your list yet"), 18, true), new Label(tr("Open Pontella on the other computer, on this same network, and it will show up here so you can pair them once. If it doesn't, type its IP address."), 14, false, &Colors::muted)}) { l->setAlignment(Qt::AlignCenter); ve->addWidget(l); }
    ve->addStretch();
    h->bodyLayout->addWidget(m_empty, 1);
    auto *detail = boxLayout(m_detail = new QWidget, QBoxLayout::TopToBottom, 10);
    auto *header = new QHBoxLayout;
    header->addSpacing(65);
    header->addWidget(m_homeName = new Label({}, 26, true), 1);
    m_homeName->setAlignment(Qt::AlignCenter);
    header->addWidget(m_forgetBtn = new Button(tr("Forget"), Button::Flat));
    detail->addLayout(header);
    auto *status = new QHBoxLayout;
    status->addStretch();
    status->addWidget(m_homeStatus = new Badge({}, &Colors::onlineText, &Colors::onlineSoft, true));
    status->addWidget(m_homeInfo = new Label({}, 13, false, &Colors::muted));
    status->addStretch();
    detail->addLayout(status);
    detail->addWidget(m_homeDesk = new Desk, 1);
    detail->addWidget(m_homeIcon = new Icon(Icon::Computer, {68, 68}, &Colors::muted), 1, Qt::AlignCenter);
    detail->addWidget(m_previous = new Label({}, 14, false, &Colors::muted));
    m_previous->setAlignment(Qt::AlignCenter);
    auto *actions = new QHBoxLayout;
    actions->addStretch();
    actions->addWidget(m_homeAction = new Button({}, Button::Primary));
    actions->addWidget(m_changeMode = new Button(tr("Change mode")));
    actions->addStretch();
    detail->addLayout(actions);
    auto *permission = boxLayout(m_permission = new QWidget, QBoxLayout::LeftToRight, 8);
    permission->addWidget(m_permissionText = new Label({}, 13, false, &Colors::warnText), 1);
    permission->addWidget(m_askBtn = new Button(tr("Ask again"), Button::Flat));
    detail->addWidget(m_permission);
    h->bodyLayout->addWidget(m_detail, 1);
    h->bottomLayout->addWidget(m_ipBtn = new Button(tr("Pair by IP")));
    auto *ip = new QWidget;
    auto *vi = boxLayout(ip, QBoxLayout::LeftToRight, 7);
    vi->addWidget(m_addrEdit = new QLineEdit, 1);
#ifdef Q_OS_MACOS
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#else
    QFont mono(m_addrEdit->font());
    mono.setFamilies({"Cascadia Mono", "Consolas", "Ubuntu Mono", "Noto Sans Mono", "monospace"});
#endif
    m_addrEdit->setFont(makeFont(mono, 13, false));
    m_addrEdit->setPlaceholderText("192.168.1.20");
    m_addrEdit->setAccessibleName(tr("IP address of the other computer"));
    m_addrEdit->setFixedHeight(36);
    vi->addWidget(m_pairBtn = new Button(tr("Pair")));
    m_pairBtn->setAccessibleName(tr("Pair with that IP address"));
    h->bottomLayout->addWidget(ip);
    ip->hide();
    connect(m_ipBtn, &QPushButton::clicked, this, [this, ip] {
        ip->setVisible(ip->isHidden());
        if (ip->isVisible()) m_addrEdit->setFocus();
    });
    connect(m_pairBtn, &QPushButton::clicked, this, &Window::pairManual);
    connect(m_addrEdit, &QLineEdit::returnPressed, this, &Window::pairManual);
    h->onResizeMode = [this, row, detail](bool narrow) {
        detail->setSpacing(narrow ? 6 : 10);
        m_homeDesk->setMaximumHeight(narrow ? 92 : 214);
        arrangeComputers();
        row->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        row->setSpacing(narrow ? 6 : 12);
    };
    if (m_updater && m_updater->available()) refreshUpdate();
    const auto selected = [this] { return m_homeKey.startsWith('p') ? m_self->peer(QByteArray::fromHex(m_homeKey.mid(1).toLatin1())) : nullptr; };
    connect(m_forgetBtn, &QPushButton::clicked, this, [this, selected] {
        const auto *e = selected();
        if (!e) return;
        m_dialingName = e->name;
        showMessage(Kind::Forget, tr("Forget “%1”?").arg(e->name), tr("To connect them again you will have to pair them again."), tr("Forget"), tr("Cancel"), e->system);
        m_onYes = [this, h = e->fingerprint] { m_lastDisplays.remove(h); m_self->forget(h); showHome(); };
    });
    connect(m_askBtn, &QPushButton::clicked, this, [this, selected] {
        if (const auto *e = selected()) { auto c = *e; c.autoAccept = {}; m_self->save(c); }
    });
    connect(m_changeMode, &QPushButton::clicked, this, [this, selected] {
        if (const auto *e = selected()) openSetup(e->fingerprint);
    });
    connect(m_homeAction, &QPushButton::clicked, this, [this, selected] {
        if (m_net->link()) return;
        if (const auto *e = selected()) {
            if (canRepeat(*e)) dialPeer(e->fingerprint, e->role == toText(Role::Lend) ? Role::Lend : Role::Use, e->mode);
            else openSetup(e->fingerprint);
            return;
        }
        for (const auto &v : m_net->discovered()) if ("d" + v.id == m_homeKey) {
            m_dialingName = v.name;
            m_forSession = false;
            showWaiting(tr("Calling “%1”…").arg(v.name), tr("Pontella has to be open on the other computer."), v.system);
            m_net->pair(v.address, v.port);
            return;
        }
    });
}

void Window::buildSetup()
{
    auto *h = new Sheet(316, true, true);
    m_sheets << h;
    h->topLayout->setSpacing(11);
    auto *f = new QHBoxLayout;
    auto *back = new Button(tr("← Back"), Button::Flat);
    back->setAccessibleName(tr("Back"));
    f->addWidget(back);
    f->addStretch();
    f->addWidget(m_lastUsed = new Badge(tr("Last used"), &Colors::accentText, &Colors::accentSoft, false, &Colors::accentBorder));
    h->bodyLayout->addLayout(f);
    auto *v = new QVBoxLayout;
    v->setSpacing(1);
    v->addWidget(new Label(tr("Connect to"), 13, false, &Colors::muted));
    v->addWidget(m_setupPeer = new Label({}, 23, true));
    f->insertLayout(1, v, 1);
    // Each group in its own container so radios in one don't uncheck the other
    const auto addGroup = [h](Label *title, QBoxLayout::Direction d) {
        auto *v = new QVBoxLayout;
        v->setSpacing(6);
        v->addWidget(title);
        auto *w = new QWidget;
        w->setAccessibleName(title->text());
        auto *l = boxLayout(w, d, 6);
        v->addWidget(w);
        h->topLayout->addLayout(v);
        return l;
    };
    auto *directionTitle = new Label(tr("Direction"), 16, true);
    auto *gd = addGroup(directionTitle, QBoxLayout::LeftToRight);
    gd->addWidget(m_dirRadio[0] = new Option<QRadioButton>(tr("Use its monitors"), false), 1);
    gd->addWidget(m_dirRadio[1] = new Option<QRadioButton>(tr("Lend it mine"), false), 1);
    auto *modeTitle = new Label(tr("Display mode"), 16, true);
    auto *gm = addGroup(modeTitle, QBoxLayout::TopToBottom);
    for (int i = 0; i < 3; ++i) gm->addWidget(m_modeRadio[i] = new Option<QRadioButton>(modeName(Mode(i)), true, i), 1);
    h->bottomLayout->addWidget(m_connectBtn = new Button(tr("Connect now"), Button::Primary, true));

    h->bodyLayout->setSpacing(12);
    h->bodyLayout->addStretch();
    h->bodyLayout->addWidget(m_desk = new Desk, 3);
    h->bodyLayout->addWidget(m_explain = new Label({}, 14, false, &Colors::muted));
    m_explain->setAlignment(Qt::AlignCenter);
    h->bodyLayout->addStretch();
    auto *share = new CardBox(&Colors::bg, &Colors::border);
    auto *info = boxLayout(share, QBoxLayout::LeftToRight, 12, {12, 12, 12, 12});
    info->addWidget(new Icon(Icon::Computer, {23, 23}, &Colors::muted));
    info->addWidget(m_sharing = new Label({}, 14, false), 1);
    h->onResizeMode = [this, h, gm, share, info, directionTitle, modeTitle](bool narrow) {
        directionTitle->setVisible(!narrow);
        modeTitle->setVisible(!narrow);
        info->setContentsMargins(narrow ? QMargins(8, 6, 8, 6) : QMargins(12, 12, 12, 12));
        gm->setDirection(narrow ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        // Keep the sharing notice above the fold, even with a scrollable preview.
        if (narrow) h->bodyLayout->insertWidget(1, share);
        else h->bodyLayout->addWidget(share);
        h->bodyLayout->setSpacing(narrow ? 6 : 12);
        m_desk->setMaximumHeight(narrow ? 100 : 198);
    };
    connect(back, &QPushButton::clicked, this, [this] { showHome(); });
    for (auto *r : {m_dirRadio[0], m_dirRadio[1], m_modeRadio[0], m_modeRadio[1], m_modeRadio[2]}) connect(r, &QRadioButton::toggled, this, [this](bool on) { if (on) refreshDesk(); });
    connect(m_connectBtn, &QPushButton::clicked, this, [this] {
        if (!m_self->peer(m_selected)) { showHome(); return; }
        dialPeer(m_selected, chosenRole(), chosenMode());
    });
}

void Window::buildMessage()
{
    auto *h = new Sheet(230, false);
    m_sheets << h;
    h->topLayout->setSpacing(12);
    m_statusCard = makeCard(tr("Status"), {}, {});
    static_cast<CardBox *>(m_statusCard.box)->set(&Colors::warnSoft, &Colors::warnBorder);
    static_cast<Label *>(m_statusCard.label)->setColor(&Colors::warnText);
    m_selfCard = makeCard(tr("This computer"), m_self->name(), localSystem());
    m_peerCard = makeCard({}, {}, {});
    m_selfBottomCard = makeCard(tr("This computer"), m_self->name(), localSystem());
    h->topLayout->addWidget(m_statusCard.box, 1);
    h->topLayout->addWidget(m_selfCard.box, 1);
    h->topLayout->addWidget(m_arrowIcon = new Icon(Icon::Arrow, {20, 20}), 0, Qt::AlignCenter);
    h->topLayout->addWidget(m_peerCard.box, 1);
    h->bottomLayout->addWidget(m_selfBottomCard.box);
    auto *vq = boxLayout(m_whoBox = new QWidget, QBoxLayout::TopToBottom, 10);
    vq->addWidget(new Icon(Icon::Computer, {44, 44}, &Colors::muted), 0, Qt::AlignCenter);
    vq->addWidget(m_whoName = new Label({}, 18, true));
    vq->addWidget(m_whoSystem = new Label({}, 13, false, &Colors::muted));
    vq->addWidget(m_pairedBadge = new Badge(tr("Paired"), &Colors::onlineText, &Colors::onlineSoft, true), 0, Qt::AlignCenter);
    h->topLayout->addWidget(m_whoBox, 1);

    h->bodyLayout->addStretch();
    h->bodyLayout->addWidget(m_kicker = new Label(tr("Incoming request"), 13, true, &Colors::accentText));
    auto *f = new QHBoxLayout;
    f->setSpacing(10);
    f->addWidget(m_warnIcon = new Icon(Icon::Warning, {26, 26}, &Colors::warn), 0, Qt::AlignTop);
    f->addWidget(m_msgTitle = new Label({}, 23, true), 1);
    h->bodyLayout->addLayout(f);
    auto *vc = boxLayout(m_codeBox = new CardBox(&Colors::card, &Colors::accent, nullptr, false, 2), QBoxLayout::TopToBottom, 0, {14, 18, 14, 18});
    vc->addWidget(m_codeLabel = new QLabel);
    m_codeLabel->setObjectName("code");
    m_codeLabel->setTextFormat(Qt::PlainText);
    m_codeLabel->setAlignment(Qt::AlignCenter);
#ifdef Q_OS_MACOS
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#else
    QFont mono(m_codeLabel->font());
    mono.setFamilies({"Cascadia Mono", "Consolas", "Ubuntu Mono", "Noto Sans Mono", "monospace"});
#endif
    mono.setLetterSpacing(QFont::AbsoluteSpacing, 6);
    m_codeLabel->setFont(makeFont(mono, 40, true));
    m_codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    h->bodyLayout->addWidget(m_codeBox);
    h->bodyLayout->addWidget(m_msgText = new Label({}, 14, false, &Colors::muted));
    h->bodyLayout->addWidget(m_retryBar = new QProgressBar);
    m_retryBar->setRange(0, RetryMs);
    m_retryBar->setTextVisible(false);
    m_retryBar->setFixedHeight(10);
    m_retryBar->setAccessibleName(tr("Time spent trying to reconnect"));
    h->bodyLayout->addWidget(m_hintLabel = new Label(tr("Check that it is still on, awake and on the same network."), 13, false, &Colors::muted));
    h->bodyLayout->addWidget(m_rememberCheck = new Option<QCheckBox>(QString()));
    h->bodyLayout->addWidget(m_revokeHint = new Label(tr("To undo this, select the computer in My computers and choose Ask again."), 13, false, &Colors::muted));
    f = new QHBoxLayout;
    f->setSpacing(10);
    f->addStretch();
    f->addWidget(m_noBtn = new Button({}));
    f->addWidget(m_yesBtn = new Button({}, Button::Primary));
    h->bodyLayout->addLayout(f);
    h->bodyLayout->addStretch();
    m_acceptDelay.setSingleShot(true);
    m_acceptDelay.setInterval(800);
    connect(&m_acceptDelay, &QTimer::timeout, this, [this] { m_yesBtn->setEnabled(true); });
    connect(m_yesBtn, &QPushButton::clicked, this, [this] { if (const auto f = m_onYes) f(); });
    connect(m_noBtn, &QPushButton::clicked, this, [this] { if (m_updater && m_dropClock.isValid()) m_updater->checkIfEnabled(); m_dropClock.invalidate(); m_retryTimer.stop(); if (m_net->link()) m_net->closeLink(); else showHome(); });
    h->onResizeMode = [=, this](bool narrow) {
        for (auto *l : {h->topLayout, vq}) l->setDirection(narrow ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        m_arrowIcon->setHorizontal(narrow);
        for (auto *l : {m_whoName, m_whoSystem}) l->setAlignment(narrow ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter);
        h->bottom->setVisible(!narrow && m_kind == Kind::Dropped); // redundant in single-column layout: it's this same computer
    };
}

void Window::buildConnected()
{
    auto *h = new Sheet(312, true, true);
    m_sheets << h;
    auto *v = boxLayout(m_inUseBox = new CardBox(&Colors::dangerSoft, &Colors::dangerBorder, &Colors::danger), QBoxLayout::TopToBottom, 8, {12, 12, 12, 12});
    v->addWidget(new Label(tr("In use now"), 13, true, &Colors::dangerText));
    const auto addUsage = [v](QWidget *&box, Icon::Kind k, QLabel *&t) {
        auto *f = boxLayout(box = new QWidget, QBoxLayout::LeftToRight, 8);
        f->addWidget(new Icon(k, {16, 16}, &Colors::dangerText), 0, Qt::AlignTop);
        f->addWidget(t = new Label({}, 13, true, &Colors::dangerText), 1);
        v->addWidget(box);
    };
    addUsage(m_camRow, Icon::Camera, m_camText);
    v->addWidget(m_camWhich = new Label({}, 13, false, &Colors::dangerText));
    addUsage(m_micRow, Icon::Mic, m_micText);
    h->topLayout->addWidget(m_inUseBox);
    v = boxLayout(m_controlBox = new QWidget, QBoxLayout::TopToBottom, 5, {4, 6, 4, 6});
    v->addWidget(m_controlTitle = new Label({}, 16, true));
    v->addWidget(m_mouseCheck = new Option<QCheckBox>(tr("Mouse"), true, MouseIcon));
    v->addWidget(m_keyboardCheck = new Option<QCheckBox>(tr("Keyboard"), true, KeyboardIcon));
    v->addWidget(m_clipCheck = new Option<QCheckBox>(tr("Clipboard"), true, ClipboardIcon));
    v->addWidget(m_controlNote = new Label({}, 13, false, &Colors::muted));
    v->addWidget(m_clipNote = new Label({}, 13, false, &Colors::muted));
    h->topLayout->addWidget(m_controlBox);
    h->bottomLayout->addWidget(m_switchBtn = new Button({}, Button::Primary, true), 1);
    h->bottomLayout->addWidget(m_disconnectBtn = new Button(tr("Disconnect"), Button::Danger, true), 1);

    auto *f = new QHBoxLayout;
    auto *vn = new QVBoxLayout;
    vn->setSpacing(0);
    vn->addWidget(m_stateLabel = new Badge({}, &Colors::onlineText, &Colors::onlineSoft, true));
    vn->addWidget(m_connectedPeer = new Label({}, 24, true));
    f->addLayout(vn, 1);
    f->addWidget(m_activeMode = new Label({}, 14, false, &Colors::muted));
    h->bodyLayout->addLayout(f);
    v = boxLayout(m_filesBox = new CardBox(&Colors::card, &Colors::accentBorder), QBoxLayout::TopToBottom, 12, {12, 12, 12, 12});
    const auto addRow = [v](StatusRow &q, Button *b) { v->addWidget(buildStatusRow(q, b)); };
    addRow(m_recvRow, new Button(tr("Cancel")));
    addRow(m_sendingRow, new Button(tr("Cancel")));
    addRow(m_pendingRow, new Button(tr("Send"), Button::Primary));
    addRow(m_noticeRow, new Button(tr("Put on clipboard")));
    m_pendingRow.bar->hide();
    m_noticeRow.bar->hide();
    h->bodyLayout->addWidget(m_filesBox);
    const auto bindFileAction = [this](const StatusRow &q, void (FileTransfer::*fn)()) { connect(q.button, &QPushButton::clicked, this, [this, fn] { if (m_session && m_session->fileTransfer()) (m_session->fileTransfer()->*fn)(); }); };
    bindFileAction(m_recvRow, &FileTransfer::cancelReceive);
    bindFileAction(m_sendingRow, &FileTransfer::cancelSend);
    bindFileAction(m_pendingRow, &FileTransfer::sendPending);
    bindFileAction(m_noticeRow, &FileTransfer::pasteAside);
    connect(m_clipCheck, &QCheckBox::clicked, this, [this](bool on) { if (m_session) m_session->setShareClipboard(on); });
    v = boxLayout(m_layoutBox = new QWidget, QBoxLayout::TopToBottom, 8);
    v->addStretch();
    v->addWidget(m_activeDesk = new Desk, 4);
    v->addWidget(m_summaryLabel = new Label({}, 14, false, &Colors::muted));
    m_summaryLabel->setAlignment(Qt::AlignCenter);
    v->addStretch();
    h->bodyLayout->addWidget(m_layoutBox, 1);
#ifdef Q_OS_MACOS
    v = boxLayout(m_remoteDevices = new CardBox, QBoxLayout::TopToBottom, 8, {12, 12, 12, 12});
    v->addWidget(m_cameraBtn = new Button({}));
    v->addWidget(m_cameraWarning = new Label(tr("No video received. Check the camera and its permissions on the other computer."), 13, false, &Colors::warnText));
    h->bodyLayout->addWidget(m_remoteDevices);
    connect(m_cameraBtn, &QPushButton::clicked, this, [this] {
        if (m_session) m_session->showCamera(!m_session->cameraActive());
    });
#endif
    v = boxLayout(m_shortcutBox = new CardBox(&Colors::bg, &Colors::border), QBoxLayout::TopToBottom, 8, {14, 12, 14, 12});
    auto *ft = boxLayout(m_keysBox = new QWidget, QBoxLayout::LeftToRight, 8);
#ifdef Q_OS_MACOS
    ft->addWidget(new Keycap("Control"));
    ft->addWidget(new Label("+", 13, true, &Colors::accentText));
    ft->addWidget(new Keycap(tr("Option")));
    ft->addWidget(new Label("+", 13, true, &Colors::accentText));
    ft->addWidget(new Keycap("Esc"));
#else
    ft->addWidget(new Keycap(tr("Left Ctrl")));
    ft->addWidget(new Label("+", 13, true, &Colors::accentText));
    ft->addWidget(new Keycap(tr("Right Ctrl")));
#endif
    ft->addStretch();
    v->addWidget(m_keysBox);
    v->addWidget(m_switchHint = new Label({}, 14, true));
    v->addWidget(m_controlLabel = new Label({}, 13, false, &Colors::muted));
    h->bodyLayout->addWidget(m_shortcutBox);
    h->onResizeMode = [this, h](bool narrow) {
        m_activeDesk->setMaximumHeight(narrow ? 120 : 198);
        const bool visible = !m_controlBox->isHidden();
        if (narrow) h->bodyLayout->addWidget(m_controlBox);
        else h->topLayout->addWidget(m_controlBox);
        m_controlBox->setVisible(visible);
    };
    for (auto *q : {m_mouseCheck, m_keyboardCheck}) connect(q, &QCheckBox::clicked, this, [this] { if (m_session) m_session->allowInput(m_mouseCheck->isChecked(), m_keyboardCheck->isChecked()); });
    connect(m_switchBtn, &QPushButton::clicked, this, [this] { if (m_session) m_session->switchControl(true); });
    connect(m_disconnectBtn, &QPushButton::clicked, this, [this] { if (m_net->link()) m_net->closeLink(); else showHome(); });
}

void Window::updateTabOrder()
{
    QList<QWidget *> order;
    for (auto *v : {m_pairedList, m_nearbyList})
        for (int i = 0; i < v->count(); ++i)
            if (auto *b = qobject_cast<QPushButton *>(v->itemAt(i)->widget())) order << b;
    auto *h = m_sheets[Home];
    const QList<QWidget *> ip{m_ipBtn, m_addrEdit, m_pairBtn};
    if (!h->isNarrow()) order << ip;
    if (m_checkNow) order << m_updateRow.button;
    order << m_forgetBtn << m_homeAction << m_changeMode << m_askBtn;
    if (h->isNarrow()) order << ip;
#ifdef Q_OS_MACOS
    if (m_permissionsBtn) order << m_permissionsBtn;
#endif
    order.prepend(m_camCombo);
    for (int i = 1; i < order.size(); ++i) setTabOrder(order[i - 1], order[i]);
}

void Window::refreshUpdate()
{
    using S = Updater::State;
    using E = Updater::Error;
    const auto s = m_updater->state();
    const auto e = m_updater->error();
    m_updateRow.box->parentWidget()->setVisible(s != S::Idle);
    // While installing, neither call nor accept anyone
    m_net->setBusy(s == S::Installing);
    for (auto *w : std::initializer_list<QWidget *>{m_pairedBox, m_nearbyBox, m_addrEdit, m_pairBtn, m_ipBtn, m_detail}) w->setEnabled(s != S::Installing);
    if (s == S::Idle) return;
    m_updateRow.text->setText(s == S::Available ? tr("A new version is available: Pontella %1").arg(m_updater->version()) : s == S::Downloading ? tr("Downloading Pontella %1…").arg(m_updater->version()) : tr("Installing Pontella %1…").arg(m_updater->version()));
    m_updateRow.bar->setVisible(s == S::Downloading);
    m_updateRow.bar->setValue(int(m_updater->received() * 1000 / qMax<qint64>(1, m_updater->totalBytes())));
    m_updateRow.detail->setText(s == S::Downloading ? tr("You can keep using Pontella.") : s == S::Installing ? tr("Your system will ask for permission. Pontella will reopen on its own when it finishes.")
        : e == E::Network ? tr("It could not be downloaded. Check the internet connection.") : e == E::Signature ? tr("The download is damaged or does not come from Pontella: it was not installed.") : e == E::Install ? tr("It was not installed. Try again, and accept when your system asks for permission.")
        : tr("Pontella will close for a moment. Update the other computer too."));
    static_cast<Label *>(m_updateRow.detail)->setColor(s == S::Available && e != E::None ? &Colors::warnText : &Colors::muted);
    m_updateRow.button->setText(s == S::Downloading ? tr("Cancel") : e != E::None ? tr("Try again") : tr("Update"));
    m_updateRow.button->setVisible(s != S::Installing);
}

void Window::refreshAddresses()
{
    if (m_pages->currentIndex() > Home) return;
    QStringList addresses;
    if (!m_parts.hidden) {
        for (const auto &i : QNetworkInterface::allInterfaces()) {
            if (!(i.flags() & QNetworkInterface::IsUp) || (i.flags() & QNetworkInterface::IsLoopBack)) continue;
            for (const auto &entry : i.addressEntries()) {
                const auto a = entry.ip();
                if (a.protocol() != QAbstractSocket::IPv4Protocol || a.isLoopback() || a.isLinkLocal()) continue;
                if (i.type() == QNetworkInterface::Wifi || i.type() == QNetworkInterface::Ethernet)
                    addresses.prepend(a.toString());
                else addresses.append(a.toString());
            }
        }
    }
    addresses.removeDuplicates();
    m_addresses->setText(addresses.isEmpty() ? tr("This computer") : tr("This computer") + " · " + addresses.first());
    m_addresses->setToolTip(addresses.join("\n"));
    m_addresses->setAccessibleDescription(addresses.join(", "));
}

bool Window::canRepeat(const Peer &peer) const
{
    if (peer.role != toText(Role::Lend) && peer.role != toText(Role::Use)) return false;
    const auto role = peer.role == toText(Role::Lend) ? Role::Lend : Role::Use;
#ifdef Q_OS_MACOS
    if (!m_parts.hidden && role == Role::Use && peer.mode != Mode::Mirror && !Mac::hasVirtualDisplays()) return false;
#endif
    return m_net->canDo(role);
}

void Window::selectComputer(const QString &key)
{
    m_homeKey = key;
    for (auto *v : {m_pairedList, m_nearbyList})
        for (int i = 0; i < v->count(); ++i)
            if (auto *button = qobject_cast<QPushButton *>(v->itemAt(i)->widget()))
                button->setChecked(button->property("key").toString() == key);
    const auto *e = key.startsWith('p') ? m_self->peer(QByteArray::fromHex(key.mid(1).toLatin1())) : nullptr;
    Discovered nearby;
    if (!e) for (const auto &v : m_net->discovered()) if ("d" + v.id == key) { nearby = v; break; }
    m_detail->setVisible(e || !nearby.id.isEmpty());
    if (!e && nearby.id.isEmpty()) return;
    const auto name = e ? e->name : nearby.name;
    const auto system = e ? e->system : nearby.system;
    const bool online = !e || m_net->findDiscovered(e->fingerprint);
    m_homeName->setText(name);
    m_homeInfo->setText(systemLabel(system) + (e ? QString() : " · " + nearby.address));
    static_cast<Badge *>(m_homeStatus)->set(!e ? tr("New computer") : online ? tr("Online") : tr("Not seen now"),
        !e ? &Colors::accentText : online ? &Colors::onlineText : &Colors::muted,
        !e ? &Colors::accentSoft : online ? &Colors::onlineSoft : &Colors::offlineSoft);
    m_forgetBtn->setVisible(e != nullptr);
    m_forgetBtn->setAccessibleName(tr("Forget “%1”").arg(name));
    const bool canConnect = m_net->canDo(Role::Use) || m_net->canDo(Role::Lend);
    const bool repeat = e && canRepeat(*e);
    const bool hasLast = e && (e->role == toText(Role::Lend) || e->role == toText(Role::Use));
    m_homeIcon->setVisible(!hasLast);
    m_homeDesk->setVisible(hasLast);
    if (hasLast) {
        const auto role = e->role == toText(Role::Lend) ? Role::Lend : Role::Use;
        const int known = m_lastDisplays.value(e->fingerprint);
        m_homeDesk->showLayout(m_self->name(), name, role, e->mode, known, !known);
        m_homeDesk->setAccessibleName(tr("Last used") + " · " + modeName(e->mode));
    }
    m_changeMode->setVisible(repeat);
    m_homeAction->setVisible(!e || canConnect);
    m_homeAction->setText(e ? tr("Connect") : tr("Pair"));
    m_homeAction->setAccessibleName((e ? tr("Connect to “%1”") : tr("Pair with “%1”")).arg(name));
    QString last;
    if (hasLast && canConnect) last = tr("Last used") + " · " + (e->role == toText(Role::Lend) ? tr("You lend your monitors") : tr("You use its monitors")) + " · " + modeName(e->mode);
    else if (e && !canConnect) last = tr("This computer can't lend its monitors or use another one's yet.");
    m_previous->setText(last);
    m_previous->setVisible(!last.isEmpty());
    m_homeAction->setAccessibleDescription(last);
    const bool lends = e && e->autoAccept[int(Role::Lend)], uses = e && e->autoAccept[int(Role::Use)];
    m_permission->setVisible(lends || uses);
    m_permissionText->setText(lends && uses ? tr("Connects without asking") : uses ? tr("Controls this computer without asking") : tr("Uses your monitors without asking"));
    m_askBtn->setAccessibleName(tr("Ask again when “%1” calls").arg(name));
}

void Window::arrangeComputers()
{
    auto *h = m_sheets[Home];
    // Three compact tiles fit at the minimum width. Longer lists remain scrollable.
    const bool searching = m_nearbyCount->text().isEmpty();
    const int count = m_pairedList->count() + (searching ? 0 : m_nearbyList->count());
    const bool compact = h->isNarrow() && count > 0 && count <= 3;
    const auto direction = compact ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    h->topLayout->setDirection(searching ? QBoxLayout::TopToBottom : direction);
    h->topLayout->setSpacing(h->isNarrow() ? 5 : 14);
    for (auto *list : {m_pairedList, m_nearbyList}) {
        auto *box = list == m_pairedList ? m_pairedBox : m_nearbyBox;
        auto *countLabel = list == m_pairedList ? m_pairedCount : m_nearbyCount;
        countLabel->parentWidget()->setVisible(!compact);
        h->topLayout->setStretchFactor(box, compact && !searching ? list->count() : 0);
        list->setDirection(direction);
        for (int i = 0; i < list->count(); ++i)
            if (auto *button = qobject_cast<QPushButton *>(list->itemAt(i)->widget()))
                static_cast<ComputerButton *>(button)->setCompact(compact);
    }
}

void Window::rebuildLists()
{
    auto *prev = m_pages->currentIndex() == Home ? focusWidget() : nullptr;
    const QString focusKey = prev ? prev->property("key").toString() : QString();
    clearLayout(m_pairedList);
    clearLayout(m_nearbyList);
    QStringList keys;
    const auto add = [&](QVBoxLayout *list, const QString &key, const QString &name, const QString &system, const QString &detail, ColorMember status) {
        auto *b = new ComputerButton(name, systemLabel(system) + " · " + detail, status);
        b->setProperty("key", key);
        keys << key;
        list->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, key] {
            selectComputer(key);
            QTimer::singleShot(0, this, [this] {
                auto *h = m_sheets[Home];
                if (h->isNarrow() && m_homeAction->isVisible()) h->reveal(m_homeAction);
            });
        });
        if (key == focusKey) QTimer::singleShot(0, b, [this, b] { if (m_pages->currentIndex() == Home && b->isVisible()) b->setFocus(); });
    };
    for (const auto &e : m_self->peers()) {
        const bool online = m_net->findDiscovered(e.fingerprint);
        const auto key = "p" + QString::fromLatin1(e.fingerprint.toHex());
        if (m_homeKey == "d" + Network::idOf(e.fingerprint)) m_homeKey = key;
        add(m_pairedList, key, e.name, e.system,
            online ? tr("Online") : tr("Not seen now"), online ? &Colors::online : &Colors::offline);
    }
    const auto paired = m_self->peers().size();
    int nearby = 0;
    for (const auto &v : m_net->discovered()) {
        bool known = false;
        for (const auto &e : m_self->peers()) known = known || Network::idOf(e.fingerprint) == v.id;
        if (known) continue;
        ++nearby;
        add(m_nearbyList, "d" + v.id, v.name, v.system, v.address, &Colors::accent);
    }
    if (!nearby) m_nearbyList->addWidget(new Label(tr("Searching… Pontella has to be open on the other computer."), 13, false, &Colors::muted));
    m_pairedCount->setText(paired == 1 ? tr("1 paired") : tr("%1 paired").arg(paired));
    m_nearbyCount->setText(!nearby ? QString() : nearby == 1 ? tr("1 new computer") : tr("%1 new computers").arg(nearby));
    m_pairedBox->setVisible(paired);
    arrangeComputers();
    m_empty->setVisible(keys.isEmpty());
    const bool lostSelection = !keys.contains(m_homeKey);
    if (lostSelection && prev && m_detail->isAncestorOf(prev)) m_ipBtn->setFocus();
    selectComputer(lostSelection ? keys.value(0) : m_homeKey);
    updateTabOrder();
}

void Window::pairManual()
{
    if (m_net->link()) return;
    // Address, with port appended if non-default
    const auto parts = m_addrEdit->text().trimmed().split(':');
    const QHostAddress addr(parts[0]);
    bool ok = true;
    const auto port = parts.size() > 1 ? parts[1].toUShort(&ok) : Network::Port;
    if (addr.protocol() != QAbstractSocket::IPv4Protocol || parts.size() > 2 || !ok || !port) { showHome(tr("That address is not valid. It should look like 192.168.1.20."), true); m_addrEdit->setFocus(); return; }
    m_dialingName = addr.toString();
    m_forSession = false;
    showWaiting(tr("Calling %1…").arg(m_dialingName), tr("Pontella has to be open on the other computer."));
    m_net->pair(m_dialingName, port);
}

void Window::showHome(const QString &banner, bool isError)
{
    m_dialingName.clear();
    m_onYes = nullptr;
    m_bannerTimer.stop();
    static_cast<CardBox *>(m_banner)->set(isError ? &Colors::warnSoft : &Colors::onlineSoft, isError ? &Colors::warnBorder : &Colors::online);
    m_bannerText->setText(banner);
    m_banner->setVisible(!banner.isEmpty());
    if (m_pages->currentIndex() == Home) { if (!banner.isEmpty()) m_sheets[Home]->scrollTop(); return; }
    m_pages->setCurrentIndex(Home);
    selectComputer(m_homeKey);
    m_sheets[Home]->scrollTop();
    refreshAddresses();
    // A changed selection must never turn Enter into a call.
    if (m_pairedList->count()) m_pairedList->itemAt(0)->widget()->setFocus();
    else m_ipBtn->setFocus();
}

void Window::showMessage(Kind kind, const QString &title, const QString &text, const QString &yes, const QString &no, const QString &system, const QString &code)
{
    m_onYes = nullptr;
    m_kind = kind;
    const bool solo = kind == Kind::Request || kind == Kind::Forget, isError = kind == Kind::Dropped || kind == Kind::Failed;
    m_statusCard.box->setVisible(isError);
    m_statusCard.name->setText(kind == Kind::Dropped ? tr("Reconnecting…") : tr("Disconnected"));
    m_statusCard.detail->setText(tr("Up to 30 seconds"));
    m_statusCard.detail->setVisible(kind == Kind::Dropped);
    m_selfCard.box->setVisible(!solo && !isError);
    m_arrowIcon->setVisible(!solo && !isError);
    m_peerCard.box->setVisible(!solo && !m_dialingName.isEmpty());
    const bool isNew = kind == Kind::Code;
    static_cast<CardBox *>(m_peerCard.box)->set(isError ? &Colors::card : &Colors::accentSoft, isError ? &Colors::border : &Colors::accentBorder);
    static_cast<Label *>(m_peerCard.label)->setColor(isError ? &Colors::muted : &Colors::accentText);
    m_peerCard.label->setText(isNew ? tr("New computer") : tr("The other computer"));
    m_peerCard.name->setText(m_dialingName);
    m_peerCard.detail->setText(systemLabel(system));
    m_peerCard.detail->setVisible(!system.isEmpty());
    m_whoBox->setVisible(solo);
    m_whoName->setText(m_dialingName);
    m_whoSystem->setText(systemLabel(system));
    m_sheets[Message]->bottom->setVisible(kind == Kind::Dropped && !m_sheets[Message]->isNarrow());
    m_sheets[Message]->setCentered(!isError);

    m_kicker->setVisible(kind == Kind::Request);
    m_warnIcon->setVisible(isError);
    m_msgTitle->setText(title);
    m_msgText->setText(text);
    m_msgText->setVisible(!text.isEmpty());
    m_codeLabel->setText(code);
    m_codeLabel->setAccessibleName(tr("Code: %1").arg(code));
    m_codeBox->setVisible(!code.isEmpty());
    m_retryBar->setVisible(kind == Kind::Dropped);
    m_hintLabel->setVisible(kind == Kind::Dropped);
    m_rememberCheck->hide();
    m_revokeHint->setVisible(kind == Kind::Request);
    m_yesBtn->setText(yes);
    m_yesBtn->setVisible(!yes.isEmpty());
    // Remote-initiated prompts can pop up right under the cursor: block accepting until there's time to read them
    const bool fromPeer = kind == Kind::Code || kind == Kind::Request;
    m_yesBtn->setEnabled(!fromPeer);
    if (fromPeer) m_acceptDelay.start(); else m_acceptDelay.stop();
    m_noBtn->setText(no);
    if (m_pages->currentIndex() != Message) m_sheets[Message]->scrollTop();
    m_pages->setCurrentIndex(Message);
    m_noBtn->setFocus(); // anything granting access is never accepted by a stray Enter
}

void Window::showWaiting(const QString &title, const QString &text, const QString &system) { showMessage(Kind::Calling, title, text, {}, tr("Cancel"), system); }

QString Window::peerName() const { return m_net->link() ? m_net->link()->peer().name : QString(); }
QString Window::peerSystem() const { return m_net->link() ? m_net->link()->peer().system : QString(); }

void Window::promptCode(const QString &n)
{
    m_dialingName = peerName();
    showMessage(Kind::Code, tr("Check the code on both computers"), tr("Is this same number on the screen of “%1”? Accept on both only if it is identical.").arg(m_dialingName), tr("Yes, it matches"), tr("No, cancel"), peerSystem(), n.left(3) + ' ' + n.mid(3));
    m_onYes = [this] {
        m_yesBtn->setEnabled(false);
        m_yesBtn->setText(tr("Waiting for the other computer…"));
        if (auto *e = m_net->link()) e->confirmCode();
    };
    raise();
    activateWindow();
}

void Window::promptRequest()
{
    m_dialingName = peerName();
    const bool lending = m_net->link()->role() == Role::Lend;
    const Mode mode = m_net->link()->mode();
    QString title, text;
    if (mode != Mode::Extend) {
        title = lending ? tr("“%1” wants to show its screen on your monitors") : tr("“%1” wants to see and control this computer");
        text = lending ? tr("It will be controlled with this computer's keyboard and mouse. This computer also lends it the camera, sound and clipboard.") : tr("It will see the same as you on this screen and control it with its keyboard and mouse. Its camera, its sound and the clipboard are shared too.");
    } else {
        title = lending ? tr("“%1” wants to use your monitors") : tr("“%1” wants to lend you its monitors");
        text = lending ? tr("Also this computer's keyboard, mouse, camera, sound and clipboard.") : tr("Also its keyboard and mouse, which will control this computer, and its camera, sound and clipboard.");
    }
#ifdef Q_OS_MACOS
    if (!lending) text = tr("The other computer will be able to control your Mac with its keyboard and mouse. Your display, audio and clipboard will be shared.");
    else text = tr("You’ll share your displays, keyboard, mouse, audio and clipboard. The other computer can also request access to your camera and microphone.");
#endif
    showMessage(Kind::Request, title.arg(m_dialingName), text, tr("Accept"), tr("Decline"), peerSystem());
    m_rememberCheck->setChecked(false);
    m_rememberCheck->setText(lending ? tr("Let it use my monitors without asking again") : tr("Let it control this computer without asking again"));
    m_rememberCheck->show();
    m_onYes = [this] {
        auto *e = m_net->link();
        if (!e) return;
#ifdef Q_OS_MACOS
        // Check before accepting or remembering the peer's request.
        if (!checkMacPermissions(e->role())) { m_rememberCheck->setChecked(false); return; }
#endif
        if (const auto *q = m_self->peer(e->peer().fingerprint); q && m_rememberCheck->isChecked()) { auto c = *q; c.autoAccept[int(e->role())] = true; m_self->save(c); }
        e->reply(true);
    };
    raise();
    activateWindow();
}

Role Window::chosenRole() const { return m_dirRadio[1]->isChecked() ? Role::Lend : Role::Use; }
Mode Window::chosenMode() const { return m_modeRadio[1]->isChecked() ? Mode::Mirror : m_modeRadio[2]->isChecked() ? Mode::Mixed : Mode::Extend; }

void Window::openSetup(const QByteArray &fingerprint)
{
    const auto *q = m_self->peer(fingerprint);
    if (!q) return;
    m_selected = fingerprint;
    Role r = q->role == toText(Role::Lend) ? Role::Lend : Role::Use;
    if (!m_net->canDo(r)) r = opposite(r);
    if (!m_net->canDo(r)) return;
    const bool pictureOnly = q->system == "android";
    if (pictureOnly) r = Role::Use;
    m_dirRadio[0]->setVisible(m_net->canDo(Role::Use));
    m_dirRadio[1]->setVisible(m_net->canDo(Role::Lend) && !pictureOnly);
    m_dirRadio[r == Role::Lend]->setChecked(true);
    m_modeRadio[int(q->mode)]->setChecked(true);
#ifdef Q_OS_MACOS
    if (!m_parts.hidden && q->role.isEmpty() && r == Role::Use) m_modeRadio[int(Mode::Mirror)]->setChecked(true);
#endif
    m_setupPeer->setText(q->name);
    refreshDesk();
    m_pages->setCurrentIndex(Setup);
    m_sheets[Setup]->scrollTop();
    m_dirRadio[r == Role::Lend]->setFocus();
}

void Window::refreshDesk()
{
    const auto *q = m_self->peer(m_selected);
    if (!q) return;
    const Role role = chosenRole();
#ifdef Q_OS_MACOS
    if (!m_parts.hidden) {
        const bool canExtend = role == Role::Lend || Mac::hasVirtualDisplays();
        m_modeRadio[int(Mode::Extend)]->setEnabled(canExtend);
        m_modeRadio[int(Mode::Mixed)]->setEnabled(canExtend);
        if (!canExtend && chosenMode() != Mode::Mirror) { m_modeRadio[int(Mode::Mirror)]->setChecked(true); return; }
    }
#endif
    const Mode mode = chosenMode();
    const bool lending = role == Role::Lend;
    const auto local = m_parts.monitors().size();
    const QString n = quote(q->name);
    m_lastUsed->setVisible(q->role == toText(role) && q->mode == mode);
    const int known = lending ? int(local) : q->role == toText(Role::Use) ? m_lastDisplays.value(m_selected) : 0;
    m_desk->showLayout(m_self->name(), q->name, role, mode, known, true);
    QString sharing = lending ? tr("You work on %1 from here, with your keyboard and mouse. ").arg(n) : q->system == "android" ? tr("The keyboard and mouse stay on this computer. ") : tr("The keyboard and mouse of %1 control this computer. ").arg(n);
    QString t;
    if (mode == Mode::Extend) t += lending ? tr("Your monitors become new displays for %1.").arg(n) : tr("Its monitors become new displays for this computer.");
    else if (mode == Mode::Mirror) t += lending ? tr("Here you see and control the same screen %1 already has.").arg(n) : tr("Its monitors show the same as this computer's screen.");
    else if (lending && local == 1) t += tr("You only have one monitor: it shows the screen of %1 and there is none left to extend it.").arg(n);
    else t += lending ? tr("Your main monitor shows the screen of %1 and the rest extend it.").arg(n) : tr("Its main monitor shows your screen and the rest extend it. If it only has one, nothing is extended.");
#ifdef Q_OS_MACOS
    if (!m_parts.hidden) {
        sharing += lending ? tr(" You’ll also share your audio and clipboard. The other computer can request access to your camera and microphone.")
                     : tr(" You also share your Mac’s audio and clipboard.");
    } else
#endif
    {
        sharing += lending ? tr("You also share your camera, sound and clipboard.") : tr("Its camera, sound and clipboard are shared too.");
    }
    m_sharing->setText(sharing.simplified());
    m_explain->setText(t);
    m_desk->setAccessibleName(tr("Drawing of how the desk will look"));
    m_desk->setAccessibleDescription(m_desk->accessibleDescription() + ". " + t);
}

void Window::dialPeer(const QByteArray &fingerprint, Role role, Mode mode)
{
    const auto *q = m_self->peer(fingerprint);
    if (!q || m_net->link()) return;
#ifdef Q_OS_MACOS
    if (!checkMacPermissions(role)) return;
#endif
    if (q->system == "android") { role = Role::Use; mode = Mode::Extend; }
    m_lastPeer = fingerprint;
    m_lastRole = role;
    m_lastMode = mode;
    m_forSession = true;
    m_dialingName = q->name;
    showWaiting(tr("Calling “%1”…").arg(m_dialingName), tr("If it asks, accept on the other computer."), q->system);
    m_net->connectTo(fingerprint, role, mode);
}

void Window::onOpened()
{
    // Only a call that we placed and actually opened sets the next quick-connect choice.
    const auto *link = m_net->link();
    if (!link->incoming()) {
        m_lastDisplays.remove(link->peer().fingerprint);
        const auto *peer = m_self->peer(link->peer().fingerprint);
        if (peer && (peer->role != toText(link->role()) || peer->mode != link->mode())) {
            auto updated = *peer;
            updated.role = toText(link->role());
            updated.mode = link->mode();
            m_self->save(updated);
        }
    }
    m_dropClock.invalidate();
    m_errorText.clear();
    m_onYes = nullptr;
    m_dialingName = peerName();
    m_session = std::make_unique<Session>(m_net, m_parts);
    connect(m_session.get(), &Session::failed, this, [this](const QString &t) { m_errorText = t; });
    connect(m_session.get(), &Session::changed, this, [this] {
        refreshConnected();
        if (std::exchange(m_wasRemote, m_session->remoteControl()) == m_session->remoteControl()) return; // camera or microphone
        if (m_session->role() == Role::Lend && !m_session->remoteControl() && !m_parts.hidden) {
#ifdef Q_OS_MACOS
            if (qGuiApp->applicationState() != Qt::ApplicationActive) return;
#endif
            raise();
            activateWindow();
        }
    });
    m_wasRemote = false;
    if (auto *a = m_session->fileTransfer()) {
        connect(a, &FileTransfer::changed, this, &Window::refreshFiles);
        connect(a, &FileTransfer::finished, this, &Window::notifyFiles);
    }
    if (const auto q = std::exchange(m_disabled, {}); !q.peer.isEmpty() && q.peer == m_net->link()->peer().fingerprint) { m_session->allowInput(q.mouse, q.keyboard); m_session->setShareClipboard(q.clip); }
    refreshConnected();
    refreshFiles();
}

static QString itemsLabel(const FileTransfer::Summary &q) { return q.count < 1 ? Window::tr("what you copied") : q.count == 1 ? quote(q.name) : q.count == 2 ? Window::tr("%1 and 1 more").arg(quote(q.name)) : Window::tr("%1 and %2 more").arg(quote(q.name)).arg(q.count - 1); }
static QString formatSize(qint64 b) { return QLocale().formattedDataSize(b, b < 10 << 20 ? 1 : 0, QLocale::DataSizeTraditionalFormat); }

void Window::refreshFiles()
{
    auto *a = m_session ? m_session->fileTransfer() : nullptr;
    const auto showProgress = [](const StatusRow &q, const FileTransfer::Progress &m, const QString &text) {
        q.box->setVisible(m.active);
        if (!m.active) return;
        q.text->setText(text.arg(itemsLabel(m)));
        q.bar->setValue(m.bytes ? int(m.done * 1000. / m.bytes) : 0);
        q.bar->setAccessibleName(q.text->text());
        q.detail->setText(m.bytesPerSec ? tr("%1 of %2 · %3 per second").arg(formatSize(m.done), formatSize(m.bytes), formatSize(m.bytesPerSec)) : tr("%1 of %2").arg(formatSize(m.done), formatSize(m.bytes)));
    };
    const bool waiting = a && (a->waiting() || a->scanning());
    const QString notice = a ? fileStatusText() : QString();
    m_filesBox->setVisible(a && (a->receiving().active || a->sending().active || waiting || !notice.isEmpty()));
    if (!a) return;
    showProgress(m_recvRow, a->receiving(), tr("Receiving %1"));
    showProgress(m_sendingRow, a->sending(), tr("Sending %1"));
    m_pendingRow.box->setVisible(waiting);
    m_pendingRow.button->setVisible(a->waiting());
    m_pendingRow.detail->setVisible(a->waiting());
    if (waiting) {
        const auto q = a->pending();
        m_pendingRow.text->setText(a->waiting() ? tr("Send %1?").arg(itemsLabel(q)) : tr("Looking at what you copied…"));
        m_pendingRow.detail->setText(q.bytes > FileTransfer::AutoMax ? tr("Size: %1. Anything over 100 MB is only sent when you say so.").arg(formatSize(q.bytes)) : tr("Size: %1. It's only sent when you say so.").arg(formatSize(q.bytes)));
    }
    m_noticeRow.box->setVisible(!notice.isEmpty());
    m_noticeRow.text->setText(notice);
    const int o = a->notice() == FileTransfer::Notice::Sent ? a->skipped() : 0;
    m_noticeRow.detail->setVisible(o);
    m_noticeRow.detail->setText(o == 1 ? tr("1 item wasn't sent: it's a link or shortcut, or it can't be read.") : tr("%1 items weren't sent: they're links or shortcuts, or they can't be read.").arg(o));
    m_noticeRow.button->setVisible(a->notice() == FileTransfer::Notice::ReadyAside);
}

QString Window::fileStatusText() const
{
    const auto *a = m_session->fileTransfer();
    const QString q = itemsLabel(a->noticeItem()), peer = quote(m_dialingName);
    switch (a->notice()) {
    case FileTransfer::Notice::None: return {};
    case FileTransfer::Notice::Sent: return tr("Sent: %1. You can paste it on %2 now.").arg(q, peer);
    case FileTransfer::Notice::Ready: return tr("You can paste %1 now.").arg(q);
    case FileTransfer::Notice::ReadyAside: return tr("%1 has arrived, but something else was copied in the meantime.").arg(q);
    case FileTransfer::Notice::Canceled: return tr("The transfer of %1 was cancelled.").arg(q);
    case FileTransfer::Notice::NoSpace: return a->remoteError() ? tr("%1 doesn't fit on %2's disk.").arg(q, peer) : tr("%1 doesn't fit on this computer's disk.").arg(q);
    case FileTransfer::Notice::WriteError: return a->remoteError() ? tr("%2 couldn't save %1.").arg(q, peer) : tr("Couldn't save %1.").arg(q);
    case FileTransfer::Notice::ReadError: return tr("Couldn't read %1. It may have changed: copy it again.").arg(q);
    case FileTransfer::Notice::Dropped: return tr("The transfer of %1 was interrupted.").arg(q);
    case FileTransfer::Notice::Disabled: return tr("%1 isn't sharing the clipboard right now.").arg(peer);
    case FileTransfer::Notice::TooMany: return tr("There are more than a million files in %1: it can't be sent in one go.").arg(q);
    }
    return {};
}

void Window::notifyFiles()
{
    const auto *a = m_session->fileTransfer();
    // Anything that arrived quickly isn't worth interrupting anyone
    if (m_parts.notify && a->wasSlow() && (a->notice() == FileTransfer::Notice::Ready || a->notice() == FileTransfer::Notice::ReadyAside)) m_parts.notify(a->notice() == FileTransfer::Notice::Ready ? tr("Ready to paste") : tr("Your files have arrived"), fileStatusText());
}

void Window::refreshConnected()
{
    const bool lending = m_session->role() == Role::Lend, remote = m_session->remoteControl(), cam = m_session->cameraActive(), mic = m_session->micActive();
    const int n = m_session->monitorCount();
    const Mode mode = m_session->mode();
    const QString peer = quote(m_dialingName);
    m_connectedPeer->setText(m_dialingName);
    static_cast<Badge *>(m_stateLabel)->set(n ? tr("Connected") : tr("Getting ready…"), n ? &Colors::onlineText : &Colors::warnText, n ? &Colors::onlineSoft : &Colors::warnSoft);
    m_activeMode->setText(n ? modeName(mode) : tr("Getting the monitors ready…"));
    QString t = lending ? tr("This computer lends %1.").arg(monitorCountText(n)) : tr("This computer uses %1 from the other one.").arg(monitorCountText(n));
    if (mode == Mode::Mirror) t = lending ? tr("The other computer's screen is shown here, on %1.").arg(monitorCountText(n)) : tr("This computer's screen is shown on %1 of the other one.").arg(monitorCountText(n));
    if (mode == Mode::Mixed) t = n > 1
        ? (lending ? tr("The other computer's screen is shown here, plus %1 extending it.").arg(monitorCountText(n - 1))
                   : tr("This computer's screen is shown on the other one, plus %1 extending it.").arg(monitorCountText(n - 1)))
        : (lending ? tr("The other computer's screen is shown here.") : tr("This computer's screen is shown on the other one."));
    if (n && m_net->lastOutgoing()) m_lastDisplays.insert(m_session->peerFingerprint(), n);
    m_layoutBox->setVisible(n);
    m_activeDesk->showLayout(m_self->name(), m_dialingName, m_session->role(), mode, n, false);
    m_activeDesk->setAccessibleName(t);
    m_summaryLabel->setText(t);
    m_inUseBox->setVisible(cam || mic);
    m_camRow->setVisible(cam);
    m_micRow->setVisible(mic);
    m_camText->setText(lending ? tr("Camera on") : tr("The other computer's camera is on"));
    m_micText->setText(lending ? tr("Microphone open") : tr("The other computer's microphone is open"));
    m_camWhich->setText(m_camCombo->currentText());
    m_camWhich->setVisible(cam && lending && m_camCombo->count());
#ifdef Q_OS_MACOS
    m_remoteDevices->setVisible(n && !lending && !m_parts.hidden && m_session->hasViewer());
    m_cameraBtn->setVisible(m_session->hasViewer());
    m_cameraBtn->setText(cam ? tr("Close camera") : tr("View camera in a window"));
    m_cameraWarning->setVisible(m_session->cameraFailed());
#endif
    m_shortcutBox->setVisible(n);
    m_keysBox->setVisible(lending);
    m_switchHint->setVisible(lending);
#ifdef Q_OS_MACOS
    m_switchHint->setText(tr("Press Control + Option + Esc or both Ctrl keys to return to your Mac."));
#else
    m_switchHint->setText(remote || Capture::supportsBothCtrl() ? tr("Press Left Ctrl and Right Ctrl together to switch computers.") : tr("To come back, press Left Ctrl and Right Ctrl together."));
#endif
    m_controlLabel->setText(lending ? remote ? tr("Your keyboard and mouse are controlling %1.").arg(peer) : tr("Your keyboard and mouse are controlling this computer.")
        : remote ? tr("The keyboard and mouse of %1 are controlling this computer.").arg(peer) : tr("The keyboard and mouse of %1 are now on their own computer.").arg(peer));
    if (!lending && m_session->localInputActive()) m_controlLabel->setText(tr("You're in control: the other computer can't move anything."));
    m_controlBox->setVisible(n);
    m_controlTitle->setText(lending ? tr("What is sent to %1").arg(peer) : tr("What %1 can control here").arg(peer));
    m_mouseCheck->setChecked(m_session->allowMouse());
    m_keyboardCheck->setChecked(m_session->allowKeyboard());
    const bool clip = m_session->fileTransfer();
    m_clipCheck->setVisible(clip);
    m_clipCheck->setChecked(m_session->shareClipboard());
    m_clipNote->setVisible(clip && !(m_session->shareClipboard() && m_session->peerSharesClipboard()));
    m_clipNote->setText(!m_session->shareClipboard() ? tr("Nothing you copy now will be sent, not even when you turn it back on.") : tr("Right now %1 isn't sharing the clipboard.").arg(peer));
    const bool noMouse = lending && !m_session->peerAllowsMouse(), noKey = lending && !m_session->peerAllowsKeyboard();
    m_controlNote->setText(noMouse && noKey ? tr("Right now %1 won't let you use your mouse or keyboard there.").arg(peer) : noMouse ? tr("Right now %1 won't let you use your mouse there.").arg(peer) : noKey ? tr("Right now %1 won't let you use your keyboard there.").arg(peer)
        : lending ? tr("The monitors stay lent even if you turn these off.")
        : m_session->watchesLocalInput() ? tr("Your mouse and keyboard come first: when you use them, the other computer can't move anything until 3 seconds have passed.") : tr("You keep the monitors even if you turn these off."));
    const bool entered = m_pages->currentIndex() != Connected;
    m_pages->setCurrentIndex(Connected);
    if (entered) { m_sheets[Connected]->scrollTop(); m_disconnectBtn->setFocus(); }
    m_switchBtn->setText(escapeMnemonic(tr("Switch to “%1”").arg(m_dialingName)));
    m_switchBtn->setVisible(n && lending && !remote);
}

void Window::onClosed(Link::CloseReason r)
{
    const bool hadSession = bool(m_session), called = hadSession && m_lastPeer.size() && m_net->lastOutgoing();
    if (hadSession && r != Link::CloseReason::User) m_disabled = {m_session->peerFingerprint(), m_session->allowMouse(), m_session->allowKeyboard(), m_session->shareClipboard()};
    else if (hadSession) m_disabled = {};
    m_session.reset();
    const auto *q = m_forSession ? m_self->peer(m_lastPeer) : nullptr;
    if (r == Link::CloseReason::Dropped && called) m_dropClock.start();
    // Until the peer notices the drop, it replies that it's busy
    if (m_dropClock.isValid() && m_dropClock.elapsed() < RetryMs && (r == Link::CloseReason::Dropped || r == Link::CloseReason::Busy || r == Link::CloseReason::TimedOut)) {
        showMessage(Kind::Dropped, tr("The connection was lost"), tr("Reconnecting to “%1”…").arg(m_dialingName), {}, tr("Back to start"), q ? q->system : QString());
        m_retryBar->setValue(int(m_dropClock.elapsed()));
        m_progressTimer.start();
        m_retryTimer.start();
        return;
    }
    const bool retrying = m_dropClock.isValid();
    m_dropClock.invalidate();
    if (m_updater && (hadSession || retrying)) m_updater->checkIfEnabled();
    const auto err = std::exchange(m_errorText, {});
    const auto text = err.isEmpty() ? reasonText(r, m_dialingName) : err;
    if (text.isEmpty()) { showHome(); return; }
    // Reconnecting only makes sense if we called and the reason can clear
    const bool isSession = m_net->lastOutgoing() && m_forSession;
    const bool canRetry = isSession && q && r != Link::CloseReason::Unpaired && r != Link::CloseReason::WrongPeer && r != Link::CloseReason::Version && (r != Link::CloseReason::Unsupported || !err.isEmpty());
    showMessage(Kind::Failed, hadSession || retrying ? tr("The connection was closed") : m_net->lastOutgoing() ? isSession ? tr("Could not connect") : tr("The computers could not be paired") : tr("The connection did not go ahead"),
        text, canRetry ? tr("Try again") : QString(), tr("Back to start"), isSession && q ? q->system : QString());
    if (canRetry) m_onYes = [this] { dialPeer(m_lastPeer, m_lastRole, m_lastMode); };
}

QString Window::reasonText(Link::CloseReason r, const QString &name)
{
    const QString n = name.isEmpty() ? tr("the other computer") : quote(name);
    switch (r) {
    case Link::CloseReason::User: return {};
    case Link::CloseReason::Rejected: return tr("The connection was not accepted on %1.").arg(n);
    case Link::CloseReason::Busy: return tr("%1 is already connected to another computer.").arg(n);
    case Link::CloseReason::Unpaired: return tr("%1 no longer remembers this computer. Forget it here and pair them again.").arg(n);
    case Link::CloseReason::WrongPeer: return tr("A different computer answered at the address of %1. No connection was made.").arg(n);
    case Link::CloseReason::Self: return tr("That is this computer's own address.");
    case Link::CloseReason::Version: return tr("The Pontella versions don't match. Update both computers.");
    case Link::CloseReason::TimedOut: return tr("%1 did not answer in time.").arg(n);
    case Link::CloseReason::Dropped: return tr("No connection to %1. Check that Pontella is open and that the firewall allows it.").arg(n);
    case Link::CloseReason::Unsupported: return tr("%1 can't do that part on its system yet.").arg(n);
    case Link::CloseReason::Protocol: return tr("The connection to %1 failed: something unexpected was received.").arg(n);
    }
    return {};
}
