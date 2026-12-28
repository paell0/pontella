#pragma once
// Encuentra otros equipos en la red local y lleva la conexión con uno de ellos.
#include "canal.h"
#include "enlace.h"
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QSslServer>
#include <QUdpSocket>

struct Visto { // anunciado por la red: sin comprobar, solo sirve para saber a dónde llamar
    QString id, nombre, sistema, direccion;
    quint16 puerto = 0;
    qint64 hora = 0;
};

// Lo de fuera de la red local se cuelga antes de empezar a hablar
class Servidor : public QSslServer
{
protected:
    void incomingConnection(qintptr s) override;
};

class Red : public QObject
{
    Q_OBJECT
public:
    static constexpr quint16 Puerto = 47810;
    explicit Red(Identidad *yo, QObject *padre = nullptr);
    ~Red() override;
    bool escuchar(quint16 puerto = Puerto, bool soloAqui = false); // soloAqui: pruebas, sin salir del equipo
    quint16 puerto() const { return m_server.serverPort(); }
    void anunciarse(bool si);
    QList<Visto> vistos() const { return m_vistos.values(); }
    const Visto *visto(const QByteArray &huella) const;
    static bool cercana(const QHostAddress &a); // de una red privada o de las de este equipo
    static QString idDe(const QByteArray &huella) { return QString::fromLatin1(huella.left(8).toHex()); }

    void emparejar(const QString &direccion, quint16 puerto);
    void conectar(const QByteArray &huella, Papel papel, Modo modo = Modo::Extender);
    void terminar();
    Enlace *enlace() const { return m_enlace; }
    bool ultimaSaliente() const { return m_saliente; }
    Canal *abrirCanal(const QString &tipo, int n); // con la sesión abierta y habiendo llamado este equipo
    void puede(bool prestar, bool usar) { m_presta = prestar; m_usa = usar; }
    void ocupar(bool si) { m_ocupada = si; } // mientras se actualiza no entra nadie
    bool puede(Papel p) const { return p == Papel::Prestar ? m_presta : m_usa; }

Q_SIGNALS:
    void cambianVistos();
    void codigo(const QString &n);
    void emparejado(const QString &nombre);
    void peticion();
    void abierta();
    void retardo(double ms);
    void cerrada(Enlace::Fin f);
    void canal(Canal *c); // entrante, del equipo con el que hay sesión

private:
    void llega();
    void adoptar(Enlace *e);
    void llamar(Enlace *e);
    void anunciar();
    void oir();
    bool anotar(const QByteArray &d, const QHostAddress &de); // cierto si hay que contestarle
    QByteArray tarjeta(bool respuesta) const;

    Identidad *m_yo;
    Servidor m_server;
    QUdpSocket m_udp;
    QTimer m_anuncio;
    QHash<QString, Visto> m_vistos;
    QPointer<Enlace> m_enlace;
    int m_porSaludar = 0;
    bool m_presta = true, m_usa = true, m_saliente = false, m_ocupada = false;
    // Una sesión cortada sin querer se retoma sin volver a preguntar durante un minuto
    QByteArray m_cortada;
    Papel m_papelCortado = Papel::Usar;
    QElapsedTimer m_desdeCorte;
    // Cualquiera de la red puede pedir emparejarse: a cada intento fallido se espera más antes de volver a molestar
    int m_fallidos = 0;
    QDeadlineTimer m_sinEmparejar;
    friend class Pruebas;
};
