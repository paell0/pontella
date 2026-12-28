#include "red.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

static constexpr int MaxPorSaludar = 8, MaxVistos = 64;

bool Red::cercana(const QHostAddress &a)
{
    bool v4 = false;
    const QHostAddress d(a.toIPv4Address(&v4));
    if (!v4) return false;
    // Privadas, la propia máquina, enlace local y las compartidas (RFC 6598), que usan VPN como Tailscale
    static const auto privadas = [] { QList<QPair<QHostAddress, int>> l; for (const char *r : {"10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8", "169.254.0.0/16", "100.64.0.0/10"}) l << QHostAddress::parseSubnet(r); return l; }();
    for (const auto &r : privadas) if (d.isInSubnet(r)) return true;
    // Hay redes locales con direcciones públicas
    static QList<QPair<QHostAddress, int>> propias;
    static QDeadlineTimer hasta(0);
    if (hasta.hasExpired()) {
        propias.clear();
        for (const auto &i : QNetworkInterface::allInterfaces()) for (const auto &e : i.addressEntries()) if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && e.prefixLength() > 0) propias << qMakePair(e.ip(), e.prefixLength());
        hasta.setRemainingTime(10000);
    }
    for (const auto &r : propias) if (d.isInSubnet(r)) return true;
    return false;
}

void Servidor::incomingConnection(qintptr s)
{
    sockaddr_in de{};
    socklen_t n = sizeof de;
    if (!getpeername(s, reinterpret_cast<sockaddr *>(&de), &n) && de.sin_family == AF_INET && Red::cercana(QHostAddress(ntohl(de.sin_addr.s_addr)))) { QSslServer::incomingConnection(s); return; }
#ifdef Q_OS_WIN
    closesocket(s);
#else
    ::close(int(s));
#endif
}

Red::Red(Identidad *yo, QObject *padre) : QObject(padre), m_yo(yo)
{
    connect(&m_server, &QSslServer::pendingConnectionAvailable, this, &Red::llega);
    connect(&m_udp, &QUdpSocket::readyRead, this, &Red::oir);
    m_anuncio.setInterval(2000);
    connect(&m_anuncio, &QTimer::timeout, this, &Red::anunciar);
}

Red::~Red() { if (m_enlace) { m_enlace->disconnect(this); m_enlace->terminar(); } }

bool Red::escuchar(quint16 puerto, bool soloAqui)
{
    m_server.setSslConfiguration(Enlace::cifrado(*m_yo));
    m_server.setHandshakeTimeout(4000);
    return m_server.listen(soloAqui ? QHostAddress(QHostAddress::LocalHost) : QHostAddress(QHostAddress::AnyIPv4), puerto);
}

void Red::llega()
{
    while (auto *s = qobject_cast<QSslSocket *>(m_server.nextPendingConnection())) {
        if (m_porSaludar >= MaxPorSaludar) { s->abort(); s->deleteLater(); continue; }
        auto *e = new Enlace(m_yo, s, puerto(), this);
        ++m_porSaludar;
        auto *cuenta = new QObject(e);
        connect(cuenta, &QObject::destroyed, this, [this] { --m_porSaludar; });
        connect(e, &Enlace::cerrada, e, &QObject::deleteLater);
        connect(e, &Enlace::presentado, this, [this, e, cuenta] {
            delete cuenta;
            // Quien ya está emparejado pasa delante de un desconocido que solo ha pedido emparejarse
            if (m_enlace && !m_ocupada && e->sesion() && m_enlace->entrante() && !m_enlace->sesion() && !m_enlace->confirmado()) m_enlace->terminar(Enlace::Fin::Ocupado);
            if (m_enlace || m_ocupada || (!e->sesion() && !m_sinEmparejar.hasExpired())) { e->terminar(Enlace::Fin::Ocupado); return; }
            if (e->sesion() && !puede(e->papel())) { e->terminar(Enlace::Fin::NoPuede); return; }
            if (e->sesion() && e->otro().huella == m_cortada && e->papel() == m_papelCortado && m_desdeCorte.elapsed() < 60000) e->sinPreguntar();
            adoptar(e);
        });
        connect(e, &Enlace::pideCanal, this, [this, e](const QString &tipo, int n) {
            if (!m_enlace || !m_enlace->entrante() || m_enlace->fase() != Enlace::Fase::Abierta || m_enlace->otro().huella != e->otro().huella) return;
            auto *c = new Canal(e->ceder(), tipo, n, this);
            e->deleteLater();
            Q_EMIT canal(c);
        });
        e->empezar();
    }
}

Canal *Red::abrirCanal(const QString &tipo, int n)
{
    const auto &o = m_enlace->otro();
    return new Canal(m_yo, o.direccion, o.puerto, o.huella, tipo, n, this);
}

void Red::adoptar(Enlace *e)
{
    m_enlace = e;
    m_saliente = !e->entrante();
    connect(e, &Enlace::codigo, this, &Red::codigo);
    connect(e, &Enlace::peticion, this, &Red::peticion);
    connect(e, &Enlace::abierta, this, &Red::abierta);
    connect(e, &Enlace::retardo, this, &Red::retardo);
    connect(e, &Enlace::emparejado, this, [this, e] { m_fallidos = 0; m_enlace = nullptr; e->deleteLater(); Q_EMIT emparejado(e->otro().nombre); });
    connect(e, &Enlace::cerrada, this, [this, e](Enlace::Fin f) {
        if (e->entrante() && !e->sesion()) m_sinEmparejar.setRemainingTime(std::min(5000 << std::min(m_fallidos++, 6), 300000));
        m_cortada = f == Enlace::Fin::Cortado && e->abiertaAlgunaVez() ? e->otro().huella : QByteArray();
        m_papelCortado = e->papel();
        m_desdeCorte.start();
        m_enlace = nullptr; e->deleteLater(); Q_EMIT cerrada(f); });
}

void Red::llamar(Enlace *e)
{
    adoptar(e);
    e->empezar();
}

void Red::emparejar(const QString &direccion, quint16 puerto)
{
    if (!m_enlace) llamar(new Enlace(m_yo, direccion, puerto, {}, Papel::Usar, Modo::Extender, this->puerto(), this));
}

void Red::conectar(const QByteArray &huella, Papel papel, Modo modo)
{
    const auto *q = m_yo->equipo(huella);
    if (m_enlace || !q) return;
    const auto *v = visto(huella);
    llamar(new Enlace(m_yo, v ? v->direccion : q->direccion, v ? v->puerto : q->puerto, huella, papel, modo, puerto(), this));
}

void Red::terminar() { if (m_enlace) m_enlace->terminar(); }

const Visto *Red::visto(const QByteArray &huella) const
{
    const auto i = m_vistos.constFind(idDe(huella));
    return i == m_vistos.cend() ? nullptr : &*i;
}

// --- anuncios: cada dos segundos, un paquete a la red local con el nombre y el puerto
void Red::anunciarse(bool si)
{
    if (!si) { m_anuncio.stop(); m_udp.close(); m_vistos.clear(); Q_EMIT cambianVistos(); return; }
    if (m_anuncio.isActive()) return;
    if (!m_udp.bind(QHostAddress::AnyIPv4, Puerto, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) qWarning("no se pueden oír los anuncios de la red: %s", qPrintable(m_udp.errorString()));
    m_anuncio.start();
    anunciar();
}

QByteArray Red::tarjeta(bool respuesta) const
{
    QJsonObject o{{"pontella", Enlace::Version}, {"id", idDe(m_yo->huella())}, {"nombre", m_yo->nombre()}, {"sistema", Identidad::sistema()}, {"puerto", puerto()}};
    if (respuesta) o["respuesta"] = true;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

void Red::anunciar()
{
    const QByteArray d = tarjeta(false);
    for (const auto &i : QNetworkInterface::allInterfaces()) {
        if (!(i.flags() & QNetworkInterface::IsUp) || !(i.flags() & QNetworkInterface::CanBroadcast) || (i.flags() & QNetworkInterface::IsLoopBack)) continue;
        for (const auto &a : i.addressEntries()) if (!a.broadcast().isNull()) m_udp.writeDatagram(d, a.broadcast(), Puerto);
    }
    const qint64 ya = QDateTime::currentMSecsSinceEpoch();
    if (m_vistos.removeIf([ya](QHash<QString, Visto>::iterator i) { return ya - i->hora > 7000; })) Q_EMIT cambianVistos();
}

void Red::oir()
{
    while (m_udp.hasPendingDatagrams()) {
        const auto d = m_udp.receiveDatagram(2048);
        // Se contesta solo a quien se anuncia: un cortafuegos que no deja entrar anuncios sí suele dejar entrar la respuesta al propio
        if (cercana(d.senderAddress()) && anotar(d.data(), d.senderAddress())) m_udp.writeDatagram(tarjeta(true), d.senderAddress(), quint16(d.senderPort()));
    }
}

bool Red::anotar(const QByteArray &d, const QHostAddress &de)
{
    const auto o = QJsonDocument::fromJson(d).object();
    const int p = o["puerto"].toInt();
    Visto v{o["id"].toString(), Identidad::limpio(o["nombre"].toString()), o["sistema"].toString() == "windows" ? "windows" : "linux", QHostAddress(de.toIPv4Address()).toString(), quint16(p), QDateTime::currentMSecsSinceEpoch()};
    if (o["pontella"].toInt() < 1 || p < 1 || p > 65535 || v.id.size() != 16 || v.nombre.isEmpty() || v.id == idDe(m_yo->huella())) return false;
    const auto i = m_vistos.constFind(v.id);
    if (i == m_vistos.cend() && m_vistos.size() >= MaxVistos) return false;
    const bool nuevo = i == m_vistos.cend() || i->nombre != v.nombre || i->direccion != v.direccion || i->puerto != v.puerto;
    m_vistos.insert(v.id, v);
    if (nuevo) Q_EMIT cambianVistos();
    return !o["respuesta"].toBool();
}
