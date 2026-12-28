#include "aviso.h"
#include "idioma.h"
#include "ventana.h"
#ifdef Q_OS_WIN
#include "virtuales_win.h"
#endif
#include <QApplication>
#include <cstdio>
#include <cstdlib>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QProcess>
#include <QTextStream>

struct Textos { Q_DECLARE_TR_FUNCTIONS(Textos) };

static int pontella(QApplication &a)
{
    QApplication::setApplicationName("Pontella");
    QGuiApplication::setDesktopFileName("io.github.paell0.Pontella");
    QApplication::setApplicationVersion(PONTELLA_VERSION);
    // El idioma va antes que lo demás: la ayuda también se traduce
    const auto args = QCoreApplication::arguments();
    QString idioma;
    for (int i = 1; i < args.size(); ++i) for (const QString o : {"--idioma", "--lang"}) {
        if (args[i] == o) idioma = args.value(i + 1);
        else if (args[i].startsWith(o + '=')) idioma = args[i].mid(o.size() + 1);
    }
    Idioma::poner(idioma);
    QCommandLineParser p;
    p.addHelpOption();
    p.addVersionOption();
    const QCommandLineOption carpeta("carpeta", Textos::tr("Pruebas: dónde guardar la identidad y los equipos."), Textos::tr("ruta")), puerto("puerto", Textos::tr("Pruebas: puerto en el que escuchar."), "n", QString::number(Red::Puerto));
    const QCommandLineOption oculto("oculto", Textos::tr("Pruebas: ventanas fuera de la vista y sin tocar el teclado ni el ratón."));
    const QCommandLineOption comprobar({"comprobar", "check"}, Textos::tr("Dice qué puede hacer este equipo y termina."));
    const QCommandLineOption cualIdioma({"idioma", "lang"}, Textos::tr("Idioma de la aplicación, en vez del idioma del sistema: es o en."), "es|en");
    p.addOptions({carpeta, puerto, oculto, comprobar, cualIdioma});
    p.process(a);

    Identidad yo(p.value(carpeta));
    if (p.isSet(comprobar)) {
        if (QSslSocket::activeBackend() != "openssl") QSslSocket::setActiveBackend("openssl");
        QTextStream dice(stdout);
        dice << Textos::tr("cifrado: ") << (QSslSocket::supportsSsl() ? QSslSocket::activeBackend() + ", " + QSslSocket::sslLibraryVersionString() : Textos::tr("no")) << "\n" << Textos::tr("prestar monitores: ") << (Captura::hay() ? Textos::tr("sí") : Textos::tr("no"));
        const bool usa = Destino::hay();
        dice << "\n" << Textos::tr("usar los de otro: ") << (!usa ? Textos::tr("no") : Destino::crear(yo.carpeta())->permiso() ? Textos::tr("sí") : Textos::tr("falta el permiso del sistema: hay que instalarlo, no solo abrirlo")) << Qt::endl;
#ifdef Q_OS_WIN
        dice << Textos::tr("crear pantallas nuevas: ") << (Virtuales::hay() ? Textos::tr("sí") : Textos::tr("no, falta el servicio; solo replicar")) << Qt::endl;
#endif
        return 0;
    }
    QString error;
    if (!yo.preparar(&error)) { QMessageBox::critical(nullptr, "Pontella", error); return 1; }
    Red red(&yo);
    if (!red.escuchar(p.value(puerto).toUShort())) {
        QMessageBox::critical(nullptr, "Pontella", Textos::tr("Pontella ya está abierto, u otro programa usa el puerto %1.").arg(p.value(puerto)));
        return 1;
    }
    red.puede(Captura::hay(), Destino::hay());
    red.anunciarse(true);
    Sesion::Piezas piezas;
    piezas.destino = [&yo] { return Destino::crear(yo.carpeta()); };
    piezas.oculta = p.isSet(oculto);
    if (!piezas.oculta) {
        piezas.altavoces = &Altavoces::crear;
        piezas.microfono = &Microfono::crear;
        piezas.camara = [&yo] { return Camara::crear(yo.camara()); };
        piezas.sonidoVirtual = [&yo] { return SonidoVirtual::crear(yo.carpeta()); };
        piezas.camaraVirtual = [&yo] { return CamaraVirtual::crear(yo.carpeta()); };
        piezas.manoPropia = &ManoPropia::crear;
        piezas.portapapeles = piezas.wifiRapido = true;
        piezas.avisar = &avisarSistema;
    }
    if (piezas.oculta) piezas.captura = [] { return std::make_unique<CapturaNula>(); };
    Actualizador nueva(piezas.oculta ? QString() : Actualizador::instalado());
    Ventana w(&yo, &red, piezas, &nueva);
    nueva.buscar(yo.actualizar());
    w.show();
    return a.exec();
}

int main(int c, char **v)
{
    QApplication a(c, v);
    const QString yo = QCoreApplication::applicationFilePath(); // antes: al actualizar, el archivo que se está ejecutando ya es otro
    const int r = pontella(a);
    if (r == Actualizador::Reabrir) QProcess::startDetached(yo, QCoreApplication::arguments().mid(1)); // ya está la nueva
#ifdef PONTELLA_KDE
    // Todo lo nuestro ya está cerrado. KGuiAddons (6.33) se queda colgado al destruir su portapapeles: no se le deja
    fflush(nullptr);
    _Exit(r);
#endif
    return r;
}
