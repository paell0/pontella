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

class Icon : public QWidget
{
public:
    enum Kind { Computer, Empty, Warning, Camera, Mic, Arrow };
    Icon(Kind k, QSize size, ColorMember color = &Colors::accent) : m_kind(k), m_color(color) { setFixedSize(size); }
    void setHorizontal(bool on) { m_horizontal = on; update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Kind m_kind;
    ColorMember m_color;
    bool m_horizontal = false;
};

// These are illustrations. No pixels from a peer's desktop are used.
enum class Landscape { Bridge, Sunset, Pines, Lighthouse };
Landscape landscapeFor(const QString &system);
void drawComputer(QPainter &p, const QRectF &bounds, Landscape scene, bool laptop = false);

class ComputerArt : public QWidget
{
public:
    ComputerArt(int width, int height);
    void setScene(Landscape scene, bool online = true);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    Landscape m_scene = Landscape::Bridge;
    bool m_online = true;
};

class Desk : public QWidget
{
public:
    Desk();
    void showLayout(const QString &self, const QString &peer, Role role, Mode mode, int count, bool preview);
    QSize sizeHint() const override { return {400, 220}; }
    QSize minimumSizeHint() const override { return {180, 125}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_source, m_destination;
    bool m_lending = false;
    Mode m_mode = Mode::Extend;
    int m_count = 1;
    class QVariantAnimation *m_reveal;
};
