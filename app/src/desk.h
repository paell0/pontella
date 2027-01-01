#pragma once
// Hand-drawn elements: both themes' colors, icons and "How your desk will look"
#include "link.h"
#include <QColor>
#include <QCoreApplication>
#include <QWidget>

struct Colors {
    QColor bg, side, card, raised, border, borderStrong, field; // field: border of inputs and checkboxes
    QColor text, muted;
    QColor accent, accentText, fill, onFill, accentSoft, accentBorder, screen; // fill: primary button background, and its label on top
    QColor online, onlineText, onlineSoft, offline, offlineSoft;
    QColor danger, dangerSoft, dangerBorder, dangerText, white;
    QColor warn, warnText, warnSoft, warnBorder, focus;
};
using ColorMember = QColor Colors::*;
const Colors &colors();
void setColors(bool dark);
QFont makeFont(QFont f, int px, bool bold);

void drawMonitor(QPainter &p, const QRectF &bounds, QColor color);

class Icon : public QWidget
{
public:
    enum Kind { Computer, Warning, Camera, Mic, Arrow };
    Icon(Kind k, QSize size, ColorMember color = &Colors::accent) : m_kind(k), m_color(color) { setFixedSize(size); }
    void setHorizontal(bool on) { m_horizontal = on; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Kind m_kind;
    ColorMember m_color;
    bool m_horizontal = false;
};

// A number identifies an image, not a physical output. Both sides of a mirrored
// pair show the same number. Before negotiation, only show the primary pair
// unless an additional screen is known to be available for mixed mode.
class Desk : public QWidget
{
public:
    Desk();
    void showLayout(const QString &self, const QString &peer, Role role, Mode mode, int count, bool preview);
    QSize sizeHint() const override { return {400, 194}; }
    QSize minimumSizeHint() const override { return {160, 92}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_source, m_destination;
    bool m_lending = false;
    QList<int> m_left, m_right;
};
