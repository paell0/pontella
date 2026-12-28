#ifdef PONTELLA_KDE
#include "wayland-fake-input-client-protocol.h"
#include <cstring>
#include <wayland-client.h>
#endif
#include "pantalla.h"
#include "aviso.h"
#include "idioma.h"
#include "ventana.h"
#include "mesa.h"
#include "sitios.h"
#include <QtGlobal>
#ifdef Q_OS_LINUX
#include "video_linux.h"
#endif
#include <QApplication>
#include <cmath>
#include <QClipboard>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QCheckBox>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <QMimeData>
#include <QComboBox>
#include <QLineEdit>
#include <QProgressBar>
#include <QScopeGuard>
#include <QScrollArea>
#include <QUrl>
#include <QTcpServer>
#include <QNetworkReply>
#include "actualizador.h"
#include "firma.h"
#include <openssl/evp.h>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "teclas_win.h"
#include "video_win.h"
#include "aparatos.h"
#include "camara_win.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif
extern "C" {
#include <libavutil/frame.h>
}

// Dos equipos en la misma máquina, cada uno con su carpeta y solo por 127.0.0.1
struct Lado {
    QTemporaryDir carpeta;
    Identidad yo{carpeta.path()};
    Red red{&yo};
    QString codigo;
    bool peticion = false, abierta = false, emparejado = false;
    QList<Enlace::Fin> fines;
    Lado()
    {
        QString e;
        if (!yo.preparar(&e) || !red.escuchar(0, true)) qFatal("%s", qPrintable(e));
        QObject::connect(&red, &Red::codigo, [this](const QString &n) { codigo = n; });
        QObject::connect(&red, &Red::peticion, [this] { peticion = true; });
        QObject::connect(&red, &Red::abierta, [this] { abierta = true; });
        QObject::connect(&red, &Red::emparejado, [this] { emparejado = true; });
        QObject::connect(&red, &Red::cerrada, [this](Enlace::Fin f) { fines << f; });
    }
};

// «0.0.2», «prueba» y una suma de unos
static const char *const FirmaBuena = "834e4c4055050547aa4bd240116329f69938c10d0a657099d7b6c1e29dbde584aec874a2393b6c0072b1566489ce12faec0eafa7f76545028caf1e9882704509";

struct ManoFalsa : ManoPropia {};

// Un portapapeles para cada lado, aunque sean el mismo programa
struct CopiasFalsas : SistemaCopias {
    std::unique_ptr<QMimeData> hay;
    void poner(std::unique_ptr<QMimeData> m) override { hay = std::move(m); Q_EMIT cambia(); }
    void leer(std::function<void(const QMimeData *)> listo) override { listo(hay.get()); }
    void texto(const QString &t) { auto m = std::make_unique<QMimeData>(); m->setText(t); poner(std::move(m)); }
    void archivos(const QStringList &l) { QList<QUrl> u; for (const auto &r : l) u << QUrl::fromLocalFile(r); auto m = std::make_unique<QMimeData>(); m->setUrls(u); poner(std::move(m)); }
    QStringList rutas() const { QStringList l; if (hay) for (const auto &u : hay->urls()) l << u.toLocalFile(); return l; }
};
struct CapturaCopias : CapturaNula { SistemaCopias *c; explicit CapturaCopias(SistemaCopias *q) : c(q) {} SistemaCopias *copias() override { return c; } };
static bool escribir(const QString &ruta, const QByteArray &d) { QDir().mkpath(QFileInfo(ruta).path()); QFile f(ruta); return f.open(QIODevice::WriteOnly) && f.write(d) == d.size(); }
static QByteArray leerlo(const QString &ruta) { QFile f(ruta); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("no está"); }
// QTRY duerme entre vuelta y vuelta; esto, no: para medir como en la aplicación
template<class F> static bool hasta(F f, int ms)
{
    QEventLoop l;
    QTimer t;
    QElapsedTimer q;
    q.start();
    QObject::connect(&t, &QTimer::timeout, [&] { if (f() || q.elapsed() > ms) l.quit(); });
    t.start(30);
    l.exec();
    return f();
}
static int dentro(const QString &carpeta) { return int(QDir(carpeta).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size()); }

// Sistema de mentira: apunta lo que le piden
struct DestinoFalso : Destino {
    QStringList *hecho;
    const bool seguido; // la misma imagen cien veces por segundo
    SistemaCopias *suyas = nullptr;
    SistemaCopias *copias() override { return suyas; }
    explicit DestinoFalso(QStringList *h, bool s = false) : hecho(h), seguido(s) {}
    bool permiso() override { return true; }
    bool abrir(const QList<Monitor> &l, QString *e) override { *hecho << QString("abrir %1").arg(l.size()); for (const auto &m : l) *hecho << QString("%1 %2x%3 en %4").arg(m.nombre.isEmpty() ? "crear" : m.nombre).arg(m.w).arg(m.h).arg(m.x); *e = "no quiero"; return l[0].w != 666; }
    void cerrar() override { *hecho << "cerrar"; }
    void ver(int n) override
    {
        *hecho << QString("ver %1").arg(n);
        QFile f(QFINDTESTDATA("color.h264"));
        // Solo la primera imagen: hasta el segundo trozo que empieza una
        if (f.open(QIODevice::ReadOnly)) {
            const auto d = f.readAll();
            const auto una = d.left(d.indexOf(QByteArray("\0\0\1\x41", 4)));
            Q_EMIT paquete(n, true, una);
            if (seguido) { auto *t = new QTimer(this); connect(t, &QTimer::timeout, this, [this, n, una] { Q_EMIT paquete(n, true, una); }); t->start(10); }
        }
    }
    void parar(int n) override { *hecho << QString("parar %1").arg(n); }
    void pausar(int n, bool si) override { *hecho << QString("pausar %1 %2").arg(n).arg(si); }
    void mover(int x, int y) override { *hecho << QString("mover %1 %2").arg(x).arg(y); }
    void boton(quint16 c, bool si) override { *hecho << QString("boton %1 %2").arg(c).arg(si); }
    void rueda(int v, int h) override { *hecho << QString("rueda %1 %2").arg(v).arg(h); }
    void tecla(quint16 c, bool si) override { *hecho << QString("tecla %1 %2").arg(c).arg(si); }
    void mando(bool a) override { *hecho << QString("mando %1").arg(a); }
};

struct AltavocesFalsos : Altavoces { QByteArray *sale; explicit AltavocesFalsos(QByteArray *s) : sale(s) {} void poner(const QByteArray &d) override { *sale += d; } };
struct MicrofonoFalso : Microfono { bool abierto = false; void abrir(bool si) override { abierto = si; if (si) Q_EMIT trozo("hola"); } };
struct CamaraFalsa : Camara {
    bool on = false;
    QJsonObject puesto;
    void encender(bool si) override { on = si; if (si) { Q_EMIT informe({{"nueva", true}}); Q_EMIT imagen(true, "foto"); } }
    void ajustar(const QJsonObject &o) override { puesto = o; }
    void pedirCompleta() override {}
};
struct SonidoFalso : SonidoVirtual { bool uso = false; QByteArray oye; bool abrir(const QString &) override { return true; } void voz(const QByteArray &d) override { oye += d; } bool microEnUso() const override { return uso; } };
struct CamaraVFalsa : CamaraVirtual { bool uso = false; QByteArray vista; QJsonObject sabe; bool abrir() override { return true; } void imagen(const QByteArray &d) override { vista += d; } void informe(const QJsonObject &o) override { sabe = o; } bool enUso() const override { return uso; } };

// Aparatos simulados que se notan al otro lado: tono en el micrófono y una imagen clara en la cámara
struct AltavozMedidor : Altavoces { double suma = 0, cuenta = 0; void poner(const QByteArray &d) override { const auto *m = reinterpret_cast<const qint16 *>(d.constData()); for (int i = 0; i < d.size() / 2; ++i) if (m[i]) { suma += double(m[i]) * m[i]; ++cuenta; } } };
struct MicrofonoTono : Microfono {
    QTimer t;
    int n = 0;
    MicrofonoTono() { t.setTimerType(Qt::PreciseTimer); connect(&t, &QTimer::timeout, this, [this] { QByteArray p(1920, 0); for (int i = 0; i < 960; ++i) reinterpret_cast<qint16 *>(p.data())[i] = qint16(4000 * std::sin(6.283185307 * 500 * (n++) / 48000.)); Q_EMIT trozo(p); }); }
    void abrir(bool si) override { if (si) t.start(20); else t.stop(); }
};
struct CamaraPatron : Camara {
    QTimer t;
    Compresor x{1280, 720, 30, 4000000};
    int n = 0;
    CamaraPatron() { connect(&t, &QTimer::timeout, this, [this] { std::vector<uint8_t> y(1280 * 720, uint8_t(150 + n % 20)), uv(1280 * 360, 128); for (const auto &k : x.entra(y.data(), 1280, uv.data(), 1280, n++ == 0)) Q_EMIT imagen(k.completa, k.datos); }); }
    void encender(bool si) override { n = 0; if (si) { Q_EMIT informe({{"nueva", true}, {"capacidades", QJsonObject{{"brightness", QJsonObject{{"min", 0}, {"max", 9}, {"step", 1}}}}}}); t.start(33); } else t.stop(); }
    void ajustar(const QJsonObject &o) override { qInfo("ajuste pedido: %s", QJsonDocument(o).toJson(QJsonDocument::Compact).constData()); }
    void pedirCompleta() override {}
};

static void casar(Lado &a, Lado &b)
{
    a.red.emparejar("127.0.0.1", b.red.puerto());
    QTRY_VERIFY(!a.codigo.isEmpty() && !b.codigo.isEmpty());
    QCOMPARE(a.codigo, b.codigo);
    a.red.enlace()->codigoIgual();
    b.red.enlace()->codigoIgual();
    QTRY_VERIFY(a.emparejado && b.emparejado);
}

class Pruebas : public QObject
{
    Q_OBJECT
    // Cliente que habla el protocolo a mano, para portarse mal
    struct Bruto {
        QTemporaryDir carpeta;
        Identidad yo{carpeta.path()};
        QSslSocket s;
        QByteArray resto;
        void entrar(quint16 puerto, bool certificado = true)
        {
            QString e;
            QVERIFY(yo.preparar(&e));
            auto c = Enlace::cifrado(yo);
            if (!certificado) { c.setLocalCertificateChain({}); c.setPrivateKey({}); }
            s.setSslConfiguration(c);
            QSignalSpy cifrada(&s, &QSslSocket::encrypted); // sin certificado, el servidor corta enseguida
            s.connectToHostEncrypted("127.0.0.1", puerto);
            QTRY_COMPARE(cifrada.size(), 1);
        }
        void mandar(char t, const QByteArray &d)
        {
            QByteArray c(5, t);
            qToLittleEndian(quint32(d.size()), c.data() + 1);
            s.write(c + d);
        }
        QByteArray todo() { resto += s.readAll(); return resto; }
    };
    static QByteArray hola(const char *quiere) { return QJsonDocument(QJsonObject{{"version", Enlace::Version}, {"nombre", "malo"}, {"sistema", "linux"}, {"puerto", 1}, {"quiere", quiere}, {"papel", "prestar"}}).toJson(); }

#ifdef Q_OS_WIN
    static void pulsarDos(bool ordenado)
    {
        INPUT i[4]{};
        for (auto &k : i) k.type = INPUT_KEYBOARD;
        i[0].ki = {VK_LCONTROL, 0x1D, 0, 0, 0};
        i[1].ki = {VK_RCONTROL, 0x1D, KEYEVENTF_EXTENDEDKEY, 0, 0};
        if (!ordenado) std::swap(i[0], i[1]);
        i[2] = i[0]; i[2].ki.dwFlags |= KEYEVENTF_KEYUP;
        i[3] = i[1]; i[3].ki.dwFlags |= KEYEVENTF_KEYUP;
        SendInput(4, i, sizeof(INPUT));
    }
    static void entra(DWORD tipo, INPUT i) { i.type = tipo; SendInput(1, &i, sizeof(INPUT)); }
    // ¿Se dibuja algo? Hay flechas transparentes: se pinta sobre negro y sobre blanco
    static bool flecha()
    {
        CURSORINFO c{};
        c.cbSize = sizeof c;
        GetCursorInfo(&c);
        if (!(c.flags & CURSOR_SHOWING) || !c.hCursor) return false;
        HDC p = GetDC(nullptr), d = CreateCompatibleDC(p);
        HBITMAP b = CreateCompatibleBitmap(p, 64, 64);
        const auto antes = SelectObject(d, b);
        bool hay = false;
        for (const int que : {BLACKNESS, WHITENESS}) {
            PatBlt(d, 0, 0, 64, 64, DWORD(que));
            DrawIconEx(d, 0, 0, c.hCursor, 0, 0, 0, nullptr, DI_NORMAL);
            const COLORREF fondo = que == int(BLACKNESS) ? 0 : 0xffffff;
            for (int i = 0; i < 64 * 64 && !hay; ++i) hay = GetPixel(d, i % 64, i / 64) != fondo;
        }
        SelectObject(d, antes);
        DeleteObject(b);
        DeleteDC(d);
        ReleaseDC(nullptr, p);
        return hay;
    }
    static QRgb punto(int x, int y) { HDC d = GetDC(nullptr); const COLORREF c = GetPixel(d, x, y); ReleaseDC(nullptr, d); return qRgb(GetRValue(c), GetGValue(c), GetBValue(c)); }
    static bool rojo(QRgb c) { return qAbs(qRed(c) - 0xc0) < 8 && qAbs(qGreen(c) - 0x40) < 8 && qAbs(qBlue(c) - 0x20) < 8; }
    // Con las ventanas a la vista y los ganchos de verdad. Lo que se teclea es inventado y solo cuando ya va al otro equipo.
    void probarVisible(Sesion &s, int segundos)
    {
        const HWND delante = GetForegroundWindow();
        POINT raton;
        GetCursorPos(&raton);
        const auto dejar = qScopeGuard([&] { s.cambiar(false); QTest::qWait(150); SetForegroundWindow(delante); SetCursorPos(raton.x, raton.y); });
        QTRY_VERIFY_WITH_TIMEOUT(s.alla(), 15000);
        const auto l = Captura::monitores().first(s.cuantos());
        for (int i = 0; i < l.size(); ++i) QTRY_VERIFY2_WITH_TIMEOUT(rojo(punto(l[i].x + l[i].w / 4, l[i].y + l[i].h / 4)), qPrintable(QString("monitor %1: #%2").arg(i + 1).arg(punto(l[i].x + l[i].w / 4, l[i].y + l[i].h / 4) & 0xffffff, 6, 16)), 12000);
        qInfo("los %lld monitores enseñan el otro equipo", (long long)l.size());
        QTRY_VERIFY2(!flecha(), "la flecha de Windows se queda encima");
        qInfo("la flecha de Windows no se ve");
        for (auto *v : s.pantallas()) v->medida();
        for (int i = 0; i < segundos * 100; ++i) { INPUT m{}; m.mi.dx = i % 100 < 50 ? 6 : -6; m.mi.dwFlags = MOUSEEVENTF_MOVE; entra(INPUT_MOUSE, m); QTest::qWait(10); }
        for (auto *v : s.pantallas()) { const auto m = v->medida(); qInfo("%s: %d img/s, %.1f ms", qPrintable(v->title()), m.imagenes / qMax(1, segundos), m.ms); }
        QVERIFY(s.alla());
        for (const DWORD f : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) { INPUT m{}; m.mi.dwFlags = f; entra(INPUT_MOUSE, m); }
        QTest::qWait(400);
        QVERIFY(s.alla());
        for (const DWORD f : {DWORD(0), DWORD(KEYEVENTF_KEYUP)}) { INPUT k{}; k.ki = {'A', 0x1E, f, 0, 0}; entra(INPUT_KEYBOARD, k); }
        { INPUT m{}; m.mi.dwFlags = MOUSEEVENTF_WHEEL; m.mi.mouseData = DWORD(-120); entra(INPUT_MOUSE, m); }
        QTest::qWait(300);
        for (int vez = 0; vez < 3; ++vez) {
            pulsarDos(vez % 2);
            QTRY_VERIFY(!s.alla());
            QTest::qWait(250);
            for (auto *v : s.pantallas()) QVERIFY(!v->isVisible());
            QVERIFY2(flecha(), "no vuelve la flecha de Windows");
            pulsarDos(!(vez % 2));
            QTRY_VERIFY(s.alla());
            for (const auto &m : l) QTRY_VERIFY(rojo(punto(m.x + m.w / 4, m.y + m.h / 4)));
            QTRY_VERIFY2(!flecha(), "la flecha se queda encima al volver");
        }
        qInfo("los dos Ctrl cambian de equipo, seis veces seguidas");
        for (const int c : {VK_LCONTROL, VK_RCONTROL, int('A'), VK_LBUTTON}) QVERIFY2(!(GetAsyncKeyState(c) & 0x8000), "ha quedado algo pulsado");
    }
#else
    // En Wayland nadie puede teclear por otro: PONTELLA_TECLEA es una tubería a un teclado y un ratón simulados (pruebas/teclea.py)
    // PONTELLA_TECLEA=kwin: en un KWin de prueba, por fake_input
    static void teclear(int tipo, int codigo, int valor)
    {
#ifdef PONTELLA_KDE
        if (qEnvironmentVariable("PONTELLA_TECLEA") == "kwin") {
            static org_kde_kwin_fake_input *mano = nullptr;
            static auto *d = wl_display_connect(nullptr); // aparte de la de Qt, como si fuera otro programa
            if (!mano) {
                static const wl_registry_listener rl = {[](void *, wl_registry *r, uint32_t id, const char *i, uint32_t) { if (!std::strcmp(i, org_kde_kwin_fake_input_interface.name)) mano = static_cast<org_kde_kwin_fake_input *>(wl_registry_bind(r, id, &org_kde_kwin_fake_input_interface, 4)); }, [](void *, wl_registry *, uint32_t) {}};
                wl_registry_add_listener(wl_display_get_registry(d), &rl, nullptr);
                wl_display_roundtrip(d);
                if (!mano) return;
                org_kde_kwin_fake_input_authenticate(mano, "Pontella", "pruebas");
            }
            if (tipo == 1 && codigo < 256) org_kde_kwin_fake_input_keyboard_key(mano, uint32_t(codigo), uint32_t(valor));
            else if (tipo == 1) org_kde_kwin_fake_input_button(mano, uint32_t(codigo), uint32_t(valor));
            else if (codigo == 0) org_kde_kwin_fake_input_pointer_motion(mano, wl_fixed_from_int(valor), 0);
            else org_kde_kwin_fake_input_axis(mano, 0, wl_fixed_from_int(-valor * 10));
            wl_display_flush(d);
            return;
        }
#endif
        static QFile f(qEnvironmentVariable("PONTELLA_TECLEA")); if (!f.isOpen() && !f.open(QIODevice::WriteOnly | QIODevice::Unbuffered)) return; f.write(QByteArray::number(tipo) + ' ' + QByteArray::number(codigo) + ' ' + QByteArray::number(valor) + '\n');
    }
    static void pulsarDos(bool alReves) { const int a = alReves ? 97 : 29, b = alReves ? 29 : 97; for (const auto &[c, v] : {std::pair(a, 1), {b, 1}, {b, 0}, {a, 0}}) { teclear(1, c, v); QTest::qWait(30); } }
    void probarVisible(Sesion &s, int segundos)
    {
        QVERIFY2(qEnvironmentVariableIsSet("PONTELLA_TECLEA"), "falta PONTELLA_TECLEA");
        for (const auto &m : Captura::monitores()) qInfo("monitor %s: %dx%d en %d,%d", qPrintable(m.nombre), m.w, m.h, m.x, m.y);
        const auto dejar = qScopeGuard([&] { s.cambiar(false); QTest::qWait(150); });
        QTRY_VERIFY_WITH_TIMEOUT(s.alla(), 15000);
        for (auto *v : s.pantallas()) {
            QTRY_VERIFY_WITH_TIMEOUT(v->isExposed() && v->medida().tam.isValid(), 12000);
            QCOMPARE(v->visibility(), QWindow::FullScreen);
        }
        QTest::qWait(4500); // la pregunta de GNOME: más de lo que se espera sin ella
        if (!QGuiApplication::focusWindow()) { qInfo("el escritorio pregunta; se le dice que sí"); for (const int v : {1, 0}) { teclear(1, 28, v); QTest::qWait(30); } }
        QTRY_VERIFY(QGuiApplication::focusWindow());
        QTest::qWait(1000);
        const auto ms = Captura::monitores();
        for (int i = 0; i < s.pantallas().size(); ++i) { // replicando pueden sobrar monitores
            const auto *v = s.pantallas()[i];
            const auto t = QSizeF(v->size()) * v->devicePixelRatio();
            qInfo("%s en %s: %.0fx%.0f píxeles", qPrintable(v->title()), qPrintable(v->screen()->name()), t.width(), t.height());
            QCOMPARE(v->screen()->name(), ms[i].nombre);
            QVERIFY(qAbs(t.width() - ms[i].w) <= 2 && qAbs(t.height() - ms[i].h) <= 2);
        }
        for (auto *v : s.pantallas()) v->medida();
        for (int i = 0; i < segundos * 100; ++i) { teclear(2, 0, i % 100 < 50 ? 6 : -6); QTest::qWait(10); }
        for (auto *v : s.pantallas()) { const auto m = v->medida(); qInfo("%s: %d img/s, %.1f ms, %dx%d x%.2f", qPrintable(v->title()), m.imagenes / qMax(1, segundos), m.ms, v->width(), v->height(), v->devicePixelRatio()); }
        QVERIFY(s.alla());
        for (const int v : {1, 0}) { teclear(1, 272, v); QTest::qWait(30); }
        QTest::qWait(400);
        for (const int v : {1, 0}) { teclear(1, 30, v); QTest::qWait(30); }
        teclear(2, 8, -1);
        QTest::qWait(400);
        for (const int v : {1, 0}) { teclear(1, 125, v); QTest::qWait(30); } // la tecla Windows, que el escritorio se quedaría
        QTest::qWait(500);
        QVERIFY2(s.alla(), "la tecla Windows ha sacado del otro equipo");
        for (int vez = 0; vez < 3; ++vez) {
            pulsarDos(vez % 2);
            QTRY_VERIFY(!s.alla());
            QTest::qWait(700);
            QVERIFY2(!s.alla(), "vuelve solo");
            for (auto *v : s.pantallas()) QVERIFY(!v->isVisible());
            // fake_input no pasa por el núcleo, que es donde escucha pontella-dosctrl: se vuelve como con el botón de la ventana
            if (qEnvironmentVariable("PONTELLA_TECLEA") == "kwin") s.cambiar(true); else pulsarDos(!(vez % 2));
            QTRY_VERIFY2(s.alla(), "pontella-dosctrl no avisa");
            for (auto *v : s.pantallas()) QTRY_VERIFY(v->isExposed());
            QTRY_VERIFY(QGuiApplication::focusWindow());
            QTest::qWait(700);
            QVERIFY2(s.alla(), "vuelve solo");
        }
        qInfo("los dos Ctrl cambian de equipo, seis veces seguidas");
    }
#endif

private Q_SLOTS:
    void initTestCase()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_VISIBLE")) return;
        qunsetenv("QT_QTESTLIB_RUNNING"); // con ella, Qt pone un fondo suyo en la ventana mientras pinta el otro hilo, y Mesa se queda sin búferes
        QGuiApplication::setDesktopFileName("io.github.paell0.Pontella"); // GNOME recuerda la respuesta por programa
    }
    void identidadSeConserva()
    {
        QTemporaryDir d;
        QString e;
        Identidad a(d.path()), b(d.path());
        QVERIFY(a.preparar(&e) && b.preparar(&e));
        QCOMPARE(a.huella().size(), 32);
        QCOMPARE(a.huella(), b.huella());
#ifndef Q_OS_WIN
        QCOMPARE(int(QFile::permissions(d.path() + "/identidad.pem") & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther)), 0);
#endif
    }
    void identidadRotaNoSePisa()
    {
        QTemporaryDir d;
        QFile f(d.path() + "/identidad.pem");
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write("roto") == 4);
        f.close();
        QString e;
        QVERIFY(!Identidad(d.path()).preparar(&e));
        QVERIFY(!e.isEmpty());
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), QByteArray("roto"));
    }
    void nombresAjenos()
    {
        QCOMPARE(Identidad::limpio(QString::fromUtf8(" a\n\u202Eb\x01 ")), QString("ab"));
        QCOMPARE(Identidad::limpio(QString(500, 'x')).size(), 40);
    }
    void emparejaYConecta()
    {
        Lado a, b;
        casar(a, b);
        QCOMPARE(a.yo.equipos().size(), 1);
        QCOMPARE(b.yo.equipos()[0].huella, a.yo.huella());
        QCOMPARE(b.yo.equipos()[0].puerto, a.red.puerto());
        // Quien fue llamado también puede llamar
        QSignalSpy ms(&b.red, &Red::retardo);
        b.red.conectar(a.yo.huella(), Papel::Prestar);
        QTRY_VERIFY(a.peticion);
        QVERIFY(!a.abierta && !b.abierta);
        QCOMPARE(a.red.enlace()->papel(), Papel::Usar);
        a.red.enlace()->responder(true);
        QTRY_VERIFY(a.abierta && b.abierta);
        QTRY_VERIFY(ms.size() >= 1);
        b.red.terminar();
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::Usuario});
        QCOMPARE(b.fines, QList{Enlace::Fin::Usuario});
        QVERIFY(!a.red.enlace() && !b.red.enlace());
    }
    void unSoloSiNoBasta()
    {
        Lado a, b;
        a.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_VERIFY(!a.codigo.isEmpty() && !b.codigo.isEmpty());
        a.red.enlace()->codigoIgual();
        QTest::qWait(200);
        QVERIFY(!a.emparejado && !b.emparejado);
        b.red.terminar();
        QTRY_COMPARE(a.fines.size(), 1);
        QVERIFY(a.yo.equipos().isEmpty() && b.yo.equipos().isEmpty());
    }
    void rechazar()
    {
        Lado a, b;
        casar(a, b);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(b.peticion);
        b.red.enlace()->responder(false);
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::Rechazado});
        QVERIFY(!a.abierta && !b.abierta);
    }
    void automaticoSoloSiSeElige()
    {
        Lado a, b;
        casar(a, b);
        auto e = b.yo.equipos()[0];
        QVERIFY(!e.automatico[0] && !e.automatico[1]);
        e.automatico[int(Papel::Prestar)] = true; // que use mis monitores
        b.yo.guardar(e);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(a.abierta && b.abierta);
        QVERIFY(!b.peticion);
        QVERIFY(b.yo.automatico(a.yo.huella(), Papel::Prestar) && !b.yo.automatico(a.yo.huella(), Papel::Usar));
        a.red.terminar();
        QTRY_VERIFY(!b.red.enlace());
        // Controlar este equipo es otra cosa: eso se sigue preguntando
        b.abierta = false;
        a.red.conectar(b.yo.huella(), Papel::Prestar);
        QTRY_VERIFY(b.peticion);
        QVERIFY(!b.abierta);
        // Se guarda por separado, y el permiso para todo de las versiones anteriores no vale
        { Identidad otra(b.carpeta.path()); QString x; QVERIFY(otra.preparar(&x)); QVERIFY(otra.automatico(a.yo.huella(), Papel::Prestar) && !otra.automatico(a.yo.huella(), Papel::Usar)); }
        const QString lista = b.carpeta.path() + "/equipos.json";
        auto j = QJsonDocument::fromJson(leerlo(lista)).array();
        auto o = j[0].toObject();
        o["automatico"] = true;
        j[0] = o;
        QVERIFY(escribir(lista, QJsonDocument(j).toJson()));
        { Identidad otra(b.carpeta.path()); QString x; QVERIFY(otra.preparar(&x)); QCOMPARE(otra.equipos().size(), 1); QVERIFY(!otra.equipos()[0].automatico[0] && !otra.equipos()[0].automatico[1]); }
    }
    // Un desconocido de la red no puede estar molestando ni dejar fuera a los equipos de siempre
    void emparejarSinPermiso()
    {
        Lado a, b, c;
        casar(a, b);
        b.codigo.clear();
        c.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_VERIFY(!b.codigo.isEmpty() && !c.codigo.isEmpty());
        a.red.conectar(b.yo.huella(), Papel::Usar); // pasa delante
        QTRY_COMPARE(c.fines, QList{Enlace::Fin::Ocupado});
        QTRY_VERIFY(b.peticion);
        QCOMPARE(b.red.enlace()->otro().huella, a.yo.huella());
        a.red.terminar();
        QTRY_VERIFY(!b.red.enlace());
        b.codigo.clear();
        c.red.emparejar("127.0.0.1", b.red.puerto()); // y tiene que esperar para volver a intentarlo
        QTRY_COMPARE(c.fines.size(), 2);
        QCOMPARE(c.fines[1], Enlace::Fin::Ocupado);
        QVERIFY(b.codigo.isEmpty());
        const auto falta = b.red.m_sinEmparejar.remainingTime();
        QVERIFY(falta > 0 && falta <= 5000);
        b.red.m_sinEmparejar.setRemainingTime(0);
        c.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_VERIFY(!b.codigo.isEmpty());
        c.red.terminar();
        QTRY_VERIFY(!b.red.enlace());
        QVERIFY(b.red.m_sinEmparejar.remainingTime() > 5000); // cada vez más
        // Llamando desde aquí se puede siempre
        b.codigo.clear();
        b.red.emparejar("127.0.0.1", c.red.puerto());
        QTRY_VERIFY(!b.codigo.isEmpty());
    }
    void soloDeCerca()
    {
        for (const char *d : {"127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.0.7", "169.254.3.4", "100.64.0.1", "100.127.9.9", "::ffff:192.168.1.2"}) QVERIFY2(Red::cercana(QHostAddress(d)), d);
        for (const char *d : {"8.8.8.8", "172.32.0.1", "172.15.0.1", "192.169.0.1", "100.128.0.1", "100.63.0.1", "2001:db8::1", "0.0.0.0", ""}) QVERIFY2(!Red::cercana(QHostAddress(d)), d);
    }
    void olvidadoNoEntra()
    {
        Lado a, b;
        casar(a, b);
        b.yo.olvidar(a.yo.huella());
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::NoEmparejado});
        QVERIFY(!b.peticion);
    }
    void otroEnSuDireccion()
    {
        Lado a, b, c;
        casar(a, b);
        auto e = a.yo.equipos()[0];
        e.puerto = c.red.puerto();
        a.yo.guardar(e);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::OtroEquipo});
        QVERIFY(!c.peticion && !a.abierta);
    }
    void conmigoMismoNo()
    {
        Lado a;
        a.red.emparejar("127.0.0.1", a.red.puerto());
        QTRY_VERIFY(a.fines.contains(Enlace::Fin::YoMismo));
        QVERIFY(a.codigo.isEmpty());
    }
    void nadieContesta()
    {
        Lado a;
        a.red.emparejar("127.0.0.1", 1);
        QTRY_COMPARE_WITH_TIMEOUT(a.fines.size(), 1, 8000);
        QVERIFY(!a.red.enlace());
    }
    void ocupado()
    {
        Lado a, b, c;
        a.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_VERIFY(!b.codigo.isEmpty());
        c.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_COMPARE(c.fines, QList{Enlace::Fin::Ocupado});
        QVERIFY(b.red.enlace());
        QCOMPARE(b.red.enlace()->otro().huella, a.yo.huella());
    }
    void desconocidoNoAbreSesion()
    {
        Lado b;
        Bruto x;
        x.entrar(b.red.puerto());
        x.mandar('H', hola("sesion"));
        QTRY_VERIFY(x.todo().contains("no-emparejado"));
        QVERIFY(!b.peticion && !b.red.enlace());
    }
    void sinCertificadoNoSeHabla()
    {
        Lado b;
        Bruto x;
        x.entrar(b.red.puerto(), false);
        x.mandar('H', hola("emparejar"));
        QTRY_VERIFY(x.s.state() == QAbstractSocket::UnconnectedState);
        QVERIFY(b.codigo.isEmpty() && !b.red.enlace());
    }
    void numeroCambiadoSeCorta()
    {
        Lado b;
        Bruto x;
        x.entrar(b.red.puerto());
        x.mandar('H', hola("emparejar"));
        x.mandar('E', QByteArray(32, 'a'));
        x.mandar('N', QByteArray(32, 'b')); // no es el prometido
        QTRY_VERIFY(x.todo().contains("protocolo"));
        QVERIFY(b.codigo.isEmpty());
        QCOMPARE(b.fines, QList{Enlace::Fin::Protocolo});
    }
    void confirmarAntesDeTiempoSeCorta()
    {
        Lado b;
        Bruto x;
        x.entrar(b.red.puerto());
        x.mandar('H', hola("emparejar"));
        x.mandar('K', {});
        QTRY_VERIFY(x.todo().contains("protocolo"));
        QVERIFY(b.yo.equipos().isEmpty());
    }
    void mensajeEnormeSeCorta()
    {
        Lado b;
        Bruto x;
        x.entrar(b.red.puerto());
        x.s.write(QByteArray("H\xff\xff\xff\x7f", 5));
        QTRY_VERIFY(x.todo().contains("protocolo"));
    }
    void calladosNoBloquean()
    {
        Lado a, b;
        std::vector<std::unique_ptr<Bruto>> l;
        for (int i = 0; i < 5; ++i) { l.push_back(std::make_unique<Bruto>()); l.back()->entrar(b.red.puerto()); }
        a.red.emparejar("127.0.0.1", b.red.puerto());
        QTRY_VERIFY(!b.codigo.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(b.red.m_porSaludar == 0, 9000);
        QVERIFY(b.red.enlace());
    }
    void anuncios()
    {
        Lado a, b;
        const auto anuncio = [](const QString &id, const QString &n, int p) { return QJsonDocument(QJsonObject{{"pontella", 1}, {"id", id}, {"nombre", n}, {"sistema", "linux"}, {"puerto", p}}).toJson(); };
        const QHostAddress de("192.168.1.9");
        a.red.anotar("basura", de);
        a.red.anotar(anuncio(Red::idDe(a.yo.huella()), "yo", 5), de);
        a.red.anotar(anuncio("0123456789abcdef", "x", 70000), de);
        QVERIFY(a.red.vistos().isEmpty());
        a.red.anotar(anuncio(Red::idDe(b.yo.huella()), "b", 5), de);
        QVERIFY(a.red.visto(b.yo.huella()));
        QVERIFY(a.red.anotar(b.red.tarjeta(false), de));
        QVERIFY(!a.red.anotar(b.red.tarjeta(true), de)); // a una respuesta no se contesta
        a.red.anotar(anuncio(Red::idDe(b.yo.huella()), "b", 5), de);
        QCOMPARE(a.red.visto(b.yo.huella())->direccion, QString("192.168.1.9"));
        for (int i = 0; i < 300; ++i) a.red.anotar(anuncio(QString("%1").arg(i, 16, 16, QChar('0')), "z", 5), de);
        QCOMPARE(a.red.vistos().size(), 64);
    }
    void canalGrande()
    {
        Lado a, b;
        casar(a, b);
        auto e = b.yo.equipos()[0];
        e.automatico = {true, true};
        b.yo.guardar(e);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(a.abierta && b.abierta);
        QByteArray llega;
        char ultimo = 0;
        connect(&b.red, &Red::canal, this, [&](Canal *c) { connect(c, &Canal::mensaje, this, [&](char t, const QByteArray &d) { ultimo = t; if (t == 'p') llega = d; }); c->empezar(); });
        auto *c = a.red.abrirCanal("portapapeles", 0);
        QSignalSpy listo(c, &Canal::listo);
        c->empezar();
        QTRY_COMPARE(listo.size(), 1);
        QByteArray g(60 << 20, 0);
        for (qsizetype i = 0; i < g.size(); i += 997) g[i] = char(i);
        // Mientras sale, el resto del programa no puede pararse
        qint64 peor = 0;
        QElapsedTimer t;
        QTimer pulso;
        connect(&pulso, &QTimer::timeout, this, [&] { peor = qMax(peor, t.restart()); });
        c->enviar('p', g);
        c->enviar('z', "fin");
        t.start();
        pulso.start(1);
        QTRY_VERIFY_WITH_TIMEOUT(ultimo == 'z', 20000);
        QVERIFY(llega == g);
        qInfo("60 MB; la espera más larga, %lld ms", (long long)peor);
        QVERIFY(peor < 120);
    }
    void copias()
    {
        using P = Portapapeles;
        P::Copia c{true, {{"texto", "ñ\n2"}, {"html", "<b>ñ</b>"}}}, s;
        const auto d = P::juntar(c);
        QVERIFY(P::separar(d, &s));
        QVERIFY(s.secreto);
        QCOMPARE(s.partes.size(), 2);
        QCOMPARE(s.partes[1].datos, QByteArray("<b>ñ</b>"));
        for (qsizetype i = 0; i < d.size(); i += 7) { P::Copia x; P::separar(d.left(i), &x); }
        QByteArray malo = d;
        malo.replace("\"largo\":4", "\"largo\":-");
        P::Copia x;
        QVERIFY(!P::separar(malo, &x));
        QCOMPARE(Archivos::nombreValido("../a:b.txt"), QString(".._a_b.txt"));
        QCOMPARE(Archivos::nombreValido("nul.txt"), QString("_nul.txt"));
        for (const char *n : {"..", ".", "", "  ", "/"}) QCOMPARE(Archivos::nombreValido(n), QString("_"));
        const auto m = P::aMime(s, {"/a", "/b", "/c"});
        QCOMPARE(m->text(), QString::fromUtf8("ñ\n2"));
        QCOMPARE(m->urls().size(), 3);
        QVERIFY(m->formats().join(' ').contains(QRegularExpression("passwordManagerHint|ExcludeClipboard")));
    }
    // Con el portapapeles de la plataforma offscreen, que vive solo dentro de este programa
    void copiaYPega()
    {
        if (QGuiApplication::platformName() != "offscreen") QSKIP("usaría el portapapeles de verdad");
        Portapapeles p;
        QSignalSpy sale(&p, &Portapapeles::copiado);
        auto *cb = QGuiApplication::clipboard();
        cb->setText("uno");
        QTRY_COMPARE(sale.size(), 1);
        cb->setText("uno"); // lo mismo no se manda dos veces
        QTest::qWait(300);
        QCOMPARE(sale.size(), 1);
        p.reenviar(); // salvo que se haya vuelto a conectar
        QTRY_COMPARE(sale.size(), 2);
        sale.clear();
        sale << QVariantList{};
        p.recibir(Portapapeles::juntar({false, {{"texto", "dos"}}}));
        QTRY_COMPARE(cb->text(), QString("dos"));
        QTest::qWait(300);
        QCOMPARE(sale.size(), 1); // lo que llega no rebota
        QImage i(300, 200, QImage::Format_RGB32);
        i.fill(Qt::red);
        cb->setImage(i);
        QTRY_COMPARE(sale.size(), 2);
        Portapapeles::Copia c;
        QVERIFY(Portapapeles::separar(sale.last()[0].toByteArray(), &c));
        QCOMPARE(c.partes[0].tipo, QString("png"));
        QCOMPARE(QImage::fromData(c.partes[0].datos).pixelColor(5, 5), QColor(Qt::red));
    }
    // Lo que se copia, y lo que se deja fuera
    void archivosQueHay()
    {
        QTemporaryDir t;
        const QString d = t.path() + "/mía";
        for (const char *f : {"/a.txt", "/dentro/b.txt", "/dentro/más/.oculto"}) QVERIFY(escribir(d + f, "12345"));
        QDir().mkpath(d + "/vacía");
        QVERIFY(escribir(t.path() + "/fuera/no.txt", "secreto"));
        QVERIFY(escribir(t.path() + "/otra/mía", "x")); // se llaman igual
        int omitidos = 0;
#ifdef Q_OS_LINUX
        QVERIFY(QFile::link(t.path() + "/fuera", d + "/enlace") && QFile::link(d, d + "/dentro/vueltas"));
        omitidos = 2;
#endif
        std::atomic<bool> parar{false};
        const auto l = Archivos::recorrer({d, t.path() + "/otra/mía", t.path() + "/no existe"}, parar);
        QStringList r;
        for (const auto &e : l.l) r << e.ruta + (e.carpeta ? "/" : "");
        r.sort();
        QStringList esperado{"mía/", "mía/a.txt", "mía/dentro/", "mía/dentro/b.txt", "mía/dentro/más/", "mía/dentro/más/.oculto", "mía/vacía/", "2 mía"};
        esperado.sort();
        QCOMPARE(r, esperado);
        QCOMPARE(l.n, 2);
        QCOMPARE(l.bytes, 16);
        QCOMPARE(l.nombre, QString("mía"));
        QCOMPARE(l.omitidos, omitidos + 1);
    }
    // El otro equipo se porta mal: nada fuera de la carpeta, ni más de lo anunciado, ni restos
    void archivosMalos()
    {
        QTemporaryDir t;
        const QString base = t.path() + "/recibidos";
        Disco d(base);
        QSignalSpy bien(&d, &Disco::llegado), mal(&d, &Disco::noEscribe);
        const auto uno = [](const QJsonObject &o, const QByteArray &datos = {}) {
            const auto j = QJsonDocument(o).toJson(QJsonDocument::Compact);
            QByteArray n(4, 0);
            qToLittleEndian(quint32(j.size()), n.data());
            return n + j + datos;
        };
        const auto fichero = [&](const QString &ruta, const QByteArray &datos, qint64 largo = -1) { return uno({{"ruta", ruta}, {"largo", largo < 0 ? datos.size() : largo}}, datos); };
        const auto carpeta = [&](const QString &ruta) { return uno({{"ruta", ruta}, {"carpeta", true}}); };
        quint32 id = 0;
        const auto prueba = [&](const QByteArray &que, qint64 bytes, int trozo = 7) {
            bien.clear();
            mal.clear();
            d.recibir(++id, bytes);
            for (qsizetype i = 0; i < que.size(); i += trozo) d.entra(id, que.mid(i, trozo));
            d.acaba(id);
            return bien.size() == 1 && mal.isEmpty();
        };
        // Bien, a trozos que parten las fichas; los nombres raros se arreglan y los repetidos no se pisan
        QVERIFY(prueba(carpeta("..") + fichero("../a", "123") + fichero("../A", "45") + fichero("a:b", "6") + fichero("nul", ""), 6));
        const auto r = bien[0][1].toStringList();
        QCOMPARE(r.size(), 3);
        QCOMPARE(QFileInfo(r[0]).fileName(), QString("_"));
        QCOMPARE(leerlo(r[0] + "/a"), QByteArray("123"));
        QCOMPARE(dentro(r[0]), 2);
        QCOMPARE(QFileInfo(r[2]).fileName(), QString("_nul"));
        QCOMPARE(dentro(base), 1);
        QCOMPARE(dentro(t.path()), 1);
        for (const auto &[que, bytes] : QList<std::pair<QByteArray, qint64>>{
            {fichero("a/b", "1"), 1},                      // sin su carpeta
            {fichero("/etc/x", "1"), 1}, {fichero("C:/x", "1"), 1}, {fichero("../x", "1"), 1},
            {fichero("a", "12"), 1},                       // más de lo anunciado
            {fichero("a", "1") + fichero("b", "2"), 1},
            {fichero("a", "1"), 5},                        // menos
            {fichero("a", "12", 5), 5},                    // se queda a medias
            {fichero("a", "", -1).replace("\"largo\":0", "\"largo\":-"), 0},
            {carpeta("a") + carpeta("a"), 0},
            {uno({}), 0}, {QByteArray("\xff\xff\xff\xff"), 0}, {QByteArray(4, 0), 0}, {QByteArray("basura cualquiera"), 0}, {QByteArray(), 0}}) {
            QVERIFY2(!prueba(que, bytes) && mal.size() == 1, que.left(80).constData());
            QCOMPARE(dentro(base), 1); // no queda nada
        }
        // Sin sitio, se dice antes de empezar
        QVERIFY(!prueba({}, qint64(1) << 60) && mal[0][1].toBool());
        QCOMPARE(dentro(base), 1);
        QCOMPARE(dentro(t.path()), 1);
    }
    // Versiones nuevas: solo se anuncia y se instala lo que lleva la firma buena, para este sistema y más nuevo que este
    void versionNueva()
    {
        const auto hex = [](const QByteArray &d) { return QString::fromLatin1(d.toHex()); };
        QByteArray paquete(3 << 20, 'p');
        QTcpServer web;
        QVERIFY(web.listen(QHostAddress::LocalHost));
        QHash<QString, QByteArray> hay;
        QStringList pedido;
        bool lento = false;
        connect(&web, &QTcpServer::newConnection, this, [&] {
            auto *s = web.nextPendingConnection();
            connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            connect(s, &QTcpSocket::readyRead, this, [&, s] {
                const QString ruta = s->readAll().split(' ').value(1);
                pedido << ruta;
                const bool esta = hay.contains(ruta);
                const auto d = hay.value(ruta);
                s->write(QByteArray("HTTP/1.1 ") + (esta ? "200 OK" : "404 No") + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(d.size()) + "\r\n\r\n");
                if (lento) { s->write(d.left(1 << 20)); return; }
                s->write(d);
                s->disconnectFromHost();
            });
        });
        // La firma de verdad no se puede hacer aquí: una hecha fuera, con la clave de Pontella, para una versión que no existe
        QVERIFY(!pontella_firma_buena("0.0.2", "prueba", QByteArray(64, '1').constData(), QByteArray(128, '0').constData()));
        QVERIFY(pontella_firma_buena("0.0.2", "prueba", QByteArray(64, '1').constData(), FirmaBuena));
        QVERIFY(!pontella_firma_buena("0.0.3", "prueba", QByteArray(64, '1').constData(), FirmaBuena));
        QVERIFY(!pontella_firma_buena("0.0.2", "prueba2", QByteArray(64, '1').constData(), FirmaBuena));
        QVERIFY(!pontella_firma_buena("0.0.2", "prueba", QByteArray(64, '2').constData(), FirmaBuena));
        QVERIFY(!pontella_firma_buena("0.0.2", "prueba", QByteArray(64, '1').constData(), QByteArray(FirmaBuena).toUpper().constData()));
        for (const char *v : {"", "1", "1.2", "1.2.3.4", "1.2.3a", "01.2.3", "-1.2.3", "1.2.99999", " 1.2.3", "1.2.3\n"}) QVERIFY2(pontella_version(v) < 0, v);
        QVERIFY(pontella_version("0.10.0") > pontella_version("0.9.99") && pontella_version("1.0.0") > pontella_version("0.9999.9999"));

        QVERIFY(!Actualizador("").vale());
        const auto pon = [&](const QJsonObject &cambios = {}) {
            QJsonObject p{{"nombre", "p.bin"}, {"bytes", paquete.size()}, {"sha256", QString(64, '1')}, {"firma", FirmaBuena}}, o{{"version", "0.0.2"}};
            for (auto i = cambios.begin(); i != cambios.end(); ++i) if (i.key() == "version") o["version"] = i.value(); else p[i.key()] = i.value();
            o["paquetes"] = QJsonObject{{"prueba", p}};
            hay["/latest/download/actualizar.json"] = QJsonDocument(o).toJson();
        };
        const auto anuncia = [&](const QString &actual = "0.0.1", const QString &sistema = "prueba") {
            Actualizador a(sistema);
            a.m_base = QString("http://127.0.0.1:%1").arg(web.serverPort());
            a.m_actual = actual;
            pedido.clear();
            a.buscar(true);
            return QTest::qWaitFor([&] { return a.estado() == Actualizador::Estado::Hay; }, 250);
        };
        QVERIFY(!anuncia()); // no hay nada publicado
        pon();
        QVERIFY(anuncia());
        QVERIFY(!anuncia("0.0.2") && !anuncia("0.1.0")); // ni la misma ni una anterior
        QVERIFY(!anuncia("0.0.1", "arch"));              // no hay para este sistema
        for (const auto &c : QList<QJsonObject>{{{"version", "0.0.9"}}, {{"sha256", QString(64, '2')}}, {{"firma", QString(128, '0')}}, {{"firma", ""}}, {{"nombre", "../p.bin"}}, {{"nombre", ".p"}}, {{"nombre", "a/b"}}, {{"bytes", 0}}, {{"bytes", 1e12}}}) {
            pon(c);
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression("firma")); // en las que llega a mirarla
            const bool si = anuncia();
            if (c.contains("nombre") || c.contains("bytes")) qWarning("firma");
            QVERIFY2(!si, QJsonDocument(c).toJson().constData());
        }
        // Bajarla y comprobar que es la anunciada
        pon();
        Actualizador a("prueba");
        a.m_base = QString("http://127.0.0.1:%1").arg(web.serverPort());
        a.m_actual = "0.0.1";
        QStringList puesto;
        a.m_instala = [&](const QString &r) { puesto << r; };
        a.buscar(true);
        QTRY_COMPARE(a.estado(), Actualizador::Estado::Hay);
        a.poner();
        QTRY_COMPARE(a.fallo(), Actualizador::Fallo::Red); // no está
        QCOMPARE(a.estado(), Actualizador::Estado::Hay);
        QVERIFY(pedido.contains("/download/v0.0.2/p.bin"));
        hay["/download/v0.0.2/p.bin"] = paquete;
        a.poner();
        QTRY_COMPARE(a.fallo(), Actualizador::Fallo::Firma); // no es el que se firmó
        QVERIFY(puesto.isEmpty() && !QFile::exists(a.m_f.fileName()));
        a.m_sha = hex(QCryptographicHash::hash(paquete, QCryptographicHash::Sha256));
        hay["/download/v0.0.2/p.bin"] = paquete + "x"; // más de lo anunciado
        a.poner();
        QTRY_VERIFY(a.estado() == Actualizador::Estado::Hay);
        QVERIFY(a.fallo() != Actualizador::Fallo::Ninguno && puesto.isEmpty());
        hay["/download/v0.0.2/p.bin"] = paquete;
        lento = true;
        a.poner();
        QTRY_VERIFY(a.hecho() > 0);
        a.parar();
        QCOMPARE(a.estado(), Actualizador::Estado::Hay);
        QVERIFY(!QFile::exists(a.m_f.fileName()));
        lento = false;
        a.poner();
        QTRY_COMPARE(puesto.size(), 1);
        QCOMPARE(a.estado(), Actualizador::Estado::Poniendo);
        QCOMPARE(leerlo(puesto[0]), paquete);
        a.fallar(Actualizador::Fallo::Instalar);
        a.buscar(false);
        QCOMPARE(a.estado(), Actualizador::Estado::Nada);
    }
    // PONTELLA_WEB=https://…: que se llegue a internet comprobando el certificado de la página
    void internet()
    {
        if (qEnvironmentVariableIsEmpty("PONTELLA_WEB")) QSKIP("sin PONTELLA_WEB");
        Actualizador a("prueba");
        for (const auto &[base, bien] : {std::pair{qEnvironmentVariable("PONTELLA_WEB"), true}, {QString("https://self-signed.badssl.com"), false}, {QString("https://expired.badssl.com"), false}}) {
            a.m_base = base;
            auto *q = a.pedir("/");
            QSignalSpy fin(q, &QNetworkReply::finished);
            QVERIFY(fin.wait(20000));
            qInfo("%s: %s", qPrintable(base), qPrintable(q->errorString()));
            QCOMPARE(q->error() == QNetworkReply::NoError, bien);
            q->deleteLater();
        }
    }
    // Quien manda sin esperar a que se escriba no puede llenar la memoria
    void archivosSinFreno()
    {
        QTemporaryDir t;
        Archivos y(t.path() + "/r");
        const auto n = Archivos::numero(7);
        y.mensaje('o', n + R"({"n":1,"nombre":"a","bytes":99999999})");
        QVERIFY(y.llega().hay);
        y.mensaje('b', n + QByteArray(1000, 'x'));
        QVERIFY(y.llega().hay);
        y.m_disco->cola = Archivos::MaxCola;
        y.mensaje('b', n + QByteArray(1000, 'x'));
        QVERIFY(!y.llega().hay);
        QCOMPARE(y.aviso(), Archivos::Aviso::NoEscribe);
    }
    // De un equipo a otro, por la red
    void archivosVan()
    {
        Lado a, b;
        casar(a, b);
        auto e = b.yo.equipos()[0];
        e.automatico = {true, true};
        b.yo.guardar(e);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(a.abierta && b.abierta);
        QTemporaryDir t;
        const QString ra = t.path() + "/ra", rb = t.path() + "/rb";
        Archivos x(ra), y(rb);
        int copiado = 0;
        y.vez = [&] { return copiado; };
        connect(&b.red, &Red::canal, this, [&](Canal *c) { y.canal(c, true); connect(c, &Canal::cerrado, this, [&, c] { y.canal(nullptr); c->deleteLater(); }); c->empezar(); });
        Canal *c = nullptr;
        const auto abrir = [&] { c = a.red.abrirCanal("archivos", 0); x.canal(c); connect(c, &Canal::cerrado, this, [&, q = c] { x.canal(nullptr); q->deleteLater(); }); c->empezar(); };
        QSignalSpy listos(&y, &Archivos::listos);
        using Av = Archivos::Aviso;
        // Una carpeta pequeña, copiada antes de que el canal esté abierto: sale sola en cuanto puede
        const QString d = t.path() + "/mía";
        QVERIFY(escribir(d + "/a.txt", "hola") && escribir(d + "/dentro/más/ñ €.bin", QByteArray(700000, 'z')) && escribir(d + "/vacío", ""));
        QDir().mkpath(d + "/nada");
        { QFile f(d + "/a.txt"); QVERIFY(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::fromSecsSinceEpoch(1500000000), QFile::FileModificationTime)); }
        x.ofrecer({d, d + "/a.txt"});
        QTest::qWait(200);
        QVERIFY(listos.isEmpty());
        abrir();
        QTRY_COMPARE(listos.size(), 1);
        QStringList r = listos[0][0].toStringList();
        QCOMPARE(r.size(), 2);
        QCOMPARE(leerlo(r[0] + "/a.txt"), QByteArray("hola"));
        QCOMPARE(QFileInfo(r[0] + "/a.txt").lastModified().toSecsSinceEpoch(), 1500000000);
        QCOMPARE(leerlo(r[0] + "/dentro/más/ñ €.bin"), QByteArray(700000, 'z'));
        QCOMPARE(QFileInfo(r[0] + "/vacío").size(), 0);
        QVERIFY(QFileInfo(r[0] + "/nada").isDir());
        QCOMPARE(leerlo(r[1]), QByteArray("hola"));
        QTRY_VERIFY(x.aviso() == Av::Enviado && y.aviso() == Av::Listo && !y.largo());
#ifdef Q_OS_LINUX
        QCOMPARE(int(QFile::permissions(QFileInfo(r[0]).path()) & (QFile::ReadGroup | QFile::ReadOther | QFile::ExeOther)), 0);
#endif
        // Muchos: esperan a que se diga
        for (int i = 0; i < 1200; ++i) QVERIFY(escribir(t.path() + QString("/muchos/%1/%2.txt").arg(i % 40).arg(i), QByteArray::number(i)));
        x.ofrecer({t.path() + "/muchos"});
        QTRY_VERIFY(x.espera());
        QTest::qWait(200);
        QVERIFY(listos.size() == 1 && !x.sale().hay && !y.llega().hay);
        x.enviar();
        QTRY_COMPARE_WITH_TIMEOUT(listos.size(), 2, 20000);
        for (int i = 0; i < 1200; i += 97) QCOMPARE(leerlo(listos[1][0].toStringList()[0] + QString("/%1/%2.txt").arg(i % 40).arg(i)), QByteArray::number(i));
        QTRY_VERIFY(x.aviso() == Av::Enviado);
        // Uno grande: espera, se ve cómo va, y mientras nada se para
        const QString g = t.path() + "/grande.bin";
        const qint64 largo = Archivos::Auto + 60000001;
        { QFile f(g); QVERIFY(f.open(QIODevice::WriteOnly)); QByteArray m(1 << 20, 0); for (qsizetype i = 0; i < m.size(); ++i) m[i] = char(i * 31 >> 3); for (qint64 q = largo; q > 0; q -= m.size()) f.write(m.constData(), qMin<qint64>(q, m.size())); }
        x.ofrecer({g});
        QTRY_VERIFY(x.espera());
        QCOMPARE(x.pendiente().bytes, largo);
        qint64 antes = 0, peor = 0;
        int veces = 0;
        bool atras = false;
        connect(&y, &Archivos::cambia, &x, [&] { if (y.llega().hay) { atras = atras || (y.llega().bytes == largo && y.llega().hecho < antes); antes = y.llega().hecho; ++veces; } });
        QElapsedTimer pulso, total;
        QTimer late;
        connect(&late, &QTimer::timeout, this, [&] { peor = qMax(peor, pulso.restart()); });
        pulso.start();
        total.start();
        late.start(1);
        // Se cancela desde un lado y desde el otro: no queda nada, y se puede volver a mandar
        const int habia = dentro(rb);
        for (const bool quienManda : {true, false}) {
            x.enviar();
            QTRY_VERIFY(y.llega().hecho > 5 << 20);
            if (quienManda) x.cancelarEnvio(); else y.cancelarLlegada();
            QTRY_VERIFY(!x.sale().hay && !y.llega().hay && x.aviso() == Av::Cancelado && y.aviso() == Av::Cancelado);
            QTRY_COMPARE(dentro(rb), habia);
            QVERIFY(x.espera());
            antes = 0;
        }
        // Se corta la red: vuelve a esperar
        x.enviar();
        QTRY_VERIFY(y.llega().hecho > 5 << 20);
        c->m_s->abort();
        QTRY_VERIFY(x.aviso() == Av::Cortado && y.aviso() == Av::Cortado && x.espera());
        QTRY_COMPARE(dentro(rb), habia);
        abrir();
        QTest::qWait(400);
        QVERIFY(!x.sale().hay);
        antes = veces = 0;
        total.restart();
        x.enviar();
        QTRY_VERIFY(y.llega().hecho > 5 << 20);
        x.ofrecer({d}); // copiar otra cosa no quita lo que se ha pedido: va después
        QVERIFY(listos.wait(40000)); // con un bucle de verdad: QTRY duerme entre vuelta y vuelta y no deja medir
        const auto tardo = total.elapsed();
        QCOMPARE(listos.size(), 3);
        qInfo("%lld MB en %lld ms, %d avisos, la espera más larga %lld ms", (long long)(largo >> 20), (long long)tardo, veces, (long long)peor);
        QVERIFY(!atras && veces && peor < 200);
        {
            QFile f1(g), f2(listos[2][0].toStringList()[0]);
            QVERIFY(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly) && f1.size() == f2.size());
            while (!f1.atEnd()) QVERIFY(f1.read(4 << 20) == f2.read(4 << 20));
        }
        QTRY_COMPARE(listos.size(), 4);
        QCOMPARE(leerlo(listos[3][0].toStringList()[0] + "/a.txt"), QByteArray("hola"));
        QTRY_VERIFY(x.aviso() == Av::Enviado);
        // Si entretanto en el otro se ha copiado algo, no se pisa
        x.ofrecer({g});
        QTRY_VERIFY(x.espera());
        x.enviar();
        QTRY_VERIFY(y.llega().hecho > 5 << 20);
        ++copiado;
        QTRY_VERIFY_WITH_TIMEOUT(y.aviso() == Av::ListoAparte, 30000);
        QCOMPARE(listos.size(), 4);
        y.ponerAparte();
        QCOMPARE(listos.size(), 5);
        // Lo que cambia por el camino, y lo que no se puede leer
        const int quedan = dentro(rb);
        x.ofrecer({g});
        QTRY_VERIFY(x.espera());
        QVERIFY(QFile::resize(g, 1000));
        x.enviar();
        QTRY_VERIFY(x.aviso() == Av::NoLee && y.aviso() == Av::Cancelado && !x.espera());
        QTRY_COMPARE(dentro(rb), quedan); // lo que llegó a medias se borra en otro hilo
        x.ofrecer({t.path() + "/no existe"});
        QTRY_VERIFY(!x.contando() && x.aviso() == Av::NoLee);
        // Con el portapapeles quitado allí, no entra
        y.abrir(false);
        x.ofrecer({d});
        QTRY_VERIFY(x.aviso() == Av::NoQuiere);
        QCOMPARE(dentro(rb), quedan);
        y.abrir(true);
        // Y en el otro sentido
        QSignalSpy vuelta(&x, &Archivos::listos);
        y.ofrecer({d});
        QTRY_COMPARE(vuelta.size(), 1);
        QCOMPARE(leerlo(vuelta[0][0].toStringList()[0] + "/a.txt"), QByteArray("hola"));
        // Lo que lleva allí más de un día se borra
        QVERIFY(QDir(ra).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1);
        Archivos::limpiar(ra);
        QCOMPARE(dentro(ra), 1);
        a.red.disconnect(this);
        b.red.disconnect(this);
        x.canal(nullptr);
        y.canal(nullptr);
    }
    void avisoDelSistema()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_AVISO")) QSKIP("solo a propósito: enseña un aviso");
        avisarSistema(Ventana::tr("Listo para pegar"), Ventana::tr("Ya puedes pegar %1.").arg(QString::fromUtf8("«Vídeo & <b>fotos</b>»")));
        QTest::qWait(9000);
    }
    // Una sesión entera, con un portapapeles distinto en cada lado
    void copiasEntreSesiones()
    {
        Lado presta, usa;
        casar(presta, usa);
        QStringList hecho;
        QTemporaryDir t;
        CopiasFalsas cp, cu;
        std::unique_ptr<Sesion> sp, su;
        Sesion::Piezas pp, pu;
        pp.monitores = [] { return QList<Monitor>{{0, 0, 640, 480}}; };
        pp.captura = [&] { return std::make_unique<CapturaCopias>(&cp); };
        pp.oculta = pp.portapapeles = pu.portapapeles = true;
        pp.recibidos = t.path() + "/rp";
        pu.recibidos = t.path() + "/ru";
        pu.destino = [&] { auto d = std::make_unique<DestinoFalso>(&hecho); d->suyas = &cu; return d; };
        connect(&presta.red, &Red::abierta, this, [&] { sp = std::make_unique<Sesion>(&presta.red, pp); });
        connect(&usa.red, &Red::abierta, this, [&] { su = std::make_unique<Sesion>(&usa.red, pu); });
        cp.texto("de antes");
        presta.red.conectar(usa.yo.huella(), Papel::Prestar);
        QTRY_VERIFY(usa.peticion);
        usa.red.enlace()->responder(true);
        const auto dice = [](CopiasFalsas &c) { return c.hay ? c.hay->text() : QString(); };
        QTRY_COMPARE(dice(cu), QString("de antes"));
        cu.texto("de vuelta");
        QTRY_COMPARE(dice(cp), QString("de vuelta"));
        const QString d = t.path() + "/carpeta";
        QVERIFY(escribir(d + "/x/y.txt", "uno"));
        for (int i = 0; i < 2; ++i) { // la segunda, con otra cosa dentro: copiarla otra vez la vuelve a mandar
            const auto antes = cu.rutas();
            cp.archivos({d});
            QTRY_VERIFY(cu.rutas().size() == 1 && cu.rutas() != antes);
            QCOMPARE(leerlo(cu.rutas()[0] + "/x/y.txt"), QByteArray(i ? "dos" : "uno"));
            QVERIFY(escribir(d + "/x/y.txt", "dos"));
            QTest::qWait(2100);
        }
        // Quitado en quien usa: ni sale ni entra, y el otro lo sabe
        su->compartir(false);
        QTRY_VERIFY(!sp->copiasAlli());
        cu.texto("mi secreto");
        cp.texto("de quien presta");
        QTest::qWait(500);
        QCOMPARE(dice(cu), QString("mi secreto"));
        QCOMPARE(dice(cp), QString("de quien presta"));
        cp.archivos({d});
        QTest::qWait(400);
        QCOMPARE(dice(cu), QString("mi secreto"));
        // Al volver a ponerlo no sale lo que se copió mientras tanto, ni aunque se abra otra vez el canal
        su->compartir(true);
        QTRY_VERIFY(sp->copiasAlli());
        Q_EMIT cu.cambia();
        QTest::qWait(400);
        QCOMPARE(cp.rutas(), QStringList{d});
        cu.texto("esto sí");
        QTRY_COMPARE(dice(cp), QString("esto sí"));
        // Lo mismo en quien presta, que al abrirse el canal manda lo que tenga
        sp->compartir(false);
        cp.texto("otro secreto");
        QTest::qWait(400);
        sp->compartir(true);
        su->m_copias->m_s->abort();
        QTRY_VERIFY(!sp->m_copias);
        QTRY_VERIFY(sp->m_copias && su->m_copias);
        QTest::qWait(700);
        QCOMPARE(dice(cu), QString("esto sí"));
        cu.texto("fin");
        QTRY_COMPARE(dice(cp), QString("fin"));
        presta.red.terminar();
        QTRY_VERIFY(!usa.red.enlace());
        sp.reset();
        su.reset();
    }
    void colchon()
    {
        Colchon c;
        QByteArray t(480 * 4, 0);
        for (int i = 0; i < 960; ++i) reinterpret_cast<qint16 *>(t.data())[i] = 8192;
        std::vector<float> s(960);
        c.sacar(s.data(), 480);
        QCOMPARE(s[0], 0.f);
        for (int i = 0; i < 5; ++i) c.meter(t); // 50 ms: ya puede sonar
        c.sacar(s.data(), 480);
        QCOMPARE(s[0], .25f);
        for (int i = 0; i < 1000; ++i) { c.meter(t); c.sacar(s.data(), 480); QCOMPARE(s[959], .25f); }
        QCOMPARE(c.medida().cortes, 0);
        for (int i = 0; i < 8; ++i) c.sacar(s.data(), 480); // un tirón
        for (int i = 0; i < 12; ++i) { c.meter(t); c.sacar(s.data(), 480); }
        QCOMPARE(c.medida().cortes, 1);
        QVERIFY(c.medida().meta > 60);
        for (int i = 0; i < 60; ++i) c.meter(t); // de golpe: no se queda con el retraso
        c.sacar(s.data(), 480);
        c.sacar(s.data(), 480);
        QVERIFY(c.medida().ms < 260);
    }
    void comprime_data()
    {
        QTest::addColumn<QString>("cual");
        for (const char *n : {"", "h264_mf", "libopenh264", "libx264"}) QTest::newRow(*n ? n : "el que toque") << QString(n);
    }
    void comprime()
    {
        QFETCH(QString, cual);
        Compresor x(1280, 720, 30, 6000000, cual);
        if (!x.vale() && !cual.isEmpty()) QSKIP("no está en este equipo");
        QVERIFY(x.vale());
        std::vector<uint8_t> y(1280 * 720), uv(1280 * 360, 128);
        Descompresor d(false);
        int salen = 0, entran = 0, peor = 0;
        for (int i = 0; i < 60; ++i) {
            for (size_t k = 0; k < y.size(); ++k) y[k] = uint8_t(60 + (k / 1280 + size_t(i) * 4) % 100);
            const auto l = x.entra(y.data(), 1280, uv.data(), 1280, i == 40);
            ++entran;
            for (const auto &t : l) {
                if (!salen) QVERIFY(t.completa);
                if (salen == 40) QVERIFY(t.completa); // la que se pidió
                bool error;
                const auto *a = d.entra(t.datos, &error);
                QVERIFY(!error && a);
                QVERIFY(qAbs(a->data[0][700 * a->linesize[0] + 5] - (60 + (700 + salen * 4) % 100)) < 25);
                ++salen;
            }
            peor = qMax(peor, entran - salen);
            QTest::qWait(5);
        }
        qInfo("%s: retiene %d imágenes", qPrintable(x.nombre()), peor);
        QVERIFY(peor <= 1);
    }
#ifdef Q_OS_LINUX
    void puntero()
    {
        VideoPw::Puntero p;
        p.hay = true;
        p.w = p.h = 2;
        p.dx = p.dy = 1;
        p.dibujo = {255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 128, 0, 0, 200, 255}; // rojo; nada; negro a medias; azul
        const QSize t(4, 3);
        const auto en = [&](int x, int y) { p.x = x; p.y = y; std::vector<uint8_t> q(4 * 3 * 4, 100); VideoPw::dibujar(q, t, p); return q; };
        auto q = en(1, 1);
        QVERIFY(q[0] == 0 && q[2] == 255 && q[4] == 100 && q[16] == 49 && q[20] == 200 && q[22] == 0);
        q = en(0, 0); // solo asoma la esquina
        QVERIFY(q[0] == 200 && q[4] == 100 && q[16] == 100);
        for (const auto &f : {QPoint(3, 2), QPoint(4, 3), QPoint(-1, -1), QPoint(90, -90)}) en(f.x(), f.y());
    }
#endif
#ifdef Q_OS_WIN
    void teclasWin()
    {
        // Lo que Windows cuenta de cada tecla y lo que hay que decirle para pulsarla son la misma
        QSet<quint16> todas;
        for (quint16 c = 1; c < 250; ++c) {
            const auto t = deEvdev(c);
            if (!t.vk && !t.scan) continue;
            todas << c;
            QCOMPARE(aEvdev(t.vk, t.scan, t.ext), c);
        }
        for (const quint16 c : {1, 16, 28, 29, 39, 42, 54, 57, 58, 69, 70, 86, 88, 96, 97, 98, 99, 100, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 113, 114, 115, 119, 125, 126, 127, 163, 164, 165}) QVERIFY2(todas.contains(c), qPrintable(QString::number(c)));
    }
    void camaraVirtualWin_data()
    {
        QTest::addColumn<bool>("yuy2");
        QTest::newRow("NV12") << false;
        QTest::newRow("YUY2") << true;
    }
    void camaraVirtualWin()
    {
        // La misma DLL que carga Windows, leída directamente: ni se registra ni aparece ninguna cámara
        QFETCH(bool, yuy2);
        using Microsoft::WRL::ComPtr;
        const HMODULE m = LoadLibraryW(L"pontella-camara.dll");
        QVERIFY(m);
        const auto dame = reinterpret_cast<HRESULT(STDAPICALLTYPE *)(REFCLSID, REFIID, LPVOID *)>(GetProcAddress(m, "DllGetClassObject"));
        QVERIFY(dame);
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        QVERIFY(SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE)));
        qputenv("PONTELLA_CAMARA", "prueba");
        const auto cam = CamaraVirtual::crear({});
        QVERIFY(cam && cam->abrir());
        QSignalSpy falta(cam.get(), &CamaraVirtual::hacefalta);
        QTest::qWait(700);
        QVERIFY(falta.isEmpty() && !cam->enUso());
        for (int vez = 0; vez < 2; ++vez) {
            ComPtr<IClassFactory> f;
            ComPtr<IMFActivate> a;
            ComPtr<IMFMediaSource> s;
            ComPtr<IMFSourceReader> r;
            ComPtr<IMFMediaType> t;
            QVERIFY(SUCCEEDED(dame(ClsidCamara, IID_PPV_ARGS(&f))) && SUCCEEDED(f->CreateInstance(nullptr, IID_PPV_ARGS(&a))) && SUCCEEDED(a->ActivateObject(IID_PPV_ARGS(&s))));
            QCOMPARE(MFCreateSourceReaderFromMediaSource(s.Get(), nullptr, &r), S_OK);
            QCOMPARE(r->GetNativeMediaType(0, yuy2, &t), S_OK);
            QCOMPARE(r->SetCurrentMediaType(0, nullptr, t.Get()), S_OK);
            std::atomic<bool> fin = false;
            std::atomic<int> van = 0, luz = -1, color = -1;
            std::thread lee([&] {
                while (!fin) {
                    DWORD q = 0;
                    LONGLONG h = 0;
                    ComPtr<IMFSample> x;
                    ComPtr<IMFMediaBuffer> b;
                    BYTE *p = nullptr;
                    DWORD n = 0;
                    if (FAILED(r->ReadSample(0, 0, nullptr, &q, &h, &x))) break;
                    if (!x || FAILED(x->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&p, nullptr, &n))) continue;
                    if (n == DWORD(1280 * 720 * (yuy2 ? 4 : 3) / 2)) { luz = yuy2 ? p[(300 * 1280 + 640) * 2] : p[300 * 1280 + 640]; color = yuy2 ? p[(300 * 1280 + 640) * 2 + 1] : p[1280 * 720 + 150 * 1280 + 640]; ++van; }
                    b->Unlock();
                }
            });
            const auto cierra = qScopeGuard([&] { fin = true; if (lee.joinable()) lee.join(); });
            QTRY_VERIFY_WITH_TIMEOUT(cam->enUso() && van > 0, 5000);
            QCOMPARE(int(luz), 16); // sin nada que enseñar, negro
            Compresor c(1280, 720, 30, 6000000, "libopenh264"); // el de Windows usa las mismas colas de trabajo que el lector, y lo para
            QVERIFY(c.vale());
            const std::vector<uint8_t> y(1280 * 720, 180), uv(1280 * 360, 90);
            const int antes = van;
            QElapsedTimer reloj;
            reloj.start();
            for (int i = 0; i < 40; ++i) { for (const auto &z : c.entra(y.data(), 1280, uv.data(), 1280, i == 0)) cam->imagen(z.datos); QTest::qWait(25); }
            QTRY_VERIFY(qAbs(luz - 180) < 4 && qAbs(color - 90) < 4);
            qInfo("%.0f imágenes por segundo", (van - antes) * 1000. / double(reloj.elapsed()));
            fin = true;
            lee.join();
            QCOMPARE(falta.size(), vez * 2 + 1);
            r.Reset();
            s->Shutdown();
            QTRY_VERIFY_WITH_TIMEOUT(!cam->enUso(), 3500);
            QCOMPARE(falta.size(), vez * 2 + 2);
        }
        qunsetenv("PONTELLA_CAMARA");
        MFShutdown();
    }
    // PONTELLA_GIRO=1: gira de verdad el monitor principal y mira que la copia salga derecha. Solo en una máquina virtual
    void giroWin()
    {
        if (!qEnvironmentVariableIsSet("PONTELLA_GIRO")) QSKIP("solo a propósito: gira la pantalla");
        const auto m = Captura::monitores()[0];
        const auto n = reinterpret_cast<const wchar_t *>(m.nombre.utf16());
        DEVMODEW antes{};
        antes.dmSize = sizeof antes;
        QVERIFY(EnumDisplaySettingsExW(n, ENUM_CURRENT_SETTINGS, &antes, 0));
        const auto devolver = qScopeGuard([&] { ChangeDisplaySettingsExW(n, &antes, nullptr, 0, nullptr); });
        VideoWin v(m.nombre);
        Descompresor x(false);
        QImage ve;
        connect(&v, &VideoWin::paquete, this, [&](bool, const QByteArray &h) { bool error; if (const auto *a = x.entra(h, &error)) ve = QImage(a->data[0], a->width, a->height, a->linesize[0], QImage::Format_Grayscale8).copy(); });
        v.ver(true);
        for (const DWORD g : {DMDO_DEFAULT, DMDO_90, DMDO_180, DMDO_270}) {
            DEVMODEW d = antes;
            d.dmDisplayOrientation = g;
            if (g % 2 != antes.dmDisplayOrientation % 2) std::swap(d.dmPelsWidth, d.dmPelsHeight);
            d.dmFields = DM_DISPLAYORIENTATION | DM_PELSWIDTH | DM_PELSHEIGHT;
            const auto r = ChangeDisplaySettingsExW(n, &d, nullptr, 0, nullptr);
            if (r != DISP_CHANGE_SUCCESSFUL) { qWarning("giro %lu: no se deja (%ld)", g, r); continue; }
            QTest::qWait(3000);
            const int w = int(d.dmPelsWidth), h = int(d.dmPelsHeight);
            HDC p = GetDC(nullptr), c = CreateCompatibleDC(p);
            QImage bien(w, h, QImage::Format_RGB32);
            BITMAPINFO b{};
            b.bmiHeader = {sizeof b.bmiHeader, w, -h, 1, 32, BI_RGB};
            const HBITMAP bm = CreateCompatibleBitmap(p, w, h), viejo = HBITMAP(SelectObject(c, bm));
            BitBlt(c, 0, 0, w, h, p, m.x, m.y, SRCCOPY);
            SelectObject(c, viejo);
            GetDIBits(c, bm, 0, UINT(h), bien.bits(), &b, DIB_RGB_COLORS);
            DeleteObject(bm);
            DeleteDC(c);
            ReleaseDC(nullptr, p);
            QCOMPARE(ve.size(), QSize(w, h));
            const auto lejos = [&](const QImage &q) { const auto s = bien.convertToFormat(QImage::Format_Grayscale8).scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), t = q.scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation); int l = 0; for (int i = 0; i < 1024; ++i) l += qAbs(qGray(s.pixel(i % 32, i / 32)) * 219 / 255 + 16 - qGray(t.pixel(i % 32, i / 32))); return l / 1024.; };
            const double si = lejos(ve), no = lejos(ve.transformed(QTransform().rotate(180)));
            qInfo("giro %lu: %dx%d, diferencia %.1f; del revés, %.1f", g, w, h, si, no);
            QVERIFY(si < 12 && no > si * 3);
        }
    }
    void capturaWin()
    {
        // Lo que se ve de verdad en el primer monitor sin girar: se comprime y se mide, sin guardarlo
        DISPLAY_DEVICEW d{};
        d.cb = sizeof d;
        QString n;
        QSize t;
        for (DWORD i = 0; n.isEmpty() && EnumDisplayDevicesW(nullptr, i, &d, 0); ++i) {
            DEVMODEW m{};
            m.dmSize = sizeof m;
            if ((d.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) && EnumDisplaySettingsExW(d.DeviceName, ENUM_CURRENT_SETTINGS, &m, 0) && m.dmDisplayOrientation == DMDO_DEFAULT) { n = QString::fromWCharArray(d.DeviceName); t = QSize(int(m.dmPelsWidth), int(m.dmPelsHeight)); }
        }
        if (n.isEmpty()) QSKIP("sin monitor");
        VideoWin v(n, t);
        int completas = 0, otras = 0, malas = 0, vistas = 0;
        Descompresor x(false);
        connect(&v, &VideoWin::paquete, this, [&](bool c, const QByteArray &h) {
            ++(c ? completas : otras);
            bool error;
            if (const auto *a = x.entra(h, &error)) { ++vistas; QCOMPARE(QSize(a->width, a->height), t); }
            malas += error;
        });
        v.ver(true);
        for (int i = 0; i < 100 && !completas; ++i) QTest::qWait(50);
        if (!completas) QSKIP("Windows no deja copiar la pantalla ahora");
        const int antes = completas;
        v.ver(true); // lo que se pide al perderse algo
        QTRY_VERIFY_WITH_TIMEOUT(completas > antes, 3000);
        QTest::qWait(1000);
        v.pausar(true);
        QTest::qWait(200);
        const int van = completas + otras;
        QTest::qWait(500);
        QCOMPARE(completas + otras, van);
        QVERIFY(!malas && vistas);
        qInfo("%dx%d: %d completas y %d parciales", t.width(), t.height(), completas, otras);
    }
#endif
    void comprimePantalla_data()
    {
        QTest::addColumn<QString>("cual");
        for (const char *n : {"", "h264_vaapi", "libx264", "h264_nvenc", "h264_amf", "h264_qsv", "h264_mf", "libopenh264"}) QTest::newRow(*n ? n : "el que toque") << QString(n);
    }
    void comprimePantalla()
    {
        QFETCH(QString, cual);
        Compresor x(1920, 1080, Compresor::Pantalla{}, cual);
        if (!x.vale() && !cual.isEmpty()) QSKIP("no está en este equipo");
        QVERIFY(x.vale());
        std::vector<uint32_t> p(1920 * 1080);
        Descompresor d(false);
        qint64 total = 0, peor = 0, bytes = 0;
        for (int i = 0; i < 40; ++i) {
            for (int y = 0; y < 1080; ++y) for (int c = 0; c < 1920; ++c) p[size_t(y * 1920 + c)] = y < 200 ? 0xffc04020 : ((c + i * 8) / 24 + y / 24) % 2 ? 0xffffffff : 0xff202020;
            QElapsedTimer t;
            t.start();
            const auto l = x.entraBgrx(reinterpret_cast<const uint8_t *>(p.data()), 1920 * 4, i == 20);
            total += t.nsecsElapsed();
            peor = qMax(peor, t.nsecsElapsed());
            QCOMPARE(l.size(), 1); // ninguna se queda dentro
            if (i == 20) QVERIFY(l[0].completa);
            bytes += l[0].datos.size();
            bool error;
            const auto *a = d.entra(l[0].datos, &error);
            QVERIFY(!error);
            if (!a) continue;
            // #c04020 en BT.601 limitado
            QVERIFY(qAbs(a->data[0][100 * a->linesize[0] + 900] - 101) < 4);
            QVERIFY(qAbs(a->data[1][50 * a->linesize[1] + 450] - 95) < 4 && qAbs(a->data[2][50 * a->linesize[2] + 450] - 186) < 4);
        }
        qInfo("%s: %.1f ms por imagen, la peor %.1f, %lld KB de media", qPrintable(x.nombre()), total / 40e6, peor / 1e6, (long long)bytes / 40960);
    }
    void monitoresAjenos()
    {
        const QList<Monitor> l{{0, 0, 1920, 1080}, {-1080, -200, 1080, 1920}};
        QCOMPARE(Monitor::deJson(Monitor::aJson(l)), l);
        QVERIFY(Monitor::deJson(Monitor::aJson({{0, 0, 99999, 1080}})).isEmpty());
        QVERIFY(Monitor::deJson(Monitor::aJson(QList<Monitor>(5, {0, 0, 640, 480}))).isEmpty());
    }
    void descomprime_data()
    {
        QTest::addColumn<bool>("grafica");
        QTest::newRow("procesador") << false;
        QTest::newRow("grafica") << true;
    }
    // Cada imagen que entra tiene que salir en el acto: si se guardara una, sería retraso en pantalla
    void descomprime()
    {
        QFETCH(bool, grafica);
        QFile f(QFINDTESTDATA("color.h264"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        auto d = f.readAll();
        QList<QByteArray> l;
        for (qsizetype i = d.indexOf(QByteArray("\0\0\1\x41", 4)); !d.isEmpty(); i = d.indexOf(QByteArray("\0\0\1\x41", 4), 4)) { l << d.left(i < 0 ? d.size() : i); d.remove(0, l.last().size()); }
        QVERIFY(l.size() > 5);
        Descompresor x(grafica);
        for (const auto &t : l) {
            bool error;
            const auto *a = x.entra(t, &error);
            QVERIFY(!error);
            QVERIFY(a);
            QCOMPARE(a->width, 640);
            QCOMPARE(a->height, 480);
            QVERIFY(qAbs(a->data[0][0] - 92) < 6); // luz de #C04020
        }
        if (grafica && !x.grafica()) QSKIP("aquí no descomprime la gráfica");
        bool error;
        x.entra("basura", &error);
        x.entra(QByteArray(2000, 'z'), &error);
    }
    // Sesión entera con un sistema de mentira, llamando cada vez uno de los dos
    void comparte_data()
    {
        QTest::addColumn<bool>("llamaQuienPresta");
        QTest::newRow("llama quien presta") << true;
        QTest::newRow("llama quien usa") << false;
    }
    void comparte()
    {
        QFETCH(bool, llamaQuienPresta);
        Lado presta, usa;
        casar(presta, usa);
        QStringList hecho;
        CapturaNula *teclado = nullptr;
        std::unique_ptr<Sesion> sp, su;
        Sesion::Piezas pp, pu;
        pp.monitores = [] { return QList<Monitor>{{0, 0, 640, 480}, {640, 0, 640, 480}}; };
        pp.captura = [&] { auto c = std::make_unique<CapturaNula>(); teclado = c.get(); return c; };
        pp.oculta = true;
        pu.destino = [&] { return std::make_unique<DestinoFalso>(&hecho); };
        QByteArray altavoz;
        MicrofonoFalso *mic = nullptr;
        CamaraFalsa *cam = nullptr;
        SonidoFalso *son = nullptr;
        CamaraVFalsa *camv = nullptr;
        pp.altavoces = [&] { return std::make_unique<AltavocesFalsos>(&altavoz); };
        pp.microfono = [&] { auto c = std::make_unique<MicrofonoFalso>(); mic = c.get(); return c; };
        pp.camara = [&] { auto c = std::make_unique<CamaraFalsa>(); cam = c.get(); return c; };
        pu.sonidoVirtual = [&] { auto c = std::make_unique<SonidoFalso>(); son = c.get(); return c; };
        pu.camaraVirtual = [&] { auto c = std::make_unique<CamaraVFalsa>(); camv = c.get(); return c; };
        connect(&presta.red, &Red::abierta, this, [&] { sp = std::make_unique<Sesion>(&presta.red, pp); });
        connect(&usa.red, &Red::abierta, this, [&] { su = std::make_unique<Sesion>(&usa.red, pu); });
        auto &llama = llamaQuienPresta ? presta : usa, &otro = llamaQuienPresta ? usa : presta;
        llama.red.conectar(otro.yo.huella(), llamaQuienPresta ? Papel::Prestar : Papel::Usar);
        QTRY_VERIFY(otro.peticion);
        otro.red.enlace()->responder(true);
        QTRY_VERIFY(hecho.contains("ver 0") && hecho.contains("ver 1"));
        QCOMPARE(hecho[0], QString("abrir 2"));
        // Llega la imagen y solo entonces pasa el mando
        QTRY_VERIFY(sp->alla());
        QTRY_VERIFY(sp->pantallas()[1]->medida().tam == QSize(640, 480));
        QTRY_VERIFY(hecho.contains("mando 1"));
        hecho.clear();
        Q_EMIT teclado->mover(5, -7);
        Q_EMIT teclado->boton(272, true);
        Q_EMIT teclado->boton(272, false);
        Q_EMIT teclado->rueda(-120, 0);
        Q_EMIT teclado->tecla(30, true);
        Q_EMIT teclado->tecla(30, false);
        teclado->cambiar(false);
        QTRY_COMPARE(hecho.size(), 7);
        QCOMPARE(hecho, QStringList({"mover 5 -7", "boton 272 1", "boton 272 0", "rueda -120 0", "tecla 30 1", "tecla 30 0", "mando 0"}));
        // Sonido y cámara: apagados hasta que hacen falta
        QTRY_VERIFY(mic && cam && son && camv);
        QVERIFY(!mic->abierto && !cam->on);
        QTRY_VERIFY(([&] { Q_EMIT son->suena("musica"); QTest::qWait(20); return altavoz.contains("musica"); })());
        son->uso = true;
        Q_EMIT son->micro(true);
        QTRY_COMPARE(son->oye, QByteArray("hola"));
        QVERIFY(sp->microAbierto());
        camv->uso = true;
        Q_EMIT camv->hacefalta(true);
        QTRY_COMPARE(camv->vista, QByteArray("foto"));
        QVERIFY(camv->sabe["nueva"].toBool() && sp->camaraEncendida());
        Q_EMIT camv->poner({{"zoom", 2}});
        QTRY_COMPARE(cam->puesto["zoom"].toInt(), 2);
        Q_EMIT son->micro(false);
        QTRY_VERIFY(!mic->abierto);
        // Si se corta la conexión de la cámara, se apaga; al volver, sigue haciendo falta y se enciende
        for (auto *c : su->findChildren<Canal *>()) if (c->tipo() == "camara") c->findChild<QSslSocket *>()->abort();
        QTRY_VERIFY(!cam->on);
        QTRY_VERIFY(cam->on);
        // Si se corta el vídeo de un monitor, vuelve solo
        hecho.clear();
        for (auto *c : su->findChildren<Canal *>()) if (c->numero() == 1) c->findChild<QSslSocket *>()->abort();
        QTRY_VERIFY(hecho.contains("ver 1"));
        QVERIFY(!hecho.contains("ver 0"));
        // Quien usa no puede mandar teclas a quien presta
        usa.red.enlace()->mandar('k', QByteArray("\x1e\0\1", 3));
        QTest::qWait(100);
        QVERIFY(presta.red.enlace());
        usa.red.terminar();
        QTRY_VERIFY(!presta.red.enlace());
        sp.reset();
        su.reset();
        QCOMPARE(hecho.last(), QString("cerrar"));
    }
    // En quien usa manda su dueño: con sus botones, y con solo tocar su ratón o su teclado
    void mandaElDueno()
    {
        Lado presta, usa;
        casar(presta, usa);
        QStringList hecho;
        CapturaNula *t = nullptr;
        ManoFalsa *mano = nullptr;
        std::unique_ptr<Sesion> sp, su;
        Sesion::Piezas pp, pu;
        pp.monitores = [] { return QList<Monitor>{{0, 0, 640, 480}}; };
        pp.captura = [&] { auto c = std::make_unique<CapturaNula>(); t = c.get(); return c; };
        pp.oculta = true;
        pu.destino = [&] { return std::make_unique<DestinoFalso>(&hecho); };
        pu.manoPropia = [&] { auto m = std::make_unique<ManoFalsa>(); mano = m.get(); return m; };
        connect(&presta.red, &Red::abierta, this, [&] { sp = std::make_unique<Sesion>(&presta.red, pp); });
        connect(&usa.red, &Red::abierta, this, [&] { su = std::make_unique<Sesion>(&usa.red, pu); });
        presta.red.conectar(usa.yo.huella(), Papel::Prestar);
        QTRY_VERIFY(usa.peticion);
        usa.red.enlace()->responder(true);
        QTRY_VERIFY(hecho.contains("mando 1") && mano && su->cuidaPropio());
        const auto todo = [&] { Q_EMIT t->mover(1, 1); Q_EMIT t->boton(273, true); Q_EMIT t->boton(273, false); Q_EMIT t->rueda(120, 0); Q_EMIT t->tecla(31, true); Q_EMIT t->tecla(31, false); };
        const QStringList raton{"mover 1 1", "boton 273 1", "boton 273 0", "rueda 120 0"}, teclas{"tecla 31 1", "tecla 31 0"};
        // Lo que estaba pulsado se suelta, y ya no llega nada; lo que se suelta después, tampoco
        hecho.clear();
        Q_EMIT t->tecla(42, true);
        Q_EMIT t->boton(272, true);
        QTRY_COMPARE(hecho, QStringList({"tecla 42 1", "boton 272 1"}));
        hecho.clear();
        Q_EMIT mano->usada();
        QVERIFY(su->propio());
        QCOMPARE(hecho, QStringList({"boton 272 0", "tecla 42 0"}));
        QTRY_VERIFY(!sp->ratonAlli() && !sp->tecladoAlli());
        hecho.clear();
        todo();
        Q_EMIT t->tecla(42, false);
        Q_EMIT t->boton(272, false);
        // Si el otro se va y vuelve, el puntero no salta mientras lo usa su dueño
        t->cambiar(false);
        QTRY_COMPARE(hecho, QStringList({"mando 0"}));
        t->cambiar(true);
        QTest::qWait(Sesion::Espera / 2);
        Q_EMIT mano->usada(); // y sigue: vuelve a contar desde aquí
        QTest::qWait(Sesion::Espera * 2 / 3);
        QVERIFY(su->propio());
        QCOMPARE(hecho, QStringList({"mando 0"}));
        QTRY_VERIFY(!su->propio());
        QCOMPARE(hecho, QStringList({"mando 0", "mando 1"}));
        QTRY_VERIFY(sp->ratonAlli() && sp->tecladoAlli());
        hecho.clear();
        todo();
        QTRY_COMPARE(hecho, raton + teclas);
        // Los botones, en quien usa y en quien presta: por separado, y la imagen sigue
        const auto prueba = [&](Sesion &s, bool r, bool k) {
            s.permitir(r, k);
            QTest::qWait(60);
            hecho.removeIf([](const QString &x) { return x.startsWith("mando"); });
            hecho.clear();
            todo();
            QTest::qWait(60);
            return hecho == (r ? raton : QStringList()) + (k ? teclas : QStringList());
        };
        for (auto *s : {su.get(), sp.get()}) {
            QVERIFY(prueba(*s, false, true));
            QCOMPARE(sp->ratonAlli(), s == sp.get());
            QVERIFY(prueba(*s, true, false));
            QVERIFY(prueba(*s, false, false));
            QVERIFY(usa.red.enlace() && sp->alla());
            QVERIFY(prueba(*s, true, true));
        }
        // Quitar el teclado a mitad suelta la tecla en el otro equipo
        hecho.clear();
        Q_EMIT t->tecla(29, true);
        sp->permitir(true, false);
        QTRY_COMPARE(hecho, QStringList({"tecla 29 1", "tecla 29 0"}));
        // Con el ratón tocado, sigue sin mandar aunque se le deje
        Q_EMIT mano->usada();
        sp->permitir(true, true);
        QVERIFY(prueba(*su, true, true) == false && hecho.isEmpty());
        usa.red.terminar();
        QTRY_VERIFY(!presta.red.enlace());
    }
    void siNoPuedeLoDice()
    {
        Lado a, b;
        casar(a, b);
        b.red.puede(true, false);
        a.red.conectar(b.yo.huella(), Papel::Prestar); // b tendría que usar
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::NoPuede});
        QVERIFY(!b.peticion);
    }
    void canalSinSesionNo()
    {
        Lado a, b;
        casar(a, b);
        QSignalSpy llega(&b.red, &Red::canal);
        Canal c(&a.yo, "127.0.0.1", b.red.puerto(), b.yo.huella(), "video", 0, nullptr);
        QSignalSpy cerrado(&c, &Canal::cerrado), listo(&c, &Canal::listo);
        c.empezar();
        QTRY_COMPARE(cerrado.size(), 1);
        QCOMPARE(listo.size() + llega.size(), 0);
    }
    void trasUnCorteNoPregunta()
    {
        Lado a, b;
        casar(a, b);
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(b.peticion);
        b.red.enlace()->responder(true);
        QTRY_VERIFY(a.abierta && b.abierta);
        a.red.enlace()->m_s->abort(); // como si se fuera la red
        QTRY_VERIFY(!a.red.enlace() && !b.red.enlace());
        a.abierta = b.abierta = b.peticion = false;
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(a.abierta && b.abierta);
        QVERIFY(!b.peticion);
        QVERIFY(!b.yo.equipos()[0].automatico[0]);
        // Si se desconecta a propósito, la próxima vez sí pregunta
        b.red.terminar();
        QTRY_VERIFY(!a.red.enlace());
        a.red.conectar(b.yo.huella(), Papel::Usar);
        QTRY_VERIFY(b.peticion);
    }
    // Entre dos máquinas: PONTELLA_SERVIR=puerto en una y PONTELLA_CONTRA=puerto en la otra, unidas por un túnel SSH
    // o, sin túnel, con PONTELLA_RED=1 en la que sirve y PONTELLA_DIRECCION=ip en la otra
    void entreEquipos()
    {
        const int sirve = qEnvironmentVariableIntValue("PONTELLA_SERVIR"), contra = qEnvironmentVariableIntValue("PONTELLA_CONTRA");
        if (!sirve && !contra) QSKIP("solo a mano, con dos máquinas");
        Lado a;
        if (sirve) { a.red.m_server.close(); QVERIFY(a.red.escuchar(quint16(sirve), !qEnvironmentVariableIsSet("PONTELLA_RED"))); }
        else a.red.emparejar(qEnvironmentVariable("PONTELLA_DIRECCION", "127.0.0.1"), quint16(contra));
        QTRY_VERIFY_WITH_TIMEOUT(!a.codigo.isEmpty(), 25000);
        qInfo("código %s con %s (%s)", qPrintable(a.codigo), qPrintable(a.red.enlace()->otro().nombre), qPrintable(a.red.enlace()->otro().sistema));
        a.red.enlace()->codigoIgual();
        QTRY_VERIFY(a.emparejado);
        QSignalSpy ms(&a.red, &Red::retardo);
        if (sirve) { QTRY_VERIFY(a.peticion); a.red.enlace()->responder(true); }
        else {
            auto e = a.yo.equipos()[0]; // el puerto del túnel, no el que anuncia
            e.puerto = quint16(contra);
            a.yo.guardar(e);
            a.red.conectar(e.huella, Papel::Prestar, Monitor::aModo(qEnvironmentVariable("PONTELLA_MODO")));
        }
        QTRY_VERIFY(a.abierta);
        QCOMPARE(a.red.enlace()->papel(), sirve ? Papel::Usar : Papel::Prestar);
        // PONTELLA_REAL=segundos: pantallas de verdad, con las ventanas fuera de la vista y sin tocar el teclado de quien presta
        if (const int real = qEnvironmentVariableIntValue("PONTELLA_REAL")) {
            Sesion::Piezas p;
            QString fallo;
            CapturaNula *teclado = nullptr;
            const bool visible = qEnvironmentVariableIsSet("PONTELLA_VISIBLE");
            if (!visible) p.captura = [&] { auto c = std::make_unique<CapturaNula>(); teclado = c.get(); return c; };
            // PONTELLA_FOTO=archivo.png: guarda, en grises, lo que se ve en la primera pantalla a los 4 s
            Descompresor foto(false);
            QElapsedTimer cuando;
            cuando.start();
            p.destino = [&] {
                auto d = Destino::crear(a.carpeta.path());
                if (d && qEnvironmentVariableIsSet("PONTELLA_FOTO")) connect(d.get(), &Destino::paquete, this, [&, hecha = false](int n, bool, const QByteArray &h) mutable {
                    bool error;
                    const auto *f = n || hecha ? nullptr : foto.entra(h, &error);
                    if (f && cuando.elapsed() > 8000) hecha = QImage(f->data[0], f->width, f->height, f->linesize[0], QImage::Format_Grayscale8).save(qEnvironmentVariable("PONTELLA_FOTO"));
                });
                return d;
            };
            // PONTELLA_MONITORES=1920x1080,1280x1024: los que presta, en fila, aunque no los haya
            if (const auto l = qEnvironmentVariable("PONTELLA_MONITORES"); !l.isEmpty()) p.monitores = [l] {
                QList<Monitor> r;
                int x = 0;
                for (const auto &q : l.split(',')) { r << Monitor{x, 0, q.section('x', 0, 0).toInt(), q.section('x', 1, 1).toInt()}; x += r.last().w; }
                return r;
            };
            p.oculta = !visible;
            // PONTELLA_TODO=falso: aparatos simulados, y con QT_QPA_PLATFORM=offscreen tampoco se toca el portapapeles de verdad
            // PONTELLA_TODO=1: además, cámara, micrófono, altavoces y portapapeles de verdad. Solo se mide; no se guarda nada
            const bool todo = qEnvironmentVariableIsSet("PONTELLA_TODO");
            AltavozMedidor *medidor = nullptr;
            std::unique_ptr<QMimeData> antes; // lo que tenía copiado el usuario, para devolvérselo
            const auto devolver = qScopeGuard([&] { if (antes) { QGuiApplication::clipboard()->setMimeData(antes.release()); QTest::qWait(200); } });
            if (todo) {
                QFile marca(a.carpeta.path() + "/sonido-elegido"); // que no cambie los aparatos por defecto
                QVERIFY(marca.open(QIODevice::WriteOnly));
                QString id;
                for (const auto &c : Camara::lista()) if (c.nombre.contains("HD 2MP")) id = c.id;
                p.altavoces = &Altavoces::crear;
                p.microfono = &Microfono::crear;
                p.camara = [id] { return id.isEmpty() ? nullptr : Camara::crear(id); };
                p.sonidoVirtual = [&] { return SonidoVirtual::crear(a.carpeta.path()); };
                p.camaraVirtual = [&] { return CamaraVirtual::crear(a.carpeta.path()); };
                if (qEnvironmentVariable("PONTELLA_TODO") == "falso") {
                    p.altavoces = [&] { auto c = std::make_unique<AltavozMedidor>(); medidor = c.get(); return c; };
                    p.microfono = [] { return std::make_unique<MicrofonoTono>(); };
                    p.camara = [] { return std::make_unique<CamaraPatron>(); };
                }
                p.portapapeles = true;
                if (contra) {
                    antes = std::make_unique<QMimeData>();
                    const auto *m = QGuiApplication::clipboard()->mimeData();
                    if (m && m->hasImage()) antes->setImageData(m->imageData());
                    if (m) for (const auto &f : m->formats()) antes->setData(f, m->data(f));
                    QGuiApplication::clipboard()->setText(QString::fromUtf8("desde el PC: ñ €"));
                }
            }
            // PONTELLA_SITIO=archivo: colocación guardada que se usa y se actualiza
            const QString sitio = qEnvironmentVariable("PONTELLA_SITIO"), suyo = a.carpeta.path() + "/sitio.json";
            if (!sitio.isEmpty()) QFile::copy(sitio, suyo);
            const auto guardar = qScopeGuard([&] { if (!sitio.isEmpty() && QFile::exists(suyo)) { QFile::remove(sitio); QFile::copy(suyo, sitio); } });
            if (sirve) p.manoPropia = &ManoPropia::crear;
            Sesion s(&a.red, p);
            connect(&s, &Sesion::cambia, this, [&, antes = 3, propio = false]() mutable {
                if (std::exchange(propio, s.propio()) != propio) qInfo("%s", propio ? "manda su dueño" : "vuelve a mandar el otro");
                if (const int ya = (s.ratonAlli() ? 1 : 0) + (s.tecladoAlli() ? 2 : 0); std::exchange(antes, ya) != ya) qInfo("el otro deja: ratón %d, teclado %d", ya & 1, ya >> 1);
            });
            connect(&s, &Sesion::fallo, this, [&](const QString &t) { fallo = t; });
            if (sirve) { QVERIFY(hasta([&] { return !a.fines.isEmpty() || !fallo.isEmpty(); }, real * 1000 + 45000)); QCOMPARE(fallo, QString()); }
            else if (qEnvironmentVariableIsSet("PONTELLA_QUIETO")) { // con la captura de verdad, pero con el mando aquí: para probar desde fuera los aparatos y el portapapeles
                QTRY_VERIFY_WITH_TIMEOUT(s.alla(), 15000);
                s.cambiar(false);
                QTest::qWait(real * 1000);
            }
            else if (visible) probarVisible(s, real);
            else {
                QTRY_VERIFY_WITH_TIMEOUT(s.alla(), 15000);
                for (int i = 0; i < real; ++i) {
                    // El ratón, en círculos, para que haya algo que enseñar
                    for (int j = 0; j < 100; ++j) { Q_EMIT teclado->mover(j < 50 ? 6 : -6, j % 50 < 25 ? 6 : -6); QTest::qWait(10); }
                    for (auto *v : s.pantallas()) { const auto m = v->medida(); qInfo("%s: %dx%d, %d img/s, %.1f ms, %s, centro #%06x", qPrintable(v->title()), m.tam.width(), m.tam.height(), m.imagenes, m.ms, m.grafica ? "gráfica" : "procesador", m.centro & 0xffffff); }
                }
                if (QGuiApplication::platformName() != "offscreen") for (auto *v : s.pantallas()) QVERIFY(v->medida().tam.isValid());
                if (medidor) qInfo("altavoz: %.1f s de sonido, fuerza %.0f", medidor->cuenta / 96000, std::sqrt(medidor->suma / qMax(1., medidor->cuenta)));
                if (todo) {
                    auto *cb = QGuiApplication::clipboard();
                    qInfo("cámara encendida: %d, micrófono abierto: %d", s.camaraEncendida(), s.microAbierto()); // ya deberían estar apagados
                    QTRY_COMPARE_WITH_TIMEOUT(cb->text(), QString::fromUtf8("desde el portátil: ñ €"), 5000);
                    QTemporaryDir t;
                    QDir().mkpath(t.path() + "/carpeta de prueba/vacía");
                    QVERIFY(escribir(t.path() + "/carpeta de prueba/más adentro/copia de prueba.bin", QByteArray(120 << 20, 'x')));
                    auto *m = new QMimeData;
                    m->setUrls({QUrl::fromLocalFile(t.path() + "/carpeta de prueba")});
                    cb->setMimeData(m);
                    QTRY_VERIFY_WITH_TIMEOUT(s.archivos()->espera(), 5000); // pasa de lo que sale solo
                    QElapsedTimer tarda;
                    tarda.start();
                    s.archivos()->enviar();
                    QVERIFY(hasta([&] { return s.archivos()->aviso() == Archivos::Aviso::Enviado; }, 30000));
                    qInfo("carpeta de 120 MB enviada en %lld ms", (long long)tarda.elapsed());
                    // Y otra de vuelta, si allí la copia alguien
                    const auto vuelta = [&] { const auto u = cb->mimeData() ? cb->mimeData()->urls() : QList<QUrl>(); return u.isEmpty() ? QString() : u[0].toLocalFile(); };
                    for (int i = 0; i < 100 && !vuelta().endsWith("de vuelta"); ++i) QTest::qWait(100);
                    qInfo("de vuelta: %s, «%s»", qPrintable(QFileInfo(vuelta()).fileName()), leerlo(vuelta() + "/dentro/ñ.txt").constData());
                }
                Q_EMIT teclado->boton(272, true);
                Q_EMIT teclado->boton(272, false);
                QTest::qWait(500);
                for (const quint16 c : {30, 39}) { Q_EMIT teclado->tecla(c, true); QTest::qWait(60); Q_EMIT teclado->tecla(c, false); } // la A y la Ñ
                Q_EMIT teclado->rueda(-120, 0);
                QTest::qWait(700);
                teclado->cambiar(false); // el puntero tiene que volver a una pantalla del otro equipo
                QTest::qWait(1000);
            }
            if (!a.fines.isEmpty()) return;
        }
        QTRY_VERIFY(ms.size() >= 2);
        qInfo("retardo %.1f ms", ms.last()[0].toDouble());
        if (contra) a.red.terminar();
        QTRY_COMPARE(a.fines, QList{Enlace::Fin::Usuario});
    }
    // PONTELLA_APARATOS=1: enciende de verdad la cámara y el micrófono unos segundos y da un tono suave. Solo mide: no guarda nada
    void aparatos()
    {
        const auto que = qEnvironmentVariable("PONTELLA_APARATOS"); // camara, sonido, virtual
        if (que.isEmpty()) QSKIP("solo a propósito: enciende la cámara y el micrófono");
        if (que == "virtual") { // la cámara virtual, sesión tras sesión: hay versiones de v4l2loopback que no la sueltan bien
            for (int i = 0; i < 5; ++i) {
                QTemporaryDir t;
                QVERIFY2(CamaraVirtual::crear(t.path()), qPrintable(QString("a la %1.ª").arg(i + 1)));
                QTest::qWait(300);
            }
            return;
        }
        if (que == "camara") {
        QString id;
        for (const auto &c : Camara::lista()) {
            qInfo("cámara disponible: %s", qPrintable(c.nombre));
            if (c.nombre.contains(qEnvironmentVariable("PONTELLA_CUAL", "HD 2MP"))) id = c.id;
        }
        QVERIFY(!id.isEmpty());
        auto cam = Camara::crear(id);
        Descompresor d(false);
        QJsonObject informe;
        int imagenes = 0, malas = 0, luz = 0;
        qint64 primera = 0, ultima = 0, hueco = 0;
        QSize tam;
        QElapsedTimer t;
        connect(cam.get(), &Camara::informe, this, [&](const QJsonObject &o) { informe = o; });
        connect(cam.get(), &Camara::imagen, this, [&](bool, const QByteArray &h) {
            bool error = false;
            const auto *a = d.entra(h, &error);
            if (error || !a) { ++malas; return; }
            if (!imagenes++) primera = t.elapsed(); else hueco = qMax(hueco, t.elapsed() - ultima);
            ultima = t.elapsed();
            tam = {a->width, a->height};
            luz = a->data[0][a->height / 2 * a->linesize[0] + a->width / 2];
        });
        t.start();
        cam->encender(true);
        QTest::qWait(5000);
        cam->encender(false);
        const int fin = imagenes;
        qInfo("cámara: %dx%d, primera a los %lld ms, %d imágenes (%.1f/s), %d malas, hueco mayor %lld ms, luz %d", tam.width(), tam.height(), (long long)primera, imagenes, (imagenes - 1) * 1000. / qMax<qint64>(1, ultima - primera), malas, (long long)hueco, luz);
        qInfo("ajustes: %s", QJsonDocument(informe).toJson(QJsonDocument::Compact).constData());
        QTest::qWait(700);
        QCOMPARE(imagenes, fin);
        QVERIFY(imagenes > 40 && !malas);
        return;
        }
        auto mic = Microfono::crear();
        auto alt = Altavoces::crear();
        // Micrófono, con el tono sonando la segunda mitad
        int trozos = 0;
        double fuerza[2] = {}, suma = 0;
        int cuenta = 0;
        connect(mic.get(), &Microfono::trozo, this, [&](const QByteArray &p) {
            ++trozos;
            const auto *m = reinterpret_cast<const qint16 *>(p.constData());
            for (int i = 0; i < p.size() / 2; ++i) suma += double(m[i]) * m[i];
            cuenta += int(p.size() / 2);
        });
        mic->abrir(true);
        QTest::qWait(2500);
        fuerza[0] = cuenta ? std::sqrt(suma / cuenta) : 0;
        suma = cuenta = 0;
        QElapsedTimer tono;
        tono.start();
        for (int k = 0; k < 150; ++k) { // 1,5 s
            QByteArray p(480 * 4, 0);
            auto *m = reinterpret_cast<qint16 *>(p.data());
            for (int i = 0; i < 480; ++i) {
                const double seg = (k * 480 + i) / 48000.;
                m[i * 2] = m[i * 2 + 1] = qint16(1600 * std::sin(6.283185307 * 440 * seg) * std::min({1., seg * 10, (1.5 - seg) * 10}));
            }
            alt->poner(p);
            while (tono.elapsed() < (k + 1) * 10) QTest::qWait(1);
        }
        QTest::qWait(300);
        fuerza[1] = cuenta ? std::sqrt(suma / cuenta) : 0;
        mic->abrir(false);
        const int abierto = trozos;
        qInfo("micrófono: %d trozos de 20 ms, fuerza en silencio %.1f y con el tono %.1f (de 32768)", trozos, fuerza[0], fuerza[1]);
        QTest::qWait(300);
        QCOMPARE(trozos, abierto);
        QVERIFY(trozos > 150);
    }
    // PONTELLA_VISIBLE=segundos: ocupa de verdad las pantallas, el teclado y el ratón de este PC; el otro equipo es de mentira
    void visible()
    {
        const int segundos = qEnvironmentVariableIntValue("PONTELLA_VISIBLE");
        if (!segundos || !Captura::hay()) QSKIP("solo a propósito: ocupa las pantallas");
        Lado presta, usa;
        casar(presta, usa);
        QStringList hecho;
        Sesion::Piezas pu;
        pu.destino = [&] { return std::make_unique<DestinoFalso>(&hecho, true); };
        std::unique_ptr<Sesion> su;
        connect(&usa.red, &Red::abierta, this, [&] { su = std::make_unique<Sesion>(&usa.red, pu); });
        presta.red.conectar(usa.yo.huella(), Papel::Prestar);
        QTRY_VERIFY(usa.peticion);
        usa.red.enlace()->responder(true);
        QTRY_VERIFY(presta.abierta);
        {
            Sesion s(&presta.red, {});
            probarVisible(s, segundos);
        }
        if (QTest::currentTestFailed()) return;
        presta.red.terminar();
        QTest::qWait(200);
        int dx = 0, dy = 0;
        for (const auto &h : hecho) if (h.startsWith("mover")) { dx += h.section(' ', 1, 1).toInt(); dy += h.section(' ', 2, 2).toInt(); }
        qInfo("movimiento: %lld avisos, suma %d,%d", (long long)hecho.filter("mover").size(), dx, dy);
        QVERIFY(hecho.filter("mover").size() > segundos * 30);
        QVERIFY(qAbs(dx) < 40 && qAbs(dy) < 40); // va y vuelve: no se pierde por el camino
        for (const char *q : {"boton 272 1", "boton 272 0", "tecla 30 1", "tecla 30 0", "rueda -120 0"}) QCOMPARE(hecho.count(QString(q)), 1);
        QCOMPARE(hecho.filter("mando 0").size(), 4); // tres vueltas y el final
        // Nada pulsado en el otro lado
        QHash<QString, int> abajo;
        for (const auto &h : hecho) if (h.startsWith("tecla") || h.startsWith("boton")) abajo[h.section(' ', 0, 1)] += h.endsWith('1') ? 1 : -1;
        for (const int n : abajo) QCOMPARE(n, 0);
    }
    void encajes()
    {
        QCOMPARE(Monitor::encaje({1920, 1080}, {1920, 1080}), QRect(0, 0, 1920, 1080));
        QCOMPARE(Monitor::encaje({1920, 1080}, {1919, 1079}), QRect(0, 0, 1919, 1079));
        QCOMPARE(Monitor::encaje({1280, 800}, {1920, 1080}), QRect(96, 0, 1728, 1080));
        QCOMPARE(Monitor::encaje({1080, 1920}, {1920, 1080}), QRect(656, 0, 607, 1080));
        QCOMPARE(Monitor::encaje({}, {1920, 1080}), QRect(0, 0, 1920, 1080));
        // El segundo del otro, a la derecha del suyo de 1920, queda a la derecha del portátil de 1366; y a la izquierda, a la izquierda
        const Monitor yo{0, 0, 1366, 768, "eDP-1"};
        const QRect r(100, 50, 1366, 768);
        const auto uno = [&](Monitor m, QList<QRect> propios) { return Sitios::alLado({Monitor{0, 0, 1366, 768, "eDP-1"}, m}, r, propios); };
        QCOMPARE(uno({1366, -200, 1920, 1080}, {r}), (QList<QPoint>{{1466, -150}}));
        QCOMPARE(uno({-1920, 0, 1920, 1080}, {r}), (QList<QPoint>{{-1820, 50}}));
        QCOMPARE(uno({0, 768, 1920, 1080}, {r}), (QList<QPoint>{{100, 818}}));
        QCOMPARE(uno({1366, 5000, 1920, 1080}, {r}), (QList<QPoint>{{1466, 718}})); // que se toquen
        QCOMPARE(uno({1366, 0, 1920, 1080}, {r, QRect(1466, 50, 1000, 700)}), (QList<QPoint>{{2466, 50}})); // ese sitio ya está cogido
        QVERIFY(Sitios::firma({yo}) != Sitios::firma({Monitor{0, 0, 1366, 768}}));
        Corral c;
        int n = -1;
        QVERIFY(!c.hay());
        c.poner({QRectF(0, 0, 100, 100), QRectF(100, 0, 100, 50)});
        QCOMPARE(c.mover(-500, 0, &n), QPointF(0, 50));
        QCOMPARE(n, 0);
        QCOMPARE(c.mover(150, -10, &n), QPointF(150, 40));
        QCOMPARE(n, 1);
        QCOMPARE(c.mover(0, 500, &n).y(), 49.);
    }
    void modos_data()
    {
        QTest::addColumn<int>("modo");
        QTest::addColumn<int>("presta");
        QTest::addColumn<int>("propios");
        QTest::addColumn<bool>("llamaQuienPresta");
        QTest::addColumn<QStringList>("abre");
        for (const bool q : {true, false}) {
            const auto t = [q](const char *n) { return qPrintable(QString("%1%2").arg(n, q ? "" : "Alreves")); };
            QTest::newRow(t("extender")) << 0 << 2 << 1 << q << QStringList{"crear 640x480 en 0", "crear 800x600 en 640"};
            QTest::newRow(t("replicarUna")) << 1 << 2 << 1 << q << QStringList{"P0 500x400 en 0"};
            QTest::newRow(t("replicarDos")) << 1 << 2 << 3 << q << QStringList{"P0 500x400 en 0", "P1 500x400 en 500"};
            QTest::newRow(t("mixto")) << 2 << 2 << 2 << q << QStringList{"P0 500x400 en 0", "crear 800x600 en 500"};
            QTest::newRow(t("mixtoConUno")) << 2 << 1 << 1 << q << QStringList{"P0 500x400 en 0"};
            QTest::newRow(t("sinPantalla")) << 1 << 1 << 0 << q << QStringList{};
        }
    }
    void modos()
    {
        QFETCH(int, modo);
        QFETCH(int, presta);
        QFETCH(int, propios);
        QFETCH(bool, llamaQuienPresta);
        QFETCH(QStringList, abre);
        Lado p, u;
        casar(p, u);
        QStringList hecho;
        QString fallo;
        CapturaNula *teclado = nullptr;
        Sesion::Piezas pp, pu;
        pp.monitores = [&] { return QList<Monitor>{{0, 0, 640, 480, "A"}, {640, 0, 800, 600, "B"}}.first(presta); };
        pp.captura = [&] { auto c = std::make_unique<CapturaNula>(); teclado = c.get(); return c; };
        pp.oculta = true;
        pu.monitores = [&] { QList<Monitor> l; for (int i = 0; i < propios; ++i) l << Monitor{i * 500, 0, 500, 400, QString("P%1").arg(i)}; return l; };
        pu.destino = [&] { return std::make_unique<DestinoFalso>(&hecho); };
        std::unique_ptr<Sesion> sp, su;
        connect(&p.red, &Red::abierta, this, [&] { sp = std::make_unique<Sesion>(&p.red, pp); });
        connect(&u.red, &Red::abierta, this, [&] { su = std::make_unique<Sesion>(&u.red, pu); connect(su.get(), &Sesion::fallo, this, [&](const QString &t) { fallo = t; }); });
        auto &llama = llamaQuienPresta ? p : u, &otro = llamaQuienPresta ? u : p;
        llama.red.conectar(otro.yo.huella(), llamaQuienPresta ? Papel::Prestar : Papel::Usar, Modo(modo));
        QTRY_VERIFY(otro.peticion);
        QCOMPARE(otro.red.enlace()->modo(), Modo(modo));
        otro.red.enlace()->responder(true);
        if (abre.isEmpty()) { QTRY_VERIFY(fallo.contains("Prueba a extender")); QTRY_VERIFY(!p.red.enlace()); return; }
        QTRY_VERIFY(sp && sp->alla());
        QCOMPARE(hecho.mid(0, abre.size() + 1), QStringList{QString("abrir %1").arg(abre.size())} + abre);
        QCOMPARE(sp->cuantos(), abre.size());
        QCOMPARE(sp->pantallas().size(), abre.size());
        for (int i = 0; i < abre.size(); ++i) QTRY_VERIFY(hecho.contains(QString("ver %1").arg(i)));
        // La imagen de 500x400 se ve a 600x480: el ratón va más despacio, sin perder nada por el camino
        for (int i = 0; i < 6; ++i) Q_EMIT teclado->mover(1, -1);
        const auto suma = [&] { int x = 0; for (const auto &h : hecho) if (h.startsWith("mover")) x += h.section(' ', 1, 1).toInt(); return x; };
        QTRY_VERIFY(suma() >= (modo ? 4 : 6));
        QTest::qWait(50);
        QVERIFY(suma() == 6 || (modo && suma() < 6));
        QTest::qWait(500);
        QVERIFY(u.red.enlace() && p.red.enlace());
        QCOMPARE(hecho.filter(QRegularExpression("^ver ")).size(), abre.size()); // cada vídeo, una vez
        p.red.terminar();
    }
private:
    // Lo que se ve, en los dos temas y con los dos tamaños: que nada se salga por los lados. Con PONTELLA_CAPTURAS, además, fotos
    // Por dónde pasa el tabulador en la página que se ve
    static QStringList tabulador(Ventana &v)
    {
        QStringList l;
        for (auto *w = v.nextInFocusChain(); w != &v; w = w->nextInFocusChain()) if (w->isVisible() && w->isEnabled() && w->focusPolicy() & Qt::TabFocus) l << (w->accessibleName().isEmpty() ? w->property("text").toString() : w->accessibleName());
        return l;
    }
    void retratar(Ventana &v, const QString &nombre)
    {
        const auto carpeta = qEnvironmentVariable("PONTELLA_CAPTURAS");
        for (const QSize t : {QSize(480, 480), QSize(680, 520)}) {
            v.resize(t);
            QTest::qWait(30);
            for (auto *r : v.findChildren<QScrollArea *>()) if (r->isVisible()) QVERIFY2(r->widget()->width() <= r->viewport()->width(), qPrintable(QString("%1 a %2: %3 en %4").arg(nombre).arg(t.width()).arg(r->widget()->width()).arg(r->viewport()->width())));
            for (auto *w : v.findChildren<QWidget *>()) if (w->isVisible() && w->parentWidget() != &v && (qobject_cast<QLabel *>(w) || qobject_cast<QAbstractButton *>(w))) {
                QVERIFY2(w->parentWidget()->rect().contains(w->geometry()), qPrintable(QString("%1 a %2: se sale «%3»").arg(nombre).arg(t.width()).arg(w->accessibleName())));
                if (nombre.startsWith("en-")) QVERIFY2(!(w->property("text").toString() + w->accessibleName()).contains(QRegularExpression("[áéíóúñ¿¡«»]")), qPrintable(QString("%1: sin traducir «%2»").arg(nombre, w->property("text").toString())));
                QVERIFY2(!w->hasHeightForWidth() || w->height() >= w->heightForWidth(w->width()), qPrintable(QString("%1 a %2: cortado «%3»").arg(nombre).arg(t.width()).arg(w->property("text").toString())));
            }
            if (!carpeta.isEmpty()) for (const bool oscuro : {false, true}) { v.tema(oscuro); QTest::qWait(10); v.grab().save(QString("%1/%2-%3-%4.png").arg(carpeta, nombre, oscuro ? "oscuro" : "claro").arg(t.width())); }
        }
    }
private Q_SLOTS:
    // La aplicación retoma sola la sesión si se cae la red
    void ventanasTrasUnCorte()
    {
        Lado a, b;
        casar(a, b);
        QStringList hecho;
        Sesion::Piezas p;
        p.monitores = [] { return QList<Monitor>{{0, 0, 640, 480, "suyo"}}; };
        p.captura = [] { return std::make_unique<CapturaNula>(); };
        p.destino = [&] { return std::make_unique<DestinoFalso>(&hecho); };
        p.oculta = true;
        QTemporaryDir t;
        p.recibidos = t.path();
        p.portapapeles = true;
        CopiasFalsas ca, cb;
        p.captura = [&] { return std::make_unique<CapturaCopias>(&ca); };
        p.destino = [&] { auto d = std::make_unique<DestinoFalso>(&hecho); d->suyas = &cb; return d; };
        Ventana va(&a.yo, &a.red, p), vb(&b.yo, &b.red, p);
        va.show();
        va.llamar(b.yo.huella(), Papel::Prestar, Modo::Replicar);
        QTRY_VERIFY(b.peticion);
        b.red.enlace()->responder(true);
        QTRY_VERIFY(va.m_sesion && va.m_sesion->alla());
        QCOMPARE(va.m_hojas->currentIndex(), int(Ventana::Conectado));
        va.m_teclado->click(); // lo quitado sigue quitado al volver
        vb.m_copias->click();
        hecho.clear();
        b.peticion = false;
        a.red.enlace()->m_s->abort();
        QTRY_VERIFY(va.m_hojas->currentIndex() == Ventana::Mensaje && va.m_cara == Ventana::Cara::Corte);
        QVERIFY(va.m_barra->isVisible() && !va.m_si->isVisible() && va.m_corte.isValid());
        QTRY_VERIFY(hecho.contains("cerrar") && hecho.contains("abrir 1") && hecho.contains("suyo 640x480 en 0"));
        QTRY_VERIFY(va.m_sesion && va.m_sesion->alla());
        QVERIFY(!b.peticion && !va.m_corte.isValid());
        QVERIFY(!va.m_teclado->isChecked() && va.m_raton->isChecked() && va.m_copias->isChecked() && !vb.m_copias->isChecked() && !vb.m_sesion->copias());
        QTRY_VERIFY(!va.m_sesion->copiasAlli());
        QCOMPARE(va.m_hojas->currentIndex(), int(Ventana::Conectado));
        // Con el otro equipo cerrado, se puede dejar de intentar
        b.red.m_server.close();
        a.red.enlace()->m_s->abort();
        QTRY_VERIFY(va.m_cara == Ventana::Cara::Corte && va.m_hojas->currentIndex() == Ventana::Mensaje);
        QTest::qWait(400);
        QVERIFY(va.m_barra->value() > 0);
        va.m_no->click();
        QTRY_COMPARE(va.m_hojas->currentIndex(), int(Ventana::Inicio));
        QTest::qWait(900);
        QVERIFY(!a.red.enlace() && va.m_hojas->currentIndex() == Ventana::Inicio);
        // Y si falla al llamar, lo dice y deja volver a llamar
        va.llamar(b.yo.huella(), Papel::Prestar, Modo::Replicar);
        QTRY_VERIFY(va.m_cara == Ventana::Cara::Fallo);
        QCOMPARE(va.m_texto->text(), Ventana::porque(Enlace::Fin::Cortado, b.yo.nombre()));
        QVERIFY(va.m_si->isVisible() && va.m_no->isVisible());
        va.m_si->click();
        QCOMPARE(va.m_cara, Ventana::Cara::Llamando);
        QTRY_VERIFY(va.m_cara == Ventana::Cara::Fallo);
    }
    void ventanas_data()
    {
        QTest::addColumn<QString>("deA");
        QTest::addColumn<QString>("deB");
        QTest::addColumn<bool>("ingles");
        QTest::newRow("normal") << "Portátil de Ana" << "PC del salón" << false;
        QTest::newRow("largo") << "PORTATIL-WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" << "<b>El & ordenador</b> grande del despacho" << false;
        QTest::newRow("en") << "Ana's laptop" << "Living room PC" << true;
        QTest::newRow("en-largo") << "LAPTOP-WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" << "The <b>big</b> & old computer in the office" << true;
    }
    // El recorrido entero pulsando botones
    void ventanas()
    {
#ifdef Q_OS_WIN
        QApplication::setFont(QFont("Segoe UI", 9)); // la de verdad: sin pantalla, Qt coge otra más estrecha
#endif
        QFETCH(QString, deA);
        QFETCH(QString, deB);
        QFETCH(bool, ingles);
        const QString con = QString(QTest::currentDataTag()) == "normal" ? "" : QString(QTest::currentDataTag()) + "-";
        const bool corto = !con.contains("largo");
        if (ingles) Idioma::poner("en");
        const auto quita = qScopeGuard([] { delete qApp->findChild<QTranslator *>(); });
        QCOMPARE(Ventana::tr("Conectar"), QString(ingles ? "Connect" : "Conectar"));
        const auto t = [](const char *x) { return Ventana::tr(x); };
        Lado a, b;
        a.yo.m_nombre = deA;
        b.yo.m_nombre = deB;
        QStringList hecho;
        int cuantos = 2;
        CamaraVFalsa *camara = nullptr;
        SonidoFalso *sonido = nullptr;
        ManoFalsa *mano = nullptr;
        Sesion::Piezas piezas;
        piezas.manoPropia = [&] { auto m = std::make_unique<ManoFalsa>(); mano = m.get(); return m; };
        piezas.monitores = [&] { QList<Monitor> l; for (int i = 0; i < cuantos; ++i) l << Monitor{i * 640, 0, 640, 480, QString("suyo%1").arg(i)}; return l; };
        piezas.captura = [] { return std::make_unique<CapturaNula>(); };
        piezas.destino = [&] { return std::make_unique<DestinoFalso>(&hecho); };
        piezas.camaraVirtual = [&] { auto c = std::make_unique<CamaraVFalsa>(); camara = c.get(); return c; };
        piezas.sonidoVirtual = [&] { auto s = std::make_unique<SonidoFalso>(); sonido = s.get(); return s; };
        piezas.oculta = piezas.portapapeles = true;
        CopiasFalsas ca, cb;
        QTemporaryDir copiados;
        QStringList avisos;
        piezas.avisar = [&](const QString &t, const QString &x) { avisos << t + "|" + x; };
        piezas.recibidos = copiados.path() + "/recibidos";
        piezas.destino = [&] { auto d = std::make_unique<DestinoFalso>(&hecho); d->suyas = &ca; return d; };
        piezas.captura = [&] { return std::make_unique<CapturaCopias>(&cb); };
        Actualizador nueva("prueba");
        Ventana va(&a.yo, &a.red, piezas, &nueva), vb(&b.yo, &b.red, piezas);
        // Aparatos de mentira, puestos después para que no se mire cuáles hay de verdad
        vb.m_piezas.camara = [] { return std::make_unique<CamaraFalsa>(); };
        vb.m_piezas.microfono = [] { return std::make_unique<MicrofonoFalso>(); };
        for (auto *v : {&va, &vb}) {
            v->m_camara->addItems({"Logitech C920", "Integrated camera with a rather long name (04f2:b6d9)"});
            v->m_camara->setCurrentIndex(corto ? 0 : 1);
            v->m_cajaCamara->show();
            v->show();
        }
        QVERIFY(va.m_vacio->isVisible() && !va.m_cajaMios->isVisible());
        retratar(va, con + "6-vacio");
        const auto ver = [&](Lado &en, const QByteArray &huella, const QString &nombre, quint16 puerto) { en.red.anotar(QJsonDocument(QJsonObject{{"pontella", 1}, {"id", Red::idDe(huella)}, {"nombre", nombre}, {"sistema", "linux"}, {"puerto", puerto}}).toJson(), QHostAddress("127.0.0.1")); };
        ver(a, b.yo.huella(), deB, b.red.puerto());
        QVERIFY(!va.m_vacio->isVisible() && va.m_cajaOtros->isVisible());
        // La versión nueva
        QVERIFY(!va.m_version.caja->isVisible());
        nueva.m_version = "0.3.0";
        nueva.m_bytes = 100;
        nueva.pasar(Actualizador::Estado::Hay);
        QVERIFY(va.m_version.caja->isVisible() && va.m_version.boton->isVisible());
        retratar(va, con + "0-nueva");
        nueva.m_hecho = 40;
        nueva.pasar(Actualizador::Estado::Bajando);
        QCOMPARE(va.m_version.barra->value(), 400);
        retratar(va, con + "0-bajando");
        nueva.pasar(Actualizador::Estado::Poniendo);
        QVERIFY(!va.m_ir->isEnabled() && !va.m_version.boton->isVisible() && a.red.m_ocupada);
        retratar(va, con + "0-poniendo");
        nueva.fallar(Actualizador::Fallo::Instalar);
        QVERIFY(va.m_ir->isEnabled() && !a.red.m_ocupada);
        retratar(va, con + "0-fallo");
        nueva.pasar(Actualizador::Estado::Nada);
        QVERIFY(!va.m_version.caja->isVisible());
        // Los botones de cada fila dicen de quién son
        const auto pulsar = [](Ventana &v, const QString &t, const QString &voz = {}) { for (auto *q : v.findChildren<QPushButton *>()) if (q->isVisible() && q->text() == t && (voz.isEmpty() || q->accessibleName() == voz)) { if (!QTest::qWaitFor([q] { return q->isEnabled(); }, 2000)) return false; q->click(); return true; } return false; };
        // La dirección a mano solo empareja, y si está mal lo dice sin moverse de ahí
        va.m_direccion->setText("esto no es");
        QVERIFY(pulsar(va, t("Emparejar"), t("Emparejar con esa dirección IP")));
        QVERIFY(va.m_aviso->isVisible() && !a.red.enlace());
        retratar(va, con + "1b-inicio-aviso");
        va.m_direccion->clear();
        QVERIFY(pulsar(va, t("Emparejar"), t("Emparejar con «%1»").arg(Identidad::limpio(deB))));
        QVERIFY(va.m_hojas->currentIndex() == Ventana::Mensaje && va.m_cara == Ventana::Cara::Llamando);
        QTRY_VERIFY(!a.codigo.isEmpty() && !b.codigo.isEmpty());
        QCOMPARE(va.m_codigo->text(), vb.m_codigo->text());
        // Un Intro perdido no acepta nada
        QVERIFY(va.focusWidget() == va.m_no);
        QVERIFY(vb.focusWidget() == vb.m_no);
        QCOMPARE(va.m_texto->textFormat(), Qt::PlainText);
        retratar(va, con + "3-emparejar");
        QVERIFY(pulsar(va, t("Sí, es el mismo")));
        QVERIFY(!va.m_si->isEnabled());
        retratar(va, con + "3b-esperando");
        QVERIFY(pulsar(vb, t("Sí, es el mismo")));
        QTRY_VERIFY(a.emparejado && b.emparejado);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        ver(a, QByteArray(32, 'x'), corto ? ingles ? "Studio laptop" : "Portátil del estudio" : deA, 1234);
        a.yo.guardar({QByteArray(32, 'y'), corto ? ingles ? "Marta's desktop" : "Sobremesa de Marta" : deB, "windows", "127.0.0.1", 1});
        retratar(va, con + "1-inicio");
        {
            const QString uno = a.yo.equipos()[0].nombre, dos = a.yo.equipos()[1].nombre, tres = a.red.vistos()[0].id == Red::idDe(QByteArray(32, 'x')) ? a.red.vistos()[0].nombre : a.red.vistos()[1].nombre;
            const QStringList ip{t("Buscar versiones nuevas"), t("Dirección IP del otro equipo"), t("Emparejar con esa dirección IP")}, lista{t("Olvidar «%1»").arg(uno), t("Conectar con «%1»").arg(uno), t("Olvidar «%1»").arg(dos), t("Conectar con «%1»").arg(dos), t("Emparejar con «%1»").arg(tres)};
            QCOMPARE(tabulador(va), QStringList(t("Cámara que prestas")) + ip + lista);
            va.resize(480, 480);
            QTRY_COMPARE(tabulador(va), QStringList(t("Cámara que prestas")) + lista + ip);
            va.resize(680, 520);
            // La lista se rehace sola y el foco sigue en el mismo equipo
            for (auto *q : va.findChildren<QPushButton *>()) if (q->isVisible() && q->accessibleName() == lista[3]) q->setFocus();
            va.rehacerListas();
            QTRY_VERIFY(va.focusWidget() && va.focusWidget()->isVisible() && va.focusWidget()->accessibleName() == lista[3]);
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        // El tema, el del sistema, también si cambia con la ventana abierta
        Q_EMIT QGuiApplication::styleHints()->colorSchemeChanged(Qt::ColorScheme::Light);
        QCOMPARE(colores().fondo.name(), QString("#f4f7fb"));
        Q_EMIT QGuiApplication::styleHints()->colorSchemeChanged(Qt::ColorScheme::Dark);
        QCOMPARE(colores().fondo.name(), QString("#111926"));
#endif
        // Olvidar pregunta antes, y no deja el foco en el sí
        QVERIFY(pulsar(va, t("Olvidar"), t("Olvidar «%1»").arg(a.yo.equipos()[1].nombre)));
        QVERIFY(va.focusWidget() == va.m_no);
        QCOMPARE(a.yo.equipos().size(), 2);
        retratar(va, con + "8-olvidar");
        QVERIFY(pulsar(va, t("Olvidar")));
        QCOMPARE(a.yo.equipos().size(), 1);
        QCOMPARE(va.m_hojas->currentIndex(), int(Ventana::Inicio));

        // Dirección y modo: solo lo que se puede, y lo que se eligió la última vez
        const auto conectar = [&] { return pulsar(va, t("Conectar"), t("Conectar con «%1»").arg(a.yo.equipos()[0].nombre)); };
        a.red.puede(true, false);
        QVERIFY(conectar());
        QVERIFY(va.m_dir[1]->isVisible() && va.m_dir[1]->isChecked() && !va.m_dir[0]->isVisible());
        QVERIFY(pulsar(va, t("← Volver")));
        a.red.puede(true, true);
        QVERIFY(conectar());
        QVERIFY(va.m_dir[0]->isChecked() && va.m_modo[0]->isChecked() && va.m_modo[0]->isVisible() && !va.m_ultima->isVisible());
        QCOMPARE(tabulador(va), (QStringList{t("Volver"), t("Usar sus monitores"), t("Prestarle los míos"), t("Extender"), t("Replicar"), t("Replicar y extender"), t("Conectar ahora")}));
        const char *const modos[] = {"extender", "replicar", "mixto"};
        for (const int d : {0, 1}) for (int m = 0; m < 3; ++m) {
            va.m_dir[d]->click();
            va.m_modo[m]->click();
            QVERIFY(va.m_dir[d]->isChecked() && va.m_modo[m]->isChecked());
            retratar(va, con + "2-" + (d ? "prestar-" : "usar-") + modos[m]);
        }
        cuantos = 1;
        va.verMesa();
        QVERIFY(va.m_explica->text().contains(ingles ? "You only have one monitor" : "Solo tienes un monitor"));
        retratar(va, con + "2-prestar-mixto-1");
        cuantos = 4;
        va.verMesa();
        retratar(va, con + "2-prestar-mixto-4");
        va.m_dir[0]->click();
        retratar(va, con + "2-usar-mixto-4");
        cuantos = 2;
        QVERIFY(pulsar(va, t("Conectar ahora")));
        QCOMPARE(va.m_cara, Ventana::Cara::Llamando);
        retratar(va, con + "7c-llamando");
        QTRY_VERIFY(b.peticion);
        QCOMPARE(b.red.enlace()->modo(), Modo::Mixto);
        QCOMPARE(b.red.enlace()->papel(), Papel::Prestar);
        QVERIFY(vb.focusWidget() == vb.m_no && !vb.m_si->isEnabled()); // recién salida no se puede aceptar
        QTRY_VERIFY(vb.m_si->isEnabled());
        retratar(vb, con + "4-peticion");
        vb.m_siempre->setChecked(true);
        QVERIFY(pulsar(vb, t("Aceptar")));
        QTRY_VERIFY(a.abierta && b.abierta);
        QVERIFY(b.yo.automatico(a.yo.huella(), Papel::Prestar) && !b.yo.automatico(a.yo.huella(), Papel::Usar));
        // Lo elegido se recuerda, también después de conectar y de volver a abrir la aplicación
        { Identidad otra(a.carpeta.path()); QString e; QVERIFY(otra.preparar(&e)); QCOMPARE(otra.equipos()[0].modo, Modo::Mixto); QCOMPARE(otra.equipos()[0].papel, QString("usar")); }
        QTRY_VERIFY(hecho.contains("ver 0") && hecho.contains("ver 1"));
        // Cámara y micrófono: solo cuando lo dice la sesión
        QVERIFY(!va.m_enUso->isVisible() && !vb.m_enUso->isVisible());
        QTRY_VERIFY(vb.m_sesion->alla());
        QVERIFY(!vb.m_pasar->isVisible() && !va.m_pasar->isVisible());
        retratar(va, con + "5-usa");
        // Quitarle el ratón y el teclado al otro, y que lo sepa
        QVERIFY(va.m_raton->isVisible() && va.m_raton->isChecked() && va.m_teclado->isChecked());
        va.m_raton->click();
        QVERIFY(!va.m_sesion->raton() && va.m_sesion->teclado());
        QTRY_VERIFY(!vb.m_sesion->ratonAlli() && vb.m_sesion->tecladoAlli());
        va.m_teclado->click();
        QTRY_VERIFY(!vb.m_sesion->tecladoAlli());
        vb.m_copias->click();
        QTRY_VERIFY(!va.m_sesion->copiasAlli() && va.m_notaCopias->isVisible());
        retratar(vb, con + "5-presta-sin");
        retratar(va, con + "5-usa-sin-copias");
        vb.m_copias->click();
        QTRY_VERIFY(va.m_sesion->copiasAlli() && !va.m_notaCopias->isVisible() && !vb.m_notaCopias->isVisible());
        // Archivos: uno grande espera, se ve cómo va y se puede cancelar
        {
            QVERIFY(!va.m_cajaArchivos->isVisible());
            const QString uno = copiados.path() + (ingles ? "/Holiday video.mkv" : "/Vídeo de las vacaciones.mkv"), dos = copiados.path() + (corto ? "/Fotos" : "/" + QString(120, 'W'));
            QVERIFY(escribir(uno, "x") && QFile::resize(uno, 130 << 20) && escribir(dos + "/a.txt", "hola"));
            // Cada envío se para a los 100 MB hasta que se le deja seguir: en un equipo rápido acabaría antes de mirarlo
            struct Freno { std::atomic<int> libres = 0; int envio = 0; quint32 id = 0; qint64 leido = 0; };
            const auto freno = std::make_shared<Freno>();
            auto *disco = va.m_sesion->archivos()->m_disco;
            const auto frena = connect(disco, &Disco::leido, disco, [freno](quint32 id, const QByteArray &d, bool) {
                if (id != freno->id) { freno->id = id; freno->leido = 0; ++freno->envio; }
                freno->leido += d.size();
                while (freno->leido >= 100 << 20 && freno->envio > freno->libres) QThread::msleep(5);
            }, Qt::DirectConnection);
            const auto suelta = qScopeGuard([&] { disconnect(frena); freno->libres = 1000; }); // también si algo falla: el hilo tiene que acabar
            ca.archivos({uno, dos});
            QTRY_VERIFY(va.m_espera.boton->isVisible());
            QVERIFY(!vb.m_cajaArchivos->isVisible());
            retratar(va, con + "9-espera");
            QVERIFY(pulsar(va, t("Enviar")));
            QTRY_VERIFY(va.m_sale.barra->value() > 50 && vb.m_llega.barra->value() > 50);
            QVERIFY(va.m_sale.caja->isVisible() && !va.m_espera.caja->isVisible() && vb.m_llega.caja->isVisible());
            QVERIFY(pulsar(vb, t("Cancelar")));
            freno->libres = 1;
            QTRY_VERIFY(!vb.m_llega.caja->isVisible() && va.m_noticia.caja->isVisible() && va.m_espera.caja->isVisible());
            retratar(va, con + "9-cancelado");
            QVERIFY(pulsar(va, t("Enviar")));
            QTRY_VERIFY(vb.m_sesion->archivos()->llega().hecho > 50 << 20); // la barra aún puede tener lo del envío cancelado
            // Las fotos, con la marcha parada en un punto
            for (auto *v : {&va, &vb}) {
                auto *q = v->m_sesion->archivos();
                q->blockSignals(true);
                const auto m = q->m_sale, l = q->m_llega;
                auto &x = m.hay ? q->m_sale : q->m_llega;
                x.hecho = 74 << 20;
                x.porSegundo = 48 << 20;
                v->verArchivos();
                retratar(*v, con + (m.hay ? "9-enviando" : "9-recibiendo"));
                q->m_sale = m;
                q->m_llega = l;
                q->blockSignals(false);
            }
            const int copias = vb.m_sesion->archivos()->vez();
            cb.texto("otra cosa");
            QTRY_VERIFY(vb.m_sesion->archivos()->vez() != copias); // tarda un poco en contarlo
            freno->libres = 2;
            QTRY_VERIFY_WITH_TIMEOUT(vb.m_noticia.boton->isVisible(), 30000);
            retratar(vb, con + "9-aparte");
            QVERIFY(pulsar(vb, t("Ponerlo para pegar")));
            QCOMPARE(cb.rutas().size(), 2);
            QVERIFY(vb.m_noticia.caja->isVisible() && !vb.m_noticia.boton->isVisible());
            QTRY_VERIFY(va.m_sesion->archivos()->aviso() == Archivos::Aviso::Enviado || !va.m_noticia.caja->isVisible());
            retratar(vb, con + "9-listo");
            // El aviso del sistema, solo si ha tardado
            avisos.clear();
            auto *q = vb.m_sesion->archivos();
            q->m_largo = false;
            vb.avisarArchivos();
            QVERIFY(avisos.isEmpty());
            q->m_largo = true;
            vb.avisarArchivos();
            QCOMPARE(avisos.size(), 1);
            QVERIFY(avisos[0].startsWith(t("Listo para pegar") + "|"));
        }
        va.m_raton->click();
        va.m_teclado->click();
        Q_EMIT mano->usada();
        QCOMPARE(va.m_mando->text(), t("Mandas tú: el otro equipo no puede mover nada."));
        retratar(va, con + "5-usa-propio");
        QTRY_VERIFY(!va.m_sesion->propio());
        QTRY_VERIFY(vb.m_sesion->ratonAlli());
        // Se repite hasta que su canal esté abierto
        QTRY_VERIFY((Q_EMIT camara->hacefalta(true), vb.m_usoCamara->isVisible() && va.m_usoCamara->isVisible() && !vb.m_usoMicro->isVisible()));
        QTRY_VERIFY((Q_EMIT sonido->micro(true), vb.m_usoMicro->isVisible() && va.m_usoMicro->isVisible()));
        retratar(va, con + "5-usa-camara");
        vb.m_sesion->cambiar(false);
        QTRY_VERIFY(vb.m_pasar->isVisible());
        retratar(vb, con + "5-presta");
        vb.m_pasar->click();
        QTRY_VERIFY(vb.m_sesion->alla() && !vb.m_pasar->isVisible());
        Q_EMIT camara->hacefalta(false);
        Q_EMIT sonido->micro(false);
        QTRY_VERIFY(!vb.m_enUso->isVisible() && !va.m_enUso->isVisible());
        QVERIFY(pulsar(vb, t("Desconectar")));
        QTRY_VERIFY(!a.red.enlace());
        QTRY_COMPARE(va.m_hojas->currentIndex(), 0);
        // El permiso se ve y se puede quitar
        QTRY_COMPARE(vb.m_hojas->currentIndex(), 0);
        retratar(vb, con + "8-permiso");
        QVERIFY(pulsar(vb, t("Volver a preguntar")));
        QVERIFY(!b.yo.automatico(a.yo.huella(), Papel::Prestar));
        QVERIFY(!pulsar(vb, t("Volver a preguntar")));
        QVERIFY(conectar());
        QVERIFY(va.m_modo[2]->isChecked() && va.m_dir[0]->isChecked() && va.m_ultima->isVisible());
        // Las que dependen de que falle la red, a mano
        va.m_llamando = a.yo.equipos()[0].nombre;
        va.m_ultimo = a.yo.equipos()[0].huella;
        va.m_paraSesion = true;
        va.m_corte.start();
        va.cerrada(Enlace::Fin::Cortado);
        va.m_otraVez.stop();
        va.m_avance.stop();
        va.m_barra->setValue(13000);
        retratar(va, con + "7-reconexion");
        va.m_corte.invalidate();
        va.cerrada(Enlace::Fin::Cortado);
        QCOMPARE(va.m_cara, Ventana::Cara::Fallo);
        retratar(va, con + "7b-error");
        QVERIFY(pulsar(va, t("Volver al inicio")));
        QCOMPARE(va.m_hojas->currentIndex(), int(Ventana::Inicio));
    }
};
int main(int c, char **v)
{
    QApplication a(c, v);
    Pruebas p;
    const int r = QTest::qExec(&p, c, v);
    fflush(nullptr);
    _Exit(r); // por lo mismo que en main.cpp
}
#include "pruebas.moc"
