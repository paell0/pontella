#include "ventana.h"
#include "mesa.h"
#include <QCheckBox>
#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTextLayout>
#include <QVBoxLayout>
#include <cmath>
#include <type_traits>

// Casi todo se pinta a mano con colores(); aquí, solo lo que trae Qt hecho
static QString estilo()
{
    const auto &c = colores();
    QString s = QStringLiteral(R"(
QLineEdit { background: @fondo; color: @texto; border: 2px solid @campo; border-radius: 7px; padding: 5px 8px; selection-background-color: @relleno; selection-color: @encima; }
QLineEdit:focus { border-color: @foco; }
QLabel#codigo { color: @acentoTexto; selection-background-color: @relleno; selection-color: @encima; }
QComboBox QAbstractItemView { background: @tarjeta; color: @texto; border: 1px solid @campo; outline: 0; selection-background-color: @relleno; selection-color: @encima; }
QProgressBar { background: @fondo; border: 1px solid @campo; border-radius: 4px; }
QProgressBar::chunk { background: @aviso; border-radius: 3px; }
QProgressBar#archivos::chunk { background: @relleno; }
QScrollArea { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @campo; border-radius: 3px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
)");
    // Los largos primero: «acento» es el principio de «acentoTexto»
    const std::pair<const char *, QColor> l[] = {{"@acentoTexto", c.acentoTexto}, {"@relleno", c.relleno}, {"@encima", c.encima}, {"@tarjeta", c.tarjeta}, {"@fondo", c.fondo}, {"@texto", c.texto}, {"@campo", c.campo}, {"@aviso", c.aviso}, {"@foco", c.foco}};
    for (const auto &[n, q] : l) s.replace(QLatin1String(n), q.name());
    return s;
}

// Texto que siempre cabe: salta de línea donde haga falta, también en mitad de una palabra larguísima.
// Los nombres los manda el otro equipo: siempre como texto, nunca como HTML. Lo que va entre «» se resalta
class Letrero : public QLabel
{
public:
    Letrero(const QString &t, int px, bool fuerte, Tinta tinta = &Colores::texto) : QLabel(t), m_tinta(tinta), m_px(px)
    {
        setTextFormat(Qt::PlainText);
        setWordWrap(true);
        setFont(letra(font(), px, fuerte));
    }
    void tinta(Tinta t) { m_tinta = t; update(); }
    QSize sizeHint() const override { return {medida(1e6).width(), medida(1e6).height()}; }
    QSize minimumSizeHint() const override { return {qMin(60, sizeHint().width()), QFontMetrics(font()).height()}; }
    int heightForWidth(int w) const override { return medida(w).height(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setPen(colores().*m_tinta);
        QTextLayout l;
        const qreal h = componer(l, width());
        l.draw(&p, {0, qMax(0., (height() - h) / 2)});
    }
private:
    QSize medida(qreal w) const
    {
        QTextLayout l;
        const qreal h = componer(l, w);
        qreal ancho = 0;
        for (int i = 0; i < l.lineCount(); ++i) ancho = qMax(ancho, l.lineAt(i).naturalTextWidth());
        return {int(std::ceil(ancho)) + 1, int(std::ceil(h))};
    }
    qreal componer(QTextLayout &l, qreal ancho) const
    {
        QString t = text();
        l.setFont(font());
        l.setText(t.replace('\n', QChar::LineSeparator));
        QTextOption o(ancho > 1e5 ? Qt::AlignLeft : alignment() & Qt::AlignHorizontal_Mask);
        o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        l.setTextOption(o);
        QList<QTextLayout::FormatRange> f;
        for (qsizetype a = t.indexOf(QChar(0xab)), b; a >= 0 && (b = t.indexOf(QChar(0xbb), a)) > 0; a = t.indexOf(QChar(0xab), b)) {
            QTextCharFormat q;
            q.setFontWeight(QFont::Bold);
            if (m_tinta == &Colores::suave) q.setForeground(colores().texto);
            f << QTextLayout::FormatRange{int(a), int(b - a + 1), q};
        }
        l.setFormats(f);
        const qreal entre = m_px < 16 ? 1.05 : 1;
        qreal y = 0;
        l.beginLayout();
        for (auto r = l.createLine(); r.isValid(); r = l.createLine()) {
            r.setLineWidth(ancho);
            r.setPosition({0, y});
            y += r.height() * entre;
        }
        l.endLayout();
        return y;
    }
    Tinta m_tinta;
    int m_px;
};

class Pildora : public QLabel
{
public:
    Pildora(const QString &t, Tinta tinta, Tinta fondo, bool punto, Tinta borde = nullptr) : QLabel(t), m_tinta(tinta), m_fondo(fondo), m_borde(borde), m_punto(punto)
    {
        setTextFormat(Qt::PlainText);
        setFont(letra(font(), 13, true));
        setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    }
    void poner(const QString &t, Tinta tinta, Tinta fondo) { m_tinta = tinta; m_fondo = fondo; setText(t); update(); }
    QSize sizeHint() const override { return {fontMetrics().horizontalAdvance(text()) + 18 + (m_punto ? 12 : 0), fontMetrics().height() + 4}; }
    QSize minimumSizeHint() const override { return {qMin(50, sizeHint().width()), sizeHint().height()}; }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(m_borde ? QPen(c.*m_borde, 1) : QPen(Qt::NoPen));
        p.setBrush(c.*m_fondo);
        const qreal r = m_borde ? 5 : height() / 2.;
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), r, r);
        auto t = rect().adjusted(8, 0, -8, 0);
        if (m_punto) { p.setPen(Qt::NoPen); p.setBrush(c.*m_tinta); p.drawEllipse(QRectF(9, height() / 2. - 3.5, 7, 7)); t.setLeft(21); }
        p.setPen(c.*m_tinta);
        p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(text(), Qt::ElideRight, t.width()));
    }
private:
    Tinta m_tinta, m_fondo, m_borde;
    bool m_punto;
};

// Una tecla, para enseñar un atajo
class Tecla : public QLabel
{
public:
    explicit Tecla(const QString &t) : QLabel(t) { setFont(letra(font(), 13, true)); setAlignment(Qt::AlignCenter); setFixedSize(fontMetrics().horizontalAdvance(t) + 22, 30); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(c.campo, 1));
        p.setBrush(c.campo);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 5, 5);
        p.setBrush(c.fondo);
        p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -2.5), 5, 5);
        p.setPen(c.texto);
        p.drawText(rect().adjusted(0, 0, 0, -2), Qt::AlignCenter, text());
    }
};

class Tarjeta : public QWidget
{
public:
    explicit Tarjeta(Tinta fondo = &Colores::tarjeta, Tinta borde = &Colores::borde, Tinta banda = nullptr, bool rayas = false, qreal grueso = 1) : m_fondo(fondo), m_borde(borde), m_banda(banda), m_rayas(rayas), m_grueso(grueso) {}
    void poner(Tinta fondo, Tinta borde) { m_fondo = fondo; m_borde = borde; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal g = m_grueso / 2;
        const QRectF r = QRectF(rect()).adjusted(g, g, -g, -g);
        p.setPen(QPen(c.*m_borde, m_grueso, m_rayas ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(c.*m_fondo);
        p.drawRoundedRect(r, 8, 8);
        if (!m_banda) return;
        p.setClipRect(0, 0, 4, height());
        p.setPen(Qt::NoPen);
        p.setBrush(c.*m_banda);
        p.drawRoundedRect(rect(), 8, 8);
    }
private:
    Tinta m_fondo, m_borde, m_banda;
    bool m_rayas;
    qreal m_grueso;
};

// Con el foco, un anillo por fuera y lo demás encogido: así no cambia de tamaño y se ve sobre cualquier color
static QRectF anillo(QPainter &p, const QWidget *w)
{
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r(w->rect());
    if (!w->hasFocus()) return r.adjusted(.5, .5, -.5, -.5);
    p.setPen(QPen(colores().foco, 2.5));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r.adjusted(1.25, 1.25, -1.25, -1.25), 8, 8);
    return r.adjusted(4.5, 4.5, -4.5, -4.5);
}
static QColor mezcla(const QColor &a, const QColor &b, qreal t) { return QColor::fromRgbF(float(a.redF() * (1 - t) + b.redF() * t), float(a.greenF() * (1 - t) + b.greenF() * t), float(a.blueF() * (1 - t) + b.blueF() * t)); }

class Boton : public QPushButton
{
public:
    enum Clase { Normal, Fuerte, Plano, Peligro };
    explicit Boton(const QString &t, Clase c = Normal, bool ancho = false) : QPushButton(t), m_clase(c)
    {
        setFont(letra(font(), ancho ? 14 : 13, true));
        setAutoDefault(true); // Intro pulsa el que tiene el foco
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(ancho ? QSizePolicy::Expanding : QSizePolicy::Preferred, QSizePolicy::Fixed);
        setAttribute(Qt::WA_Hover);
    }
    QSize sizeHint() const override { return {fontMetrics().size(Qt::TextShowMnemonic, text()).width() + (m_clase == Plano ? 20 : 30), fontMetrics().height() + 20}; }
    QSize minimumSizeHint() const override { return {qMin(200, sizeHint().width()), sizeHint().height()}; } // solo se recorta si lleva un nombre largo
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        QPainter p(this);
        const QRectF r = anillo(p, this);
        QColor fondo = m_clase == Fuerte ? c.relleno : m_clase == Peligro ? c.alertaSuave : m_clase == Plano ? Qt::transparent : c.elevado;
        QColor borde = m_clase == Fuerte ? c.relleno : m_clase == Peligro ? c.alertaBorde : m_clase == Plano ? Qt::transparent : c.bordeFuerte, tinta = m_clase == Fuerte ? c.encima : m_clase == Peligro ? c.alertaTexto : m_clase == Plano ? c.suave : c.texto;
        if (!isEnabled()) { fondo = c.tarjeta; borde = c.borde; tinta = c.suave; }
        else if (isDown() || underMouse()) { fondo = m_clase == Plano ? c.elevado : mezcla(fondo, m_clase == Fuerte ? c.encima : c.texto, isDown() ? .16 : .08); if (m_clase == Plano) tinta = c.texto; }
        p.setPen(QPen(borde, 1));
        p.setBrush(fondo);
        p.drawRoundedRect(r, hasFocus() ? 5 : 7, hasFocus() ? 5 : 7);
        p.setPen(tinta);
        p.drawText(rect().adjusted(8, 0, -8, 0), Qt::AlignCenter | Qt::TextShowMnemonic, fontMetrics().elidedText(text(), Qt::ElideRight, width() - 16, Qt::TextShowMnemonic));
    }
private:
    Clase m_clase;
};

// Opción o casilla con aspecto de ficha. Sin marca, solo el texto centrado
template<class T> class Opcion : public T
{
public:
    explicit Opcion(const QString &t, bool marca = true) : T(t), m_marca(marca)
    {
        this->setFont(letra(this->font(), 13, true));
        this->setCursor(Qt::PointingHandCursor);
        this->setAttribute(Qt::WA_Hover);
        this->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }
    QSize sizeHint() const override { return {Izq + 12 + this->fontMetrics().horizontalAdvance(this->text()), m_marca ? 36 : 46}; }
    QSize minimumSizeHint() const override { return {90, sizeHint().height()}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int w) const override { return qMax(sizeHint().height(), this->fontMetrics().boundingRect(QRect(0, 0, qMax(1, w - margen()), 1000), Qt::TextWordWrap, this->text()).height() + 14); }
protected:
    bool hitButton(const QPoint &d) const override { return this->rect().contains(d); }
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        constexpr bool casilla = std::is_same_v<T, QCheckBox>;
        const bool si = this->isChecked(), viva = si && !casilla;
        QPainter p(this);
        QRectF r = anillo(p, this);
        if (viva) r.adjust(.5, .5, -.5, -.5);
        p.setPen(QPen(viva ? c.acento : this->underMouse() ? c.campo : c.borde, viva ? 2 : 1));
        p.setBrush(viva ? c.acentoSuave : c.tarjeta);
        p.drawRoundedRect(r, this->hasFocus() ? 5 : 7, this->hasFocus() ? 5 : 7);
        if (m_marca) {
            const QRectF m(11.5, this->height() / 2. - 7.5, 15, 15);
            p.setPen(QPen(si ? c.acento : c.campo, 2));
            p.setBrush(casilla ? si ? c.relleno : c.fondo : QColor(Qt::transparent));
            if constexpr (casilla) {
                p.drawRoundedRect(m, 3, 3);
                p.setPen(QPen(c.encima, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                if (si) p.drawPolyline(QPolygonF({m.topLeft() + QPointF(3.5, 7.5), m.topLeft() + QPointF(6.5, 10.5), m.topLeft() + QPointF(11.5, 4.5)}));
            } else {
                p.drawEllipse(m);
                p.setPen(Qt::NoPen);
                p.setBrush(c.acento);
                if (si) p.drawEllipse(m.center(), 3.5, 3.5);
            }
        }
        p.setPen(si || m_marca ? c.texto : c.suave);
        p.drawText(m_marca ? this->rect().adjusted(Izq, 0, -8, 0) : this->rect().adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::TextWordWrap | (m_marca ? Qt::AlignLeft : Qt::AlignHCenter), this->text());
    }
private:
    static constexpr int Izq = 34;
    int margen() const { return m_marca ? Izq + 8 : 16; }
    bool m_marca;
};

class Lista : public QComboBox
{
public:
    Lista()
    {
        setFont(letra(font(), 13, true));
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(6);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(36);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &c = colores();
        QPainter p(this);
        const QRectF r = anillo(p, this);
        p.setPen(QPen(c.campo, 1));
        p.setBrush(c.fondo);
        p.drawRoundedRect(r, 7, 7);
        p.setPen(c.texto);
        p.drawText(rect().adjusted(11, 0, -30, 0), Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(currentText(), Qt::ElideRight, width() - 41));
        p.setPen(QPen(c.suave, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF m(width() - 18, height() / 2. + 1);
        p.drawPolyline(QPolygonF({m + QPointF(-4, -2), m + QPointF(0, 2), m + QPointF(4, -2)}));
    }
};

static void vaciar(QLayout *l)
{
    while (auto *i = l->takeAt(0)) {
        if (auto *w = i->widget()) { w->hide(); w->deleteLater(); }
        delete i;
    }
}
static QBoxLayout *caja(QWidget *w, QBoxLayout::Direction d, int entre, QMargins m = {})
{
    auto *l = new QBoxLayout(d, w);
    l->setContentsMargins(m);
    l->setSpacing(entre);
    return l;
}

// Dos paneles: a la izquierda, lo de siempre; a la derecha, lo de esta pantalla. Si la ventana es estrecha, todo en una
// columna: «arriba», «cuerpo» y «abajo», que puede quedarse fijo al pie para tener los botones siempre a mano
class Hoja : public QWidget
{
public:
    QWidget *arriba = new QWidget, *cuerpo = new QWidget, *abajo = new QWidget;
    QBoxLayout *a = caja(arriba, QBoxLayout::TopToBottom, 14), *c = caja(cuerpo, QBoxLayout::TopToBottom, 14), *b = caja(abajo, QBoxLayout::TopToBottom, 8);
    std::function<void(bool)> alCambiar;
    Hoja(int ancho, bool pie) : m_pie(pie)
    {
        auto *lado = new QWidget, *dentro = new QWidget;
        m_lado = caja(lado, QBoxLayout::TopToBottom, 14, {14, 14, 14, 14});
        m_lado->addStretch();
        m_lado->addStretch(1);
        m_dentro = caja(dentro, QBoxLayout::TopToBottom, 14, {18, 16, 18, 16});
        m_dentro->addWidget(cuerpo, 1);
        m_base = caja(this, QBoxLayout::TopToBottom, 0);
        auto *f = new QHBoxLayout;
        f->setSpacing(0);
        m_base->addLayout(f, 1);
        for (auto [r, w] : {std::pair{&m_rolloLado, lado}, std::pair{&m_rollo, dentro}}) {
            f->addWidget(*r = new QScrollArea);
            (*r)->setWidget(w);
            (*r)->setWidgetResizable(true);
            (*r)->setFrameShape(QFrame::NoFrame);
            (*r)->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            (*r)->setFocusPolicy(Qt::NoFocus);
            (*r)->viewport()->setAutoFillBackground(false);
            w->setAutoFillBackground(false);
        }
        m_rolloLado->setFixedWidth(ancho);
    }
    void centrar(bool si) { m_lado->setStretch(0, si ? 1 : 0); }
    void subir() { m_rollo->verticalScrollBar()->setValue(0); m_rolloLado->verticalScrollBar()->setValue(0); }
    bool estrecha() const { return m_estrecha == 1; }
    void disponer(bool e)
    {
        if (m_estrecha == int(e)) return;
        m_estrecha = e;
        auto *foco = window()->focusWidget();
        const bool mio = foco && isAncestorOf(foco);
        if (e) {
            m_dentro->insertWidget(0, arriba);
            if (m_pie) m_base->addWidget(abajo);
            else m_dentro->addWidget(abajo);
        } else {
            m_lado->insertWidget(1, arriba);
            m_lado->addWidget(abajo);
        }
        b->setContentsMargins(e && m_pie ? QMargins(18, 12, 18, 12) : QMargins());
        b->setDirection(e && m_pie ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        arriba->show();
        abajo->show();
        m_rolloLado->setVisible(!e);
        if (alCambiar) alCambiar(e);
        if (mio) foco->setFocus(); // al cambiarlo de sitio lo ha perdido
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        const auto &k = colores();
        QPainter p(this);
        p.fillRect(rect(), k.fondo);
        if (!estrecha()) {
            p.fillRect(0, 0, m_rolloLado->width(), height(), k.lado);
            p.fillRect(m_rolloLado->width() - 1, 0, 1, height(), k.borde);
        } else if (m_pie) {
            p.fillRect(abajo->geometry(), k.lado);
            p.fillRect(0, abajo->y(), width(), 1, k.borde);
        }
    }
private:
    QBoxLayout *m_lado, *m_dentro, *m_base;
    QScrollArea *m_rolloLado, *m_rollo;
    bool m_pie;
    int m_estrecha = -1;
};

static QString delSistema(const QString &s) { return s.isEmpty() ? QString() : s == "windows" ? QStringLiteral("Windows") : QStringLiteral("Linux"); }
static QString esteSistema() { const auto s = QSysInfo::prettyProductName(); return s.left(s.indexOf(" Version ")); } // «Windows 11 Version 25H2»
static QString entre(const QString &n) { return Ventana::tr("«%1»").arg(n); }
static QString monitores(qsizetype n) { return n == 1 ? Ventana::tr("1 monitor") : Ventana::tr("%1 monitores").arg(n); }
static QString nombreModo(Modo m) { return m == Modo::Extender ? Ventana::tr("Extender") : m == Modo::Replicar ? Ventana::tr("Replicar") : Ventana::tr("Replicar y extender"); }
// En un botón, «&» marca la tecla de acceso
static QString paraBoton(QString s) { return s.replace('&', "&&"); }

Ventana::Ficha Ventana::ficha(const QString &etiqueta, const QString &nombre, const QString &detalle)
{
    Ficha f;
    f.caja = new Tarjeta;
    auto *v = caja(f.caja, QBoxLayout::TopToBottom, 4, {12, 11, 12, 11});
    v->addWidget(f.etiqueta = new Letrero(etiqueta, 13, true, &Colores::suave));
    v->addWidget(f.nombre = new Letrero(nombre, 15, true));
    v->addWidget(f.detalle = new Letrero(detalle, 13, false, &Colores::suave));
    v->addStretch();
    return f;
}

static QWidget *ponerFila(Ventana::Fila &q, Boton *b)
{
    auto *f = caja(q.caja = new QWidget, QBoxLayout::LeftToRight, 12);
    auto *t = new QVBoxLayout;
    t->setSpacing(5);
    t->addWidget(q.texto = new Letrero({}, 14, false));
    t->addWidget(q.barra = new QProgressBar);
    t->addWidget(q.detalle = new Letrero({}, 13, false, &Colores::suave));
    q.barra->setObjectName("archivos");
    q.barra->setTextVisible(false);
    q.barra->setFixedHeight(8);
    q.barra->setRange(0, 1000);
    f->addLayout(t, 1);
    f->addWidget(q.boton = b, 0, Qt::AlignVCenter);
    return q.caja;
}

Ventana::Ventana(Identidad *yo, Red *red, const Sesion::Piezas &piezas, Actualizador *nueva) : m_yo(yo), m_red(red), m_piezas(piezas), m_nueva(nueva)
{
    setWindowTitle("Pontella");
    m_hojas = new QStackedWidget;
    caja(this, QBoxLayout::TopToBottom, 0)->addWidget(m_hojas);
    hacerInicio();
    hacerEleccion();
    hacerMensaje();
    hacerConectado();
    for (auto *h : m_hoja) { m_hojas->addWidget(h); h->disponer(false); }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme s) { tema(s != Qt::ColorScheme::Light); });
    tema(QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light);
#else
    tema(true);
#endif

    connect(yo, &Identidad::cambia, this, &Ventana::rehacerListas);
    connect(red, &Red::cambianVistos, this, &Ventana::rehacerListas);
    connect(red, &Red::codigo, this, &Ventana::preguntarCodigo);
    connect(red, &Red::peticion, this, &Ventana::preguntarPeticion);
    connect(red, &Red::abierta, this, &Ventana::abierta);
    connect(red, &Red::emparejado, this, [this](const QString &n) { inicio(tr("Ya puedes conectar con «%1» desde Mis equipos.").arg(n)); });
    connect(red, &Red::cerrada, this, &Ventana::cerrada);
    m_otraVez.setSingleShot(true);
    m_otraVez.setInterval(700);
    connect(&m_otraVez, &QTimer::timeout, this, [this] { m_red->conectar(m_ultimo, m_ultimoPapel, m_ultimoModo); });
    m_avance.setInterval(200);
    connect(&m_avance, &QTimer::timeout, this, [this] {
        if (!m_corte.isValid() || m_cara != Cara::Corte || m_hojas->currentIndex() != Mensaje) { m_avance.stop(); return; }
        m_barra->setValue(int(qMin<qint64>(m_corte.elapsed(), Insiste)));
    });
    // Si se enchufa o se quita un monitor mientras se elige, el dibujo lo dice
    const auto pantallas = [this] { if (m_hojas->currentIndex() == Eleccion) verMesa(); };
    connect(qGuiApp, &QGuiApplication::screenAdded, this, pantallas, Qt::QueuedConnection);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, pantallas, Qt::QueuedConnection);
    rehacerListas();
    setMinimumSize(480, 480);
    resize(QSize(960, 600).boundedTo(screen()->availableSize() - QSize(40, 80))); // que quepa también en una pantalla pequeña
}

void Ventana::tema(bool oscuro)
{
    ponerColores(oscuro);
    setStyleSheet(estilo());
    for (auto *w : findChildren<QWidget *>()) w->update();
}

void Ventana::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    for (auto *h : m_hoja) h->disponer(width() < 600);
    ordenar();
}

// --- las páginas
void Ventana::hacerInicio()
{
    auto *h = new Hoja(226, false);
    m_hoja << h;
    // Este equipo
    auto *yo = new Tarjeta;
    auto *vy = caja(yo, QBoxLayout::TopToBottom, 4, {12, 11, 12, 11});
    vy->addWidget(new Letrero(tr("Este equipo"), 13, true, &Colores::suave));
    vy->addWidget(new Letrero(m_yo->nombre(), 15, true), 1);
    auto *pildora = new Pildora(esteSistema(), &Colores::acentoTexto, &Colores::acentoSuave, false, &Colores::acentoBorde);
    vy->addWidget(pildora);
    h->a->addWidget(yo);
    // Cámara
    auto *vc = caja(m_cajaCamara = new QWidget, QBoxLayout::TopToBottom, 6);
    vc->addWidget(new Letrero(tr("Cámara que prestas"), 13, true, &Colores::suave));
    vc->addWidget(m_camara = new Lista, 1);
    m_camara->setAccessibleName(tr("Cámara que prestas"));
    if (m_red->puede(Papel::Prestar) && m_piezas.camara) for (const auto &u : Camara::lista()) m_camara->addItem(u.nombre, u.id);
    m_camara->setCurrentIndex(m_camara->count() ? qMax(0, m_camara->findData(m_yo->camara())) : -1);
    m_cajaCamara->setVisible(m_camara->count() > 1);
    connect(m_camara, &QComboBox::activated, this, [this] { m_yo->elegirCamara(m_camara->currentData().toString()); });
    h->a->addWidget(m_cajaCamara);
    // Listas
    auto *va = caja(m_aviso = new Tarjeta, QBoxLayout::LeftToRight, 10, {12, 10, 12, 10});
    va->addWidget(m_avisoTexto = new Letrero({}, 13, false));
    m_aviso->hide();
    h->c->addWidget(m_aviso);
    // Versión nueva
    if (m_nueva && m_nueva->vale()) {
        auto *t = new Tarjeta(&Colores::acentoSuave, &Colores::acentoBorde);
        caja(t, QBoxLayout::TopToBottom, 0, {12, 12, 12, 12})->addWidget(ponerFila(m_version, new Boton({}, Boton::Fuerte)));
        h->c->addWidget(t);
        m_busca = new Opcion<QCheckBox>(tr("Buscar versiones nuevas"));
        m_busca->setChecked(m_yo->actualizar());
        connect(m_busca, &QCheckBox::toggled, this, [this](bool si) { m_yo->actualizar(si); m_nueva->buscar(si); });
        h->b->addWidget(m_busca);
        connect(m_version.boton, &QPushButton::clicked, this, [this] { if (m_nueva->estado() == Actualizador::Estado::Bajando) m_nueva->parar(); else if (!m_red->enlace()) m_nueva->poner(); });
        connect(m_nueva, &Actualizador::cambia, this, &Ventana::verNueva);
        connect(m_red, &Red::abierta, m_nueva, &Actualizador::parar); // nunca durante una sesión
        verNueva();
    }
    const auto seccion = [h](QWidget *&en, const QString &t, QLabel *&cuantos, QVBoxLayout *&lista) {
        auto *v = caja(en = new QWidget, QBoxLayout::TopToBottom, 8);
        auto *f = new QHBoxLayout;
        f->addWidget(new Letrero(t, 14, true), 1);
        f->addWidget(cuantos = new Letrero({}, 13, false, &Colores::suave));
        v->addLayout(f);
        v->addLayout(lista = new QVBoxLayout);
        lista->setSpacing(8);
        h->c->addWidget(en);
    };
    seccion(m_cajaMios, tr("Mis equipos"), m_cuantosMios, m_mios);
    seccion(m_cajaOtros, tr("En esta red"), m_cuantosOtros, m_otros);
    // Ninguno todavía
    auto *vv = caja(m_vacio = new QWidget, QBoxLayout::TopToBottom, 12, {10, 10, 10, 10});
    vv->addStretch();
    vv->addWidget(new Dibujo(Dibujo::Vacio, {84, 44}), 0, Qt::AlignCenter);
    for (auto *l : {new Letrero(tr("Aún no hay equipos en tu lista"), 18, true), new Letrero(tr("Abre Pontella en el otro equipo, en esta misma red, y aparecerá aquí para emparejarlos una vez. Si no aparece, escribe su dirección IP."), 14, false, &Colores::suave)}) { l->setAlignment(Qt::AlignCenter); vv->addWidget(l); }
    vv->addStretch();
    h->c->addWidget(m_vacio, 1);
    h->c->addStretch();
    // Dirección a mano
    auto *raya = new Tarjeta(&Colores::borde, &Colores::borde);
    raya->setFixedHeight(1);
    h->b->addWidget(raya);
    h->b->addWidget(new Letrero(tr("Emparejar por IP"), 13, true, &Colores::suave));
    auto *vi = new QBoxLayout(QBoxLayout::TopToBottom);
    vi->setSpacing(7);
    vi->addWidget(m_direccion = new QLineEdit, 1);
    QFont mono(m_direccion->font());
    mono.setFamilies({"Cascadia Mono", "Consolas", "Ubuntu Mono", "Noto Sans Mono", "monospace"});
    m_direccion->setFont(letra(mono, 13, false));
    m_direccion->setPlaceholderText("192.168.1.20");
    m_direccion->setAccessibleName(tr("Dirección IP del otro equipo"));
    m_direccion->setFixedHeight(36);
    vi->addWidget(m_ir = new Boton(tr("Emparejar")));
    m_ir->setAccessibleName(tr("Emparejar con esa dirección IP"));
    h->b->addLayout(vi);
    connect(m_ir, &QPushButton::clicked, this, &Ventana::aMano);
    connect(m_direccion, &QLineEdit::returnPressed, this, &Ventana::aMano);
    h->alCambiar = [=](bool e) {
        for (auto *l : {vy, vc, vi}) l->setDirection(e ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        for (auto *l : {vy, vc}) l->setSpacing(e ? 12 : l == vy ? 4 : 6);
        vy->setAlignment(pildora, e ? Qt::AlignVCenter : Qt::AlignLeft);
        h->a->setSpacing(e ? 10 : 14);
    };
}

void Ventana::hacerEleccion()
{
    auto *h = new Hoja(274, true);
    m_hoja << h;
    h->a->setSpacing(11);
    auto *f = new QHBoxLayout;
    auto *volver = new Boton(tr("← Volver"), Boton::Plano);
    volver->setAccessibleName(tr("Volver"));
    f->addWidget(volver);
    f->addStretch();
    f->addWidget(m_ultima = new Pildora(tr("Última usada"), &Colores::acentoTexto, &Colores::acentoSuave, false, &Colores::acentoBorde));
    h->a->addLayout(f);
    auto *v = new QVBoxLayout;
    v->setSpacing(1);
    v->addWidget(new Letrero(tr("Conectar con"), 13, false, &Colores::suave));
    v->addWidget(m_aQuien = new Letrero({}, 16, true));
    h->a->addLayout(v);
    // Cada grupo, en su caja: así las opciones de uno no desmarcan las del otro
    const auto grupo = [h](const QString &t, QBoxLayout::Direction d) {
        auto *v = new QVBoxLayout;
        v->setSpacing(6);
        v->addWidget(new Letrero(t, 13, true, &Colores::suave));
        auto *w = new QWidget;
        w->setAccessibleName(t);
        auto *l = caja(w, d, 6);
        v->addWidget(w);
        h->a->addLayout(v);
        return l;
    };
    auto *gd = grupo(tr("Dirección"), QBoxLayout::LeftToRight);
    gd->addWidget(m_dir[0] = new Opcion<QRadioButton>(tr("Usar sus monitores"), false), 1);
    gd->addWidget(m_dir[1] = new Opcion<QRadioButton>(tr("Prestarle los míos"), false), 1);
    auto *gm = grupo(tr("Modo de pantalla"), QBoxLayout::TopToBottom);
    for (int i = 0; i < 3; ++i) gm->addWidget(m_modo[i] = new Opcion<QRadioButton>(nombreModo(Modo(i))), 1);
    h->b->addWidget(m_conectar = new Boton(tr("Conectar ahora"), Boton::Fuerte, true));

    h->c->setSpacing(10);
    f = new QHBoxLayout;
    f->addWidget(new Letrero(tr("Así quedará tu mesa"), 14, true), 1);
    f->addWidget(new Letrero(tr("Vista previa"), 13, true, &Colores::acentoTexto));
    h->c->addLayout(f);
    auto *escena = new Tarjeta;
    v = new QVBoxLayout(escena);
    v->setContentsMargins(14, 14, 14, 14);
    v->setSpacing(12);
    v->addWidget(m_mesa = new Mesa);
    auto *nota = new Tarjeta(&Colores::fondo, &Colores::borde, &Colores::acento);
    caja(nota, QBoxLayout::TopToBottom, 0, {13, 10, 12, 10})->addWidget(m_explica = new Letrero({}, 13, false, &Colores::suave));
    v->addWidget(nota);
    v->addStretch();
    h->c->addWidget(escena, 1);

    h->alCambiar = [gm](bool e) { gm->setDirection(e ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom); };
    connect(volver, &QPushButton::clicked, this, [this] { inicio(); });
    for (auto *r : {m_dir[0], m_dir[1], m_modo[0], m_modo[1], m_modo[2]}) connect(r, &QRadioButton::toggled, this, [this](bool si) { if (si) verMesa(); });
    connect(m_conectar, &QPushButton::clicked, this, [this] {
        const auto *q = m_yo->equipo(m_elegido);
        if (!q) { inicio(); return; }
        auto e = *q;
        const auto papel = papelElegido();
        e.modo = modoElegido();
        e.papel = aTexto(papel);
        m_yo->guardar(e);
        llamar(e.huella, papel, e.modo);
    });
}

void Ventana::hacerMensaje()
{
    auto *h = new Hoja(226, false);
    m_hoja << h;
    h->a->setSpacing(12);
    m_estado = ficha(tr("Estado"), {}, {});
    static_cast<Tarjeta *>(m_estado.caja)->poner(&Colores::avisoSuave, &Colores::avisoBorde);
    static_cast<Letrero *>(m_estado.etiqueta)->tinta(&Colores::avisoTexto);
    m_este = ficha(tr("Este equipo"), m_yo->nombre(), esteSistema());
    m_otro = ficha({}, {}, {});
    m_esteAbajo = ficha(tr("Este equipo"), m_yo->nombre(), esteSistema());
    h->a->addWidget(m_estado.caja, 1);
    h->a->addWidget(m_este.caja, 1);
    h->a->addWidget(m_flecha = new Dibujo(Dibujo::Flecha, {20, 20}), 0, Qt::AlignCenter);
    h->a->addWidget(m_otro.caja, 1);
    h->b->addWidget(m_esteAbajo.caja);
    // Solo el otro equipo, en grande
    auto *vq = caja(m_quien = new QWidget, QBoxLayout::TopToBottom, 14);
    vq->addWidget(new Dibujo(Dibujo::Equipo, {60, 60}), 0, Qt::AlignCenter);
    vq->addWidget(m_quienNombre = new Letrero({}, 16, true), 1);
    vq->addWidget(m_quienSistema = new Letrero({}, 13, false, &Colores::suave));
    vq->addWidget(m_emparejado = new Pildora(tr("Emparejado"), &Colores::enRedTexto, &Colores::enRedSuave, true), 0, Qt::AlignCenter);
    h->a->addWidget(m_quien, 1);

    h->c->addStretch();
    h->c->addWidget(m_antetitulo = new Letrero(tr("Petición entrante"), 13, true, &Colores::acentoTexto));
    auto *f = new QHBoxLayout;
    f->setSpacing(10);
    f->addWidget(m_triangulo = new Dibujo(Dibujo::Triangulo, {26, 26}, &Colores::aviso), 0, Qt::AlignTop);
    f->addWidget(m_titulo = new Letrero({}, 18, true), 1);
    h->c->addLayout(f);
    auto *vc = caja(m_cajaCodigo = new Tarjeta(&Colores::tarjeta, &Colores::acento, nullptr, false, 2), QBoxLayout::TopToBottom, 0, {14, 18, 14, 18});
    vc->addWidget(m_codigo = new QLabel);
    m_codigo->setObjectName("codigo");
    m_codigo->setTextFormat(Qt::PlainText);
    m_codigo->setAlignment(Qt::AlignCenter);
    QFont mono(m_codigo->font());
    mono.setFamilies({"Cascadia Mono", "Consolas", "Ubuntu Mono", "Noto Sans Mono", "monospace"});
    mono.setLetterSpacing(QFont::AbsoluteSpacing, 6);
    m_codigo->setFont(letra(mono, 40, true));
    m_codigo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    h->c->addWidget(m_cajaCodigo);
    h->c->addWidget(m_texto = new Letrero({}, 14, false, &Colores::suave));
    h->c->addWidget(m_barra = new QProgressBar);
    m_barra->setRange(0, Insiste);
    m_barra->setTextVisible(false);
    m_barra->setFixedHeight(10);
    m_barra->setAccessibleName(tr("Tiempo que lleva intentando volver a conectar"));
    h->c->addWidget(m_consejo = new Letrero(tr("Comprueba que sigue encendido, sin suspender y en la misma red."), 13, false, &Colores::suave));
    h->c->addWidget(m_siempre = new Opcion<QCheckBox>(QString()));
    f = new QHBoxLayout;
    f->setSpacing(10);
    f->addStretch();
    f->addWidget(m_no = new Boton({}));
    f->addWidget(m_si = new Boton({}, Boton::Fuerte));
    h->c->addLayout(f);
    h->c->addStretch();
    m_calma.setSingleShot(true);
    m_calma.setInterval(800);
    connect(&m_calma, &QTimer::timeout, this, [this] { m_si->setEnabled(true); });
    connect(m_si, &QPushButton::clicked, this, [this] { if (const auto f = m_alSi) f(); });
    connect(m_no, &QPushButton::clicked, this, [this] { m_corte.invalidate(); m_otraVez.stop(); if (m_red->enlace()) m_red->terminar(); else inicio(); });
    h->alCambiar = [=, this](bool e) {
        for (auto *l : {h->a, vq}) l->setDirection(e ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        m_flecha->tumbar(e);
        for (auto *l : {m_quienNombre, m_quienSistema}) l->setAlignment(e ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignCenter);
        h->abajo->setVisible(!e && m_cara == Cara::Corte); // en una columna sobra: es este mismo equipo
    };
}

void Ventana::hacerConectado()
{
    auto *h = new Hoja(238, true);
    m_hoja << h;
    auto *v = caja(m_enUso = new Tarjeta(&Colores::alerta, &Colores::alerta), QBoxLayout::TopToBottom, 8, {12, 12, 12, 12});
    v->addWidget(new Letrero(tr("En uso ahora"), 13, true, &Colores::blanco));
    const auto uso = [v](QWidget *&en, Dibujo::Que q, QLabel *&t) {
        auto *f = caja(en = new QWidget, QBoxLayout::LeftToRight, 8);
        f->addWidget(new Dibujo(q, {16, 16}, &Colores::blanco), 0, Qt::AlignTop);
        f->addWidget(t = new Letrero({}, 13, true, &Colores::blanco), 1);
        v->addWidget(en);
    };
    uso(m_usoCamara, Dibujo::Camara, m_textoCamara);
    v->addWidget(m_cualCamara = new Letrero({}, 13, false, &Colores::blanco));
    uso(m_usoMicro, Dibujo::Micro, m_textoMicro);
    h->a->addWidget(m_enUso);
    v = caja(m_control = new Tarjeta, QBoxLayout::TopToBottom, 8, {12, 12, 12, 12});
    v->addWidget(m_queControl = new Letrero({}, 13, true, &Colores::suave));
    v->addWidget(m_raton = new Opcion<QCheckBox>(tr("Ratón")));
    v->addWidget(m_teclado = new Opcion<QCheckBox>(tr("Teclado")));
    v->addWidget(m_notaControl = new Letrero({}, 13, false, &Colores::suave));
    v->addWidget(m_copias = new Opcion<QCheckBox>(tr("Portapapeles")));
    v->addWidget(m_notaCopias = new Letrero({}, 13, false, &Colores::suave));
    h->a->addWidget(m_control);
    h->b->addWidget(m_pasar = new Boton({}, Boton::Fuerte, true), 1);
    h->b->addWidget(m_cortar = new Boton(tr("Desconectar"), Boton::Peligro, true), 1);

    auto *f = new QHBoxLayout;
    auto *vn = new QVBoxLayout;
    vn->setSpacing(0);
    vn->addWidget(new Letrero(tr("Conectado con"), 13, false, &Colores::suave));
    vn->addWidget(m_conQuien = new Letrero({}, 18, true));
    f->addLayout(vn, 1);
    f->addWidget(m_marcha = new Pildora({}, &Colores::enRedTexto, &Colores::enRedSuave, true));
    h->c->addLayout(f);
    v = caja(m_cajaArchivos = new Tarjeta(&Colores::tarjeta, &Colores::acentoBorde), QBoxLayout::TopToBottom, 12, {12, 12, 12, 12});
    const auto hacer = [v](Fila &q, Boton *b) { v->addWidget(ponerFila(q, b)); };
    hacer(m_llega, new Boton(tr("Cancelar")));
    hacer(m_sale, new Boton(tr("Cancelar")));
    hacer(m_espera, new Boton(tr("Enviar"), Boton::Fuerte));
    hacer(m_noticia, new Boton(tr("Ponerlo para pegar")));
    m_espera.barra->hide();
    m_noticia.barra->hide();
    h->c->addWidget(m_cajaArchivos);
    const auto pulsar = [this](const Fila &q, void (Archivos::*que)()) { connect(q.boton, &QPushButton::clicked, this, [this, que] { if (m_sesion && m_sesion->archivos()) (m_sesion->archivos()->*que)(); }); };
    pulsar(m_llega, &Archivos::cancelarLlegada);
    pulsar(m_sale, &Archivos::cancelarEnvio);
    pulsar(m_espera, &Archivos::enviar);
    pulsar(m_noticia, &Archivos::ponerAparte);
    connect(m_copias, &QCheckBox::clicked, this, [this](bool si) { if (m_sesion) m_sesion->compartir(si); });
    f = new QHBoxLayout;
    f->setSpacing(10);
    m_queModo = ficha(tr("Modo y dirección"), {}, {});
    static_cast<Letrero *>(m_queModo.detalle)->tinta(&Colores::acentoTexto);
    m_pantallas = ficha(tr("Pantallas activas"), {}, {});
    f->addWidget(m_queModo.caja, 1);
    f->addWidget(m_pantallas.caja, 1);
    h->c->addLayout(f);
    v = caja(m_reparto = new Tarjeta, QBoxLayout::TopToBottom, 8, {12, 12, 12, 12});
    v->addWidget(new Letrero(tr("Qué se ve en cada monitor"), 13, true, &Colores::suave));
    v->addWidget(m_activos = new Mesa);
    v->addWidget(m_resumen = new Letrero({}, 13, false, &Colores::suave));
    h->c->addWidget(m_reparto);
    h->c->addStretch();
    v = caja(m_atajo = new Tarjeta(&Colores::tarjeta, &Colores::bordeFuerte), QBoxLayout::TopToBottom, 8, {14, 12, 14, 12});
    auto *ft = caja(m_teclas = new QWidget, QBoxLayout::LeftToRight, 8);
    ft->addWidget(new Tecla(tr("Ctrl izquierdo")));
    ft->addWidget(new Letrero("+", 13, true, &Colores::acentoTexto));
    ft->addWidget(new Tecla(tr("Ctrl derecho")));
    ft->addStretch();
    v->addWidget(m_teclas);
    v->addWidget(m_comoCambiar = new Letrero({}, 14, true));
    v->addWidget(m_mando = new Letrero({}, 13, false, &Colores::suave));
    h->c->addWidget(m_atajo);
    for (auto *q : {m_raton, m_teclado}) connect(q, &QCheckBox::clicked, this, [this] { if (m_sesion) m_sesion->permitir(m_raton->isChecked(), m_teclado->isChecked()); });
    connect(m_pasar, &QPushButton::clicked, this, [this] { if (m_sesion) m_sesion->cambiar(true); });
    connect(m_cortar, &QPushButton::clicked, this, [this] { if (m_red->enlace()) m_red->terminar(); else inicio(); });
}

// --- inicio
void Ventana::ordenar()
{
    // Como se ve: con dos paneles, primero el izquierdo entero; con uno, la dirección va al final
    QList<QWidget *> l{m_camara}, b;
    for (auto *v : {m_mios, m_otros}) for (int i = 0; i < v->count(); ++i) if (auto *w = v->itemAt(i)->widget()) for (auto *q : w->findChildren<QPushButton *>()) b << q;
    if (m_busca) b.prepend(m_version.boton);
    QList<QWidget *> abajo{m_direccion, m_ir};
    if (m_busca) abajo.prepend(m_busca);
    if (m_hoja[Inicio]->estrecha()) l << b << abajo;
    else l << abajo << b;
    for (int i = 1; i < l.size(); ++i) setTabOrder(l[i - 1], l[i]);
}

void Ventana::verNueva()
{
    using E = Actualizador::Estado;
    using F = Actualizador::Fallo;
    const auto e = m_nueva->estado();
    const auto f = m_nueva->fallo();
    m_version.caja->parentWidget()->setVisible(e != E::Nada);
    if (e == E::Nada) return;
    m_version.texto->setText(e == E::Hay ? tr("Hay una versión nueva: Pontella %1").arg(m_nueva->version()) : e == E::Bajando ? tr("Descargando Pontella %1…").arg(m_nueva->version()) : tr("Instalando Pontella %1…").arg(m_nueva->version()));
    m_version.barra->setVisible(e == E::Bajando);
    m_version.barra->setValue(int(m_nueva->hecho() * 1000 / qMax<qint64>(1, m_nueva->bytes())));
    m_version.detalle->setText(e == E::Bajando ? tr("Puedes seguir usando Pontella.") : e == E::Poniendo ? tr("El sistema te pedirá permiso. Al terminar, Pontella se abrirá sola.")
        : f == F::Red ? tr("No se ha podido descargar. Comprueba la conexión a internet.") : f == F::Firma ? tr("Lo descargado no es de Pontella o está dañado: no se ha instalado.") : f == F::Instalar ? tr("No se ha instalado. Vuelve a intentarlo y acepta cuando el sistema pida permiso.")
        : tr("Pontella se cerrará un momento. Actualiza también el otro equipo."));
    static_cast<Letrero *>(m_version.detalle)->tinta(e == E::Hay && f != F::Ninguno ? &Colores::avisoTexto : &Colores::suave);
    m_version.boton->setText(e == E::Bajando ? tr("Cancelar") : f != F::Ninguno ? tr("Reintentar") : tr("Actualizar"));
    m_version.boton->setVisible(e != E::Poniendo);
    // Mientras se instala, ni se llama ni entra nadie
    m_red->ocupar(e == E::Poniendo);
    for (auto *w : std::initializer_list<QWidget *>{m_cajaMios, m_cajaOtros, m_direccion, m_ir}) w->setEnabled(e != E::Poniendo);
}

void Ventana::rehacerListas()
{
    // La lista cambia sola mientras se usa: quien iba con el teclado sigue donde estaba
    auto *antes = m_hojas->currentIndex() == Inicio ? focusWidget() : nullptr;
    const QString foco = antes ? antes->property("clave").toString() : QString();
    vaciar(m_mios);
    vaciar(m_otros);
    const auto fila = [](QVBoxLayout *en, Tarjeta *t, const QString &nombre, const QString &detalle, QWidget *estado, QWidget *debajo = nullptr) {
        auto *todo = caja(t, QBoxLayout::TopToBottom, 4, {14, 11, 12, 11});
        auto *f = new QHBoxLayout;
        f->setSpacing(6);
        todo->addLayout(f);
        if (debajo) todo->addWidget(debajo);
        auto *v = new QVBoxLayout;
        v->setSpacing(3);
        v->addWidget(new Letrero(nombre, 15, true));
        auto *d = new QHBoxLayout;
        d->setSpacing(8);
        d->addWidget(new Letrero(detalle, 13, false, &Colores::suave));
        if (estado) d->addWidget(estado);
        d->addStretch();
        v->addLayout(d);
        f->addLayout(v, 1);
        en->addWidget(t);
        return f;
    };
    const auto poner = [&foco](QBoxLayout *f, Boton *b, const QString &clave, const QString &voz) {
        b->setProperty("clave", clave);
        b->setAccessibleName(voz);
        f->addWidget(b);
        if (clave == foco) QTimer::singleShot(0, b, [b] { b->setFocus(); });
    };
    const bool algo = m_red->puede(Papel::Usar) || m_red->puede(Papel::Prestar);
    for (const auto &e : m_yo->equipos()) {
        const bool esta = m_red->visto(e.huella);
        const QString id = QString::fromLatin1(e.huella.toHex());
        QWidget *permiso = nullptr;
        if (const bool presta = e.automatico[int(Papel::Prestar)], usa = e.automatico[int(Papel::Usar)]; presta || usa) {
            permiso = new QWidget;
            auto *l = caja(permiso, QBoxLayout::LeftToRight, 4);
            l->addWidget(new Letrero(presta && usa ? tr("Entra sin preguntar") : usa ? tr("Controla este equipo sin preguntar") : tr("Usa tus monitores sin preguntar"), 13, false, &Colores::avisoTexto), 1);
            auto *b = new Boton(tr("Volver a preguntar"), Boton::Plano);
            connect(b, &QPushButton::clicked, this, [this, h = e.huella] { if (const auto *q = m_yo->equipo(h)) { auto c = *q; c.automatico = {}; m_yo->guardar(c); } });
            poner(l, b, "preguntar" + id, tr("Volver a preguntar cuando llame «%1»").arg(e.nombre));
        }
        auto *f = fila(m_mios, new Tarjeta(esta ? &Colores::tarjeta : &Colores::lado, &Colores::borde, esta ? &Colores::enRed : &Colores::sinRed), e.nombre, delSistema(e.sistema),
            new Pildora(esta ? tr("En la red") : tr("No se ve ahora"), esta ? &Colores::enRedTexto : &Colores::suave, esta ? &Colores::enRedSuave : &Colores::sinRedSuave, true), permiso);
        auto *o = new Boton(tr("Olvidar"), Boton::Plano);
        connect(o, &QPushButton::clicked, this, [this, e] {
            m_llamando = e.nombre;
            mostrar(Cara::Olvidar, tr("¿Olvidar «%1»?").arg(e.nombre), tr("Para volver a conectarlos habrá que emparejarlos otra vez."), tr("Olvidar"), tr("Cancelar"), e.sistema);
            m_alSi = [this, h = e.huella] { m_yo->olvidar(h); inicio(); };
        });
        poner(f, o, "olvidar" + id, tr("Olvidar «%1»").arg(e.nombre));
        if (!algo) continue;
        // Aunque no se vea se puede intentar: a lo mejor está encendido y no se anuncia
        auto *b = new Boton(tr("Conectar"), esta ? Boton::Fuerte : Boton::Normal);
        connect(b, &QPushButton::clicked, this, [this, h = e.huella] { elegir(h); });
        poner(f, b, "conectar" + id, tr("Conectar con «%1»").arg(e.nombre));
    }
    if (!algo) m_mios->addWidget(new Letrero(tr("Este equipo todavía no puede prestar sus monitores ni usar los de otro."), 13, false, &Colores::suave));
    const auto mios = m_yo->equipos().size();
    int otros = 0;
    for (const auto &v : m_red->vistos()) {
        bool mio = false;
        for (const auto &e : m_yo->equipos()) mio = mio || Red::idDe(e.huella) == v.id;
        if (mio) continue;
        ++otros;
        auto *f = fila(m_otros, new Tarjeta(&Colores::lado, &Colores::bordeFuerte, nullptr, true), v.nombre, delSistema(v.sistema) + " · " + v.direccion, nullptr);
        auto *b = new Boton(tr("Emparejar"));
        connect(b, &QPushButton::clicked, this, [this, v] {
            if (m_red->enlace()) return;
            m_llamando = v.nombre;
            m_paraSesion = false;
            esperar(tr("Llamando a «%1»…").arg(v.nombre), tr("En el otro equipo tiene que estar abierto Pontella."), v.sistema);
            m_red->emparejar(v.direccion, v.puerto);
        });
        poner(f, b, "emparejar" + v.id, tr("Emparejar con «%1»").arg(v.nombre));
    }
    if (!otros) m_otros->addWidget(new Letrero(tr("Buscando… Pontella tiene que estar abierto en el otro equipo."), 13, false, &Colores::suave));
    m_cuantosMios->setText(mios == 1 ? tr("1 emparejado") : tr("%1 emparejados").arg(mios));
    m_cuantosOtros->setText(!otros ? QString() : otros == 1 ? tr("1 equipo nuevo") : tr("%1 equipos nuevos").arg(otros));
    m_cajaMios->setVisible(mios);
    m_cajaOtros->setVisible(mios || otros);
    m_vacio->setVisible(!mios && !otros);
    ordenar();
}

void Ventana::aMano()
{
    if (m_red->enlace()) return;
    // Dirección, con el puerto detrás si no es el normal
    const auto partes = m_direccion->text().trimmed().split(':');
    const QHostAddress d(partes[0]);
    bool bien = true;
    const auto puerto = partes.size() > 1 ? partes[1].toUShort(&bien) : Red::Puerto;
    if (d.protocol() != QAbstractSocket::IPv4Protocol || partes.size() > 2 || !bien || !puerto) { inicio(tr("Esa dirección no es válida. Tiene que ser como 192.168.1.20."), true); m_direccion->setFocus(); return; }
    m_llamando = d.toString();
    m_paraSesion = false;
    esperar(tr("Llamando a %1…").arg(m_llamando), tr("En el otro equipo tiene que estar abierto Pontella."));
    m_red->emparejar(m_llamando, puerto);
}

void Ventana::inicio(const QString &aviso, bool malo)
{
    m_llamando.clear();
    m_alSi = nullptr;
    static_cast<Tarjeta *>(m_aviso)->poner(malo ? &Colores::avisoSuave : &Colores::enRedSuave, malo ? &Colores::avisoBorde : &Colores::enRed);
    m_avisoTexto->setText(aviso);
    m_aviso->setVisible(!aviso.isEmpty());
    if (m_hojas->currentIndex() == Inicio) { if (!aviso.isEmpty()) m_hoja[Inicio]->subir(); return; }
    m_hojas->setCurrentIndex(Inicio);
    m_hoja[Inicio]->subir();
    // Al primer botón de la lista: el único que hay sin riesgo de aceptar nada
    for (auto *b : m_cajaMios->findChildren<QPushButton *>()) if (b->isVisibleTo(this) && b->property("clave").toString().startsWith("conectar")) { b->setFocus(); return; }
    m_direccion->setFocus();
}

// --- mensajes
void Ventana::mostrar(Cara cara, const QString &titulo, const QString &texto, const QString &si, const QString &no, const QString &sistema, const QString &codigo)
{
    m_alSi = nullptr;
    m_cara = cara;
    const bool solo = cara == Cara::Peticion || cara == Cara::Olvidar, mal = cara == Cara::Corte || cara == Cara::Fallo;
    m_estado.caja->setVisible(mal);
    m_estado.nombre->setText(cara == Cara::Corte ? tr("Reconectando…") : tr("Sin conexión"));
    m_estado.detalle->setText(tr("Hasta 30 segundos"));
    m_estado.detalle->setVisible(cara == Cara::Corte);
    m_este.caja->setVisible(!solo && !mal);
    m_flecha->setVisible(!solo && !mal);
    m_otro.caja->setVisible(!solo && !m_llamando.isEmpty());
    const bool nuevo = cara == Cara::Codigo;
    static_cast<Tarjeta *>(m_otro.caja)->poner(mal ? &Colores::tarjeta : &Colores::acentoSuave, mal ? &Colores::borde : &Colores::acentoBorde);
    static_cast<Letrero *>(m_otro.etiqueta)->tinta(mal ? &Colores::suave : &Colores::acentoTexto);
    m_otro.etiqueta->setText(nuevo ? tr("Equipo nuevo") : tr("El otro equipo"));
    m_otro.nombre->setText(m_llamando);
    m_otro.detalle->setText(delSistema(sistema));
    m_otro.detalle->setVisible(!sistema.isEmpty());
    m_quien->setVisible(solo);
    m_quienNombre->setText(m_llamando);
    m_quienSistema->setText(delSistema(sistema));
    m_hoja[Mensaje]->abajo->setVisible(cara == Cara::Corte && !m_hoja[Mensaje]->estrecha());
    m_hoja[Mensaje]->centrar(!mal);

    m_antetitulo->setVisible(cara == Cara::Peticion);
    m_triangulo->setVisible(mal);
    m_titulo->setText(titulo);
    m_texto->setText(texto);
    m_texto->setVisible(!texto.isEmpty());
    m_codigo->setText(codigo);
    m_codigo->setAccessibleName(tr("Código: %1").arg(codigo));
    m_cajaCodigo->setVisible(!codigo.isEmpty());
    m_barra->setVisible(cara == Cara::Corte);
    m_consejo->setVisible(cara == Cara::Corte);
    m_siempre->hide();
    m_si->setText(si);
    m_si->setVisible(!si.isEmpty());
    // Lo que abre otro equipo puede salir justo donde se iba a hacer clic: hasta que dé tiempo a verlo, no se puede aceptar
    const bool deFuera = cara == Cara::Codigo || cara == Cara::Peticion;
    m_si->setEnabled(!deFuera);
    if (deFuera) m_calma.start(); else m_calma.stop();
    m_no->setText(no);
    if (m_hojas->currentIndex() != Mensaje) m_hoja[Mensaje]->subir();
    m_hojas->setCurrentIndex(Mensaje);
    m_no->setFocus(); // lo que da acceso nunca se acepta con un Intro perdido
}

void Ventana::esperar(const QString &titulo, const QString &texto, const QString &sistema) { mostrar(Cara::Llamando, titulo, texto, {}, tr("Cancelar"), sistema); }

QString Ventana::nombreOtro() const { return m_red->enlace() ? m_red->enlace()->otro().nombre : QString(); }
QString Ventana::sistemaOtro() const { return m_red->enlace() ? m_red->enlace()->otro().sistema : QString(); }

void Ventana::preguntarCodigo(const QString &n)
{
    m_llamando = nombreOtro();
    mostrar(Cara::Codigo, tr("Comprueba el código en los dos equipos"), tr("¿Aparece este mismo número en la pantalla de «%1»? Acepta en los dos solo si es idéntico.").arg(m_llamando), tr("Sí, es el mismo"), tr("No, cancelar"), sistemaOtro(), n.left(3) + ' ' + n.mid(3));
    m_alSi = [this] {
        m_si->setEnabled(false);
        m_si->setText(tr("Esperando al otro equipo…"));
        if (auto *e = m_red->enlace()) e->codigoIgual();
    };
    raise();
    activateWindow();
}

void Ventana::preguntarPeticion()
{
    m_llamando = nombreOtro();
    const bool presto = m_red->enlace()->papel() == Papel::Prestar;
    const Modo modo = m_red->enlace()->modo();
    QString titulo, texto;
    if (modo != Modo::Extender) {
        titulo = presto ? tr("«%1» quiere enseñar su pantalla en tus monitores") : tr("«%1» quiere ver y manejar este equipo");
        texto = presto ? tr("Se manejará con el teclado y el ratón de este equipo, que también le presta la cámara, el sonido y el portapapeles.") : tr("Verá lo mismo que tú en esta pantalla y lo controlará con su teclado y su ratón. También se comparten su cámara, su sonido y el portapapeles.");
    } else {
        titulo = presto ? tr("«%1» quiere usar tus monitores") : tr("«%1» quiere prestarte sus monitores");
        texto = presto ? tr("También el teclado, el ratón, la cámara, el sonido y el portapapeles de este equipo.") : tr("También su teclado y su ratón, que controlarán este equipo, y su cámara, su sonido y su portapapeles.");
    }
    mostrar(Cara::Peticion, titulo.arg(m_llamando), texto, tr("Aceptar"), tr("Rechazar"), sistemaOtro());
    m_siempre->setChecked(false);
    m_siempre->setText(presto ? tr("Dejarle usar mis monitores sin volver a preguntar") : tr("Dejarle controlar este equipo sin volver a preguntar"));
    m_siempre->show();
    m_alSi = [this] {
        auto *e = m_red->enlace();
        if (!e) return;
        if (const auto *q = m_yo->equipo(e->otro().huella); q && m_siempre->isChecked()) { auto c = *q; c.automatico[int(e->papel())] = true; m_yo->guardar(c); }
        e->responder(true);
    };
    raise();
    activateWindow();
}

// --- dirección y modo
Papel Ventana::papelElegido() const { return m_dir[1]->isChecked() ? Papel::Prestar : Papel::Usar; }
Modo Ventana::modoElegido() const { return m_modo[1]->isChecked() ? Modo::Replicar : m_modo[2]->isChecked() ? Modo::Mixto : Modo::Extender; }

void Ventana::elegir(const QByteArray &huella)
{
    const auto *q = m_yo->equipo(huella);
    if (!q) return;
    m_elegido = huella;
    Papel p = q->papel == aTexto(Papel::Prestar) ? Papel::Prestar : Papel::Usar;
    if (!m_red->puede(p)) p = contrario(p);
    if (!m_red->puede(p)) return;
    m_dir[0]->setVisible(m_red->puede(Papel::Usar));
    m_dir[1]->setVisible(m_red->puede(Papel::Prestar));
    m_dir[p == Papel::Prestar]->setChecked(true);
    m_modo[int(q->modo)]->setChecked(true);
    m_aQuien->setText(q->nombre);
    verMesa();
    m_hojas->setCurrentIndex(Eleccion);
    m_hoja[Eleccion]->subir();
    m_dir[p == Papel::Prestar]->setFocus();
}

void Ventana::verMesa()
{
    const auto *q = m_yo->equipo(m_elegido);
    if (!q) return;
    const Papel papel = papelElegido();
    const Modo modo = modoElegido();
    const bool presto = papel == Papel::Prestar;
    const auto mios = m_piezas.monitores().size();
    const QString n = entre(q->nombre);
    m_ultima->setVisible(q->papel == aTexto(papel) && q->modo == modo);
    m_mesa->previa(m_yo->nombre(), q->nombre, papel, modo, int(mios));
    QString t = presto ? tr("Trabajas en %1 desde aquí, con tu teclado y tu ratón. ").arg(n) : tr("El teclado y el ratón de %1 controlan este equipo. ").arg(n);
    if (modo == Modo::Extender) t += presto ? tr("Tus monitores son pantallas nuevas de %1.").arg(n) : tr("Sus monitores son pantallas nuevas de este equipo.");
    else if (modo == Modo::Replicar) t += presto ? tr("Ves y manejas aquí la misma pantalla que ya tiene %1.").arg(n) : tr("Sus monitores enseñan lo mismo que la pantalla de este equipo.");
    else if (presto && mios == 1) t += tr("Solo tienes un monitor: enseña la pantalla de %1 y no queda ninguno para ampliarla.").arg(n);
    else t += presto ? tr("Tu monitor principal enseña la pantalla de %1 y los demás la amplían.").arg(n) : tr("Su monitor principal enseña tu pantalla y los demás la amplían. Si solo tiene uno, no se amplía.");
    m_explica->setText(t);
    m_mesa->setAccessibleName(tr("Dibujo de cómo quedará la mesa"));
    m_mesa->setAccessibleDescription(t);
}

void Ventana::llamar(const QByteArray &huella, Papel papel, Modo modo)
{
    const auto *q = m_yo->equipo(huella);
    if (!q || m_red->enlace()) return;
    m_ultimo = huella;
    m_ultimoPapel = papel;
    m_ultimoModo = modo;
    m_paraSesion = true;
    m_llamando = q->nombre;
    esperar(tr("Llamando a «%1»…").arg(m_llamando), tr("Si pregunta, acepta en el otro equipo."), q->sistema);
    m_red->conectar(huella, papel, modo);
}

// --- la sesión
void Ventana::abierta()
{
    m_corte.invalidate();
    m_fallo.clear();
    m_alSi = nullptr;
    m_llamando = nombreOtro();
    m_sesion = std::make_unique<Sesion>(m_red, m_piezas);
    connect(m_sesion.get(), &Sesion::fallo, this, [this](const QString &t) { m_fallo = t; });
    connect(m_sesion.get(), &Sesion::cambia, this, [this] {
        conectados();
        if (std::exchange(m_estabaAlla, m_sesion->alla()) == m_sesion->alla()) return; // la cámara o el micrófono
        if (m_sesion->papel() == Papel::Prestar && !m_sesion->alla() && !m_piezas.oculta) { raise(); activateWindow(); }
    });
    m_estabaAlla = false;
    if (auto *a = m_sesion->archivos()) {
        connect(a, &Archivos::cambia, this, &Ventana::verArchivos);
        connect(a, &Archivos::terminado, this, &Ventana::avisarArchivos);
    }
    if (const auto q = std::exchange(m_quitado, {}); !q.con.isEmpty() && q.con == m_red->enlace()->otro().huella) { m_sesion->permitir(q.raton, q.teclado); m_sesion->compartir(q.copias); }
    conectados();
    verArchivos();
}

// --- los archivos copiados
static QString cuales(const Archivos::Que &q) { return q.n < 1 ? Ventana::tr("lo que has copiado") : q.n == 1 ? entre(q.nombre) : q.n == 2 ? Ventana::tr("%1 y 1 más").arg(entre(q.nombre)) : Ventana::tr("%1 y %2 más").arg(entre(q.nombre)).arg(q.n - 1); }
static QString pesa(qint64 b) { return QLocale().formattedDataSize(b, b < 10 << 20 ? 1 : 0, QLocale::DataSizeTraditionalFormat); }

void Ventana::verArchivos()
{
    auto *a = m_sesion ? m_sesion->archivos() : nullptr;
    const auto marcha = [](const Fila &q, const Archivos::Marcha &m, const QString &texto) {
        q.caja->setVisible(m.hay);
        if (!m.hay) return;
        q.texto->setText(texto.arg(cuales(m)));
        q.barra->setValue(m.bytes ? int(m.hecho * 1000. / m.bytes) : 0);
        q.barra->setAccessibleName(q.texto->text());
        q.detalle->setText(m.porSegundo ? tr("%1 de %2 · %3 por segundo").arg(pesa(m.hecho), pesa(m.bytes), pesa(m.porSegundo)) : tr("%1 de %2").arg(pesa(m.hecho), pesa(m.bytes)));
    };
    const bool espera = a && (a->espera() || a->contando());
    const QString noticia = a ? queHaPasado() : QString();
    m_cajaArchivos->setVisible(a && (a->llega().hay || a->sale().hay || espera || !noticia.isEmpty()));
    if (!a) return;
    marcha(m_llega, a->llega(), tr("Recibiendo %1"));
    marcha(m_sale, a->sale(), tr("Enviando %1"));
    m_espera.caja->setVisible(espera);
    m_espera.boton->setVisible(a->espera());
    m_espera.detalle->setVisible(a->espera());
    if (espera) {
        const auto q = a->pendiente();
        m_espera.texto->setText(a->espera() ? tr("¿Enviar %1?").arg(cuales(q)) : tr("Mirando lo que has copiado…"));
        m_espera.detalle->setText(q.bytes > Archivos::Auto ? tr("Ocupa %1. Lo que pasa de 100 MB no se envía hasta que lo digas.").arg(pesa(q.bytes)) : tr("Ocupa %1. No se envía hasta que lo digas.").arg(pesa(q.bytes)));
    }
    m_noticia.caja->setVisible(!noticia.isEmpty());
    m_noticia.texto->setText(noticia);
    const int o = a->aviso() == Archivos::Aviso::Enviado ? a->omitidos() : 0;
    m_noticia.detalle->setVisible(o);
    m_noticia.detalle->setText(o == 1 ? tr("1 no se ha enviado: es un enlace, un acceso directo o no se puede leer.") : tr("%1 no se han enviado: son enlaces, accesos directos o no se pueden leer.").arg(o));
    m_noticia.boton->setVisible(a->aviso() == Archivos::Aviso::ListoAparte);
}

QString Ventana::queHaPasado() const
{
    const auto *a = m_sesion->archivos();
    const QString q = cuales(a->deQue()), otro = entre(m_llamando);
    switch (a->aviso()) {
    case Archivos::Aviso::Nada: return {};
    case Archivos::Aviso::Enviado: return tr("Enviado: %1. Ya se puede pegar en %2.").arg(q, otro);
    case Archivos::Aviso::Listo: return tr("Ya puedes pegar %1.").arg(q);
    case Archivos::Aviso::ListoAparte: return tr("Ha llegado %1, pero mientras tanto se ha copiado otra cosa.").arg(q);
    case Archivos::Aviso::Cancelado: return tr("Se ha cancelado el envío de %1.").arg(q);
    case Archivos::Aviso::SinSitio: return a->alli() ? tr("No cabe %1 en el disco de %2.").arg(q, otro) : tr("No cabe %1 en el disco de este equipo.").arg(q);
    case Archivos::Aviso::NoEscribe: return a->alli() ? tr("%2 no ha podido guardar %1.").arg(q, otro) : tr("No se ha podido guardar %1.").arg(q);
    case Archivos::Aviso::NoLee: return tr("No se ha podido leer %1. Puede que haya cambiado: cópialo otra vez.").arg(q);
    case Archivos::Aviso::Cortado: return tr("Se ha cortado el envío de %1.").arg(q);
    case Archivos::Aviso::NoQuiere: return tr("%1 no comparte el portapapeles ahora mismo.").arg(otro);
    case Archivos::Aviso::Demasiados: return tr("Hay más de un millón de archivos en %1: no se puede enviar de una vez.").arg(q);
    }
    return {};
}

void Ventana::avisarArchivos()
{
    const auto *a = m_sesion->archivos();
    // Lo que ha llegado enseguida no merece interrumpir a nadie
    if (m_piezas.avisar && a->largo() && (a->aviso() == Archivos::Aviso::Listo || a->aviso() == Archivos::Aviso::ListoAparte)) m_piezas.avisar(a->aviso() == Archivos::Aviso::Listo ? tr("Listo para pegar") : tr("Han llegado los archivos"), queHaPasado());
}

void Ventana::conectados()
{
    const bool presto = m_sesion->papel() == Papel::Prestar, alla = m_sesion->alla(), camara = m_sesion->camaraEncendida(), micro = m_sesion->microAbierto();
    const int n = m_sesion->cuantos();
    const Modo modo = m_sesion->modo();
    const QString otro = entre(m_llamando);
    m_conQuien->setText(m_llamando);
    static_cast<Pildora *>(m_marcha)->poner(n ? tr("Conectado") : tr("Preparando…"), n ? &Colores::enRedTexto : &Colores::avisoTexto, n ? &Colores::enRedSuave : &Colores::avisoSuave);
    m_queModo.nombre->setText(nombreModo(modo));
    m_queModo.detalle->setText(presto ? tr("Prestas tus monitores") : tr("Usas sus monitores"));
    m_pantallas.nombre->setText(n ? monitores(n) : tr("Preparando los monitores…"));
    const int replicas = modo == Modo::Extender ? 0 : modo == Modo::Replicar ? n : qMin(1, n), extras = n - replicas;
    const QString r = replicas == 1 ? tr("1 réplica") : tr("%1 réplicas").arg(replicas), x = extras == 1 ? tr("1 extra") : tr("%1 extras").arg(extras);
    m_pantallas.detalle->setText(!n ? QString() : replicas && extras ? r + " + " + x : replicas ? r : x);
    // Qué se ve
    QString t = presto ? tr("Este equipo presta %1.").arg(monitores(n)) : tr("Este equipo usa %1 del otro.").arg(monitores(n));
    if (modo == Modo::Replicar) t = presto ? tr("Aquí se ve la pantalla del otro equipo, en %1.").arg(monitores(n)) : tr("La pantalla de este equipo se ve en %1 del otro.").arg(monitores(n));
    if (modo == Modo::Mixto) t = (presto ? tr("Aquí se ve la pantalla del otro equipo") : tr("La pantalla de este equipo se ve en el otro")) + (n > 1 ? tr(" y se amplía con %1 más.").arg(monitores(n - 1)) : QStringLiteral("."));
    m_reparto->setVisible(n);
    m_activos->reparto(m_sesion->papel(), modo, n);
    m_activos->setAccessibleName(t);
    m_resumen->setText(t);
    // Qué está encendido, y de quién es
    m_enUso->setVisible(camara || micro);
    m_usoCamara->setVisible(camara);
    m_usoMicro->setVisible(micro);
    m_textoCamara->setText(presto ? tr("Cámara encendida") : tr("Cámara del otro equipo encendida"));
    m_textoMicro->setText(presto ? tr("Micrófono abierto") : tr("Micrófono del otro equipo abierto"));
    m_cualCamara->setText(m_camara->currentText());
    m_cualCamara->setVisible(camara && presto && m_camara->count());
    // Quién maneja y cómo se cambia
    m_atajo->setVisible(n);
    m_teclas->setVisible(presto);
    m_comoCambiar->setVisible(presto);
    m_comoCambiar->setText(alla || Captura::avisaDosCtrl() ? tr("Pulsa a la vez Ctrl izquierdo y Ctrl derecho para cambiar de equipo.") : tr("Para volver, pulsa a la vez Ctrl izquierdo y Ctrl derecho."));
    m_mando->setText(presto ? alla ? tr("Tu teclado y tu ratón están manejando %1.").arg(otro) : tr("Tu teclado y tu ratón están manejando este equipo.")
        : alla ? tr("El teclado y el ratón de %1 están manejando este equipo.").arg(otro) : tr("El teclado y el ratón de %1 están ahora en su equipo.").arg(otro));
    if (!presto && m_sesion->propio()) m_mando->setText(tr("Mandas tú: el otro equipo no puede mover nada."));
    // Qué se deja manejar
    m_control->setVisible(n);
    m_queControl->setText(presto ? tr("Qué se manda a %1").arg(otro) : tr("Qué puede manejar aquí %1").arg(otro));
    m_raton->setChecked(m_sesion->raton());
    m_teclado->setChecked(m_sesion->teclado());
    const bool copias = m_sesion->archivos();
    m_copias->setVisible(copias);
    m_copias->setChecked(m_sesion->copias());
    m_notaCopias->setVisible(copias && !(m_sesion->copias() && m_sesion->copiasAlli()));
    m_notaCopias->setText(!m_sesion->copias() ? tr("Nada de lo que copies ahora se enviará, ni siquiera cuando vuelvas a ponerlo.") : tr("Ahora mismo %1 no comparte el portapapeles.").arg(otro));
    const bool nr = presto && !m_sesion->ratonAlli(), nt = presto && !m_sesion->tecladoAlli();
    m_notaControl->setText(nr && nt ? tr("Ahora mismo %1 no deja que uses tu ratón ni tu teclado allí.").arg(otro) : nr ? tr("Ahora mismo %1 no deja que uses tu ratón allí.").arg(otro) : nt ? tr("Ahora mismo %1 no deja que uses tu teclado allí.").arg(otro)
        : presto ? tr("Los monitores se siguen prestando aunque los quites.")
        : m_sesion->cuidaPropio() ? tr("Tu ratón y tu teclado tienen prioridad: si los usas, el otro equipo no puede mover nada hasta que pasen 3 segundos.") : tr("Los monitores se siguen usando aunque los quites."));
    const bool llego = m_hojas->currentIndex() != Conectado;
    m_hojas->setCurrentIndex(Conectado);
    if (llego) { m_hoja[Conectado]->subir(); m_cortar->setFocus(); }
    m_pasar->setText(paraBoton(tr("Pasar a «%1»").arg(m_llamando)));
    m_pasar->setVisible(n && presto && !alla);
}

void Ventana::cerrada(Enlace::Fin f)
{
    const bool habia = bool(m_sesion), llame = habia && m_ultimo.size() && m_red->ultimaSaliente();
    if (habia && f != Enlace::Fin::Usuario) m_quitado = {m_sesion->con(), m_sesion->raton(), m_sesion->teclado(), m_sesion->copias()};
    else if (habia) m_quitado = {};
    m_sesion.reset();
    const auto *q = m_paraSesion ? m_yo->equipo(m_ultimo) : nullptr;
    if (f == Enlace::Fin::Cortado && llame) m_corte.start();
    // Mientras el otro no se entera del corte, contesta que está ocupado
    if (m_corte.isValid() && m_corte.elapsed() < Insiste && (f == Enlace::Fin::Cortado || f == Enlace::Fin::Ocupado || f == Enlace::Fin::Caducado)) {
        mostrar(Cara::Corte, tr("Se ha perdido la conexión"), tr("Volviendo a conectar con «%1»…").arg(m_llamando), {}, tr("Volver al inicio"), q ? q->sistema : QString());
        m_barra->setValue(int(m_corte.elapsed()));
        m_avance.start();
        m_otraVez.start();
        return;
    }
    const bool volvia = m_corte.isValid();
    m_corte.invalidate();
    const auto aviso = std::exchange(m_fallo, {});
    const auto texto = aviso.isEmpty() ? porque(f, m_llamando) : aviso;
    if (texto.isEmpty()) { inicio(); return; }
    // Volver a llamar solo tiene sentido si llamó este equipo y el motivo puede cambiar
    const bool sesion = m_red->ultimaSaliente() && m_paraSesion;
    const bool otra = sesion && q && f != Enlace::Fin::NoEmparejado && f != Enlace::Fin::OtroEquipo && f != Enlace::Fin::Version && (f != Enlace::Fin::NoPuede || !aviso.isEmpty());
    mostrar(Cara::Fallo, habia || volvia ? tr("Se ha cerrado la conexión") : m_red->ultimaSaliente() ? sesion ? tr("No se ha podido conectar") : tr("No se han podido emparejar") : tr("La conexión no ha seguido adelante"),
        texto, otra ? tr("Reintentar") : QString(), tr("Volver al inicio"), sesion && q ? q->sistema : QString());
    if (otra) m_alSi = [this] { llamar(m_ultimo, m_ultimoPapel, m_ultimoModo); };
}

QString Ventana::porque(Enlace::Fin f, const QString &nombre)
{
    const QString n = nombre.isEmpty() ? tr("el otro equipo") : entre(nombre);
    switch (f) {
    case Enlace::Fin::Usuario: return {};
    case Enlace::Fin::Rechazado: return tr("No se ha aceptado la conexión en %1.").arg(n);
    case Enlace::Fin::Ocupado: return tr("%1 ya está conectado con otro equipo.").arg(n);
    case Enlace::Fin::NoEmparejado: return tr("%1 ya no recuerda este equipo. Olvídalo aquí y emparéjalos otra vez.").arg(n);
    case Enlace::Fin::OtroEquipo: return tr("En la dirección de %1 ha contestado un equipo distinto. No se ha conectado.").arg(n);
    case Enlace::Fin::YoMismo: return tr("Esa es la dirección de este mismo equipo.");
    case Enlace::Fin::Version: return tr("Las versiones de Pontella no coinciden. Actualiza los dos equipos.");
    case Enlace::Fin::Caducado: return tr("%1 no ha contestado a tiempo.").arg(n);
    case Enlace::Fin::Cortado: return tr("No hay conexión con %1. Comprueba que Pontella está abierto y que el cortafuegos lo permite.").arg(n);
    case Enlace::Fin::NoPuede: return tr("%1 todavía no puede hacer esa parte en su sistema.").arg(n);
    case Enlace::Fin::Protocolo: return tr("La conexión con %1 ha fallado: se ha recibido algo que no se esperaba.").arg(n);
    }
    return {};
}
