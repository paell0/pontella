#pragma once
// Busca versiones nuevas y las instala. Se fía de la firma del paquete, no de dónde esté: ver firma.h y ../../docs/building.md
#include <QCryptographicHash>
#include <QFile>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
class QNetworkReply;

class Actualizador : public QObject
{
    Q_OBJECT
public:
    enum class Estado { Nada, Hay, Bajando, Poniendo };
    enum class Fallo { Ninguno, Red, Firma, Instalar };
    static constexpr int Reabrir = 85; // con lo que termina la aplicación para que main vuelva a abrirla
    static constexpr qint64 Tope = 500 << 20;
    explicit Actualizador(const QString &sistema = instalado(), QObject *padre = nullptr);
    static QString instalado(); // con qué paquete: windows, ubuntu24.04, ubuntu26.04, arch; vacío si no se ha instalado con uno
    bool vale() const { return !m_sistema.isEmpty(); }
    void buscar(bool si);  // ahora y cada día
    void poner();          // baja la que hay, la comprueba y la instala
    void parar();          // la descarga
    Estado estado() const { return m_estado; }
    Fallo fallo() const { return m_fallo; }
    QString version() const { return m_version; }
    qint64 hecho() const { return m_hecho; }
    qint64 bytes() const { return m_bytes; }
Q_SIGNALS:
    void cambia();
private:
    void mirar();
    void mirado(const QByteArray &d);
    void bajado();
    void instalar();
    void instalada(bool bien);
    void fallar(Fallo f);
    void pasar(Estado e) { m_estado = e; Q_EMIT cambia(); }
    QNetworkReply *pedir(const QString &que);
    static QString carpeta();

    const QString m_sistema;
    QString m_base = QStringLiteral(PONTELLA_NOVEDADES), m_actual = QStringLiteral(PONTELLA_VERSION);
    QNetworkAccessManager m_web;
    QPointer<QNetworkReply> m_baja;
    QFile m_f;
    QCryptographicHash m_suma{QCryptographicHash::Sha256};
    QTimer m_cada, m_otra; // cada día, y otra vez si no se ha podido
    int m_fallidas = 0;
    Estado m_estado = Estado::Nada;
    Fallo m_fallo = Fallo::Ninguno;
    QString m_version, m_nombre, m_sha, m_firma;
    qint64 m_bytes = 0, m_hecho = 0;
    std::function<void(const QString &ruta)> m_instala; // pruebas
    friend class Pruebas;
};
