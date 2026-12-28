#include "identidad.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSslSocket>
#include <QStandardPaths>
#include <QSysInfo>
#include <memory>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>

Identidad::Identidad(const QString &carpeta, QObject *padre)
    : QObject(padre), m_carpeta(carpeta.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/pontella" : carpeta)
{
    m_nombre = limpio(QSysInfo::machineHostName());
    if (m_nombre.isEmpty()) m_nombre = tr("Equipo sin nombre");
}

QString Identidad::sistema()
{
#ifdef Q_OS_WIN
    return QStringLiteral("windows");
#else
    return QStringLiteral("linux");
#endif
}

QString Identidad::limpio(const QString &nombre)
{
    QString s;
    for (const QChar c : nombre) {
        if (c.category() == QChar::Other_Format || c.category() == QChar::Other_Control) continue; // nada que cambie el orden del texto
        s += c.isSpace() ? QChar(' ') : c;
        if (s.size() == 40) break;
    }
    return s.trimmed();
}

bool Identidad::escribir(const QString &nombre, const QByteArray &datos) const
{
    QSaveFile f(m_carpeta + '/' + nombre);
    if (!f.open(QIODevice::WriteOnly)) return false;
    // En Windows la carpeta del usuario ya es privada
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    return f.write(datos) == datos.size() && f.commit();
}

template<auto F> struct Libera { template<class T> void operator()(T *p) const { F(p); } };
template<class T, auto F> using Suyo = std::unique_ptr<T, Libera<F>>;

static QByteArray pem(BIO *b)
{
    char *p = nullptr;
    const long n = BIO_get_mem_data(b, &p);
    return QByteArray(p, n);
}

// Certificado firmado por sí mismo: la confianza la da el emparejado, no una autoridad
bool Identidad::crear(QString *error)
{
    const auto falla = [error] { *error = tr("No se ha podido crear la identidad de este equipo."); return false; };
    Suyo<EVP_PKEY, EVP_PKEY_free> k(EVP_EC_gen("P-256"));
    Suyo<X509, X509_free> x(X509_new());
    unsigned char serie[16];
    if (!k || !x || RAND_bytes(serie, sizeof serie) != 1) return falla();
    serie[0] = (serie[0] & 0x7f) | 0x40; // positivo y sin ceros delante
    Suyo<BIGNUM, BN_free> n(BN_bin2bn(serie, sizeof serie, nullptr));
    Suyo<X509_NAME, X509_NAME_free> quien(X509_NAME_new());
    if (!n || !quien || !X509_set_version(x.get(), 2) || !BN_to_ASN1_INTEGER(n.get(), X509_get_serialNumber(x.get()))
        || !X509_gmtime_adj(X509_getm_notBefore(x.get()), -86400L) || !X509_time_adj_ex(X509_getm_notAfter(x.get()), 365 * 30, 0, nullptr)
        || !X509_NAME_add_entry_by_txt(quien.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>("pontella"), -1, -1, 0)
        || !X509_set_subject_name(x.get(), quien.get()) || !X509_set_issuer_name(x.get(), quien.get())
        || !X509_set_pubkey(x.get(), k.get()) || !X509_sign(x.get(), k.get(), EVP_sha256()))
        return falla();
    Suyo<BIO, BIO_free_all> bk(BIO_new(BIO_s_mem())), bx(BIO_new(BIO_s_mem()));
    if (!bk || !bx || !PEM_write_bio_PrivateKey(bk.get(), k.get(), nullptr, nullptr, 0, nullptr, nullptr) || !PEM_write_bio_X509(bx.get(), x.get())) return falla();
    // En un solo archivo, para que nunca quede uno sin el otro
    if (!escribir("identidad.pem", pem(bk.get()) + pem(bx.get()))) { *error = tr("No se puede escribir en %1.").arg(QDir::toNativeSeparators(m_carpeta)); return false; }
    return true;
}

bool Identidad::preparar(QString *error)
{
    // El mismo cifrado en todos los sistemas; el de Windows trata de otra forma las claves y los certificados
    if (QSslSocket::activeBackend() != "openssl" && !QSslSocket::setActiveBackend("openssl")) { *error = tr("Falta OpenSSL. Vuelve a instalar Pontella."); return false; }
    if (!QDir().mkpath(m_carpeta)) { *error = tr("No se puede crear %1.").arg(QDir::toNativeSeparators(m_carpeta)); return false; }
    QFile f(m_carpeta + "/identidad.pem");
    if (!f.exists() && !crear(error)) return false;
    // Si existe pero no se entiende, no se cambia: habría que emparejar otra vez todos los equipos
    const QByteArray d = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    m_cert = QSslCertificate(d, QSsl::Pem);
    m_clave = QSslKey(d, QSsl::Ec, QSsl::Pem);
    if (m_cert.isNull() || m_clave.isNull()) { *error = tr("No se puede leer %1.").arg(QDir::toNativeSeparators(f.fileName())); return false; }
    m_huella = m_cert.digest(QCryptographicHash::Sha256);

    QFile a(m_carpeta + "/ajustes.json");
    if (a.open(QIODevice::ReadOnly)) {
        const auto o = QJsonDocument::fromJson(a.readAll()).object();
        m_camara = o["camara"].toString();
        m_actualizar = o["actualizar"].toBool(true);
    }
    QFile l(m_carpeta + "/equipos.json");
    if (l.open(QIODevice::ReadOnly)) {
        for (const auto &v : QJsonDocument::fromJson(l.readAll()).array()) {
            const auto o = v.toObject();
            // Hasta la 0.2.1 era un sí o no para todo: no se sabe para qué se dio, así que se vuelve a preguntar
            const auto solo = o["automatico"].toArray();
            Equipo e{QByteArray::fromHex(o["huella"].toString().toLatin1()), limpio(o["nombre"].toString()), o["sistema"].toString(), o["direccion"].toString(), quint16(o["puerto"].toInt()), {solo.contains("prestar"), solo.contains("usar")}, Monitor::aModo(o["modo"].toString()), o["papel"].toString()};
            if (e.huella.size() == 32) m_equipos << e;
        }
    }
    return true;
}

void Identidad::guardarAjustes() const
{
    if (!escribir("ajustes.json", QJsonDocument(QJsonObject{{"camara", m_camara}, {"actualizar", m_actualizar}}).toJson())) qWarning("no se han podido guardar los ajustes");
}

const Equipo *Identidad::equipo(const QByteArray &huella) const
{
    for (const auto &e : m_equipos) if (e.huella == huella) return &e;
    return nullptr;
}

void Identidad::guardar(const Equipo &nuevo)
{
    if (nuevo.huella.size() != 32) return;
    bool esta = false;
    for (auto &e : m_equipos) if (e.huella == nuevo.huella) { e = nuevo; esta = true; }
    if (!esta) m_equipos << nuevo;
    guardarLista();
}

void Identidad::olvidar(const QByteArray &huella)
{
    const QByteArray h = huella; // puede venir de la propia lista
    m_equipos.removeIf([&h](const Equipo &e) { return e.huella == h; });
    guardarLista();
}

void Identidad::guardarLista()
{
    QJsonArray a;
    for (const auto &e : m_equipos) {
        QJsonArray solo;
        for (const auto p : {Papel::Prestar, Papel::Usar}) if (e.automatico[int(p)]) solo << aTexto(p);
        a << QJsonObject{{"huella", QString::fromLatin1(e.huella.toHex())}, {"nombre", e.nombre}, {"sistema", e.sistema}, {"direccion", e.direccion}, {"puerto", e.puerto}, {"automatico", solo}, {"modo", Monitor::aTexto(e.modo)}, {"papel", e.papel}};
    }
    if (!escribir("equipos.json", QJsonDocument(a).toJson())) qWarning("no se ha podido guardar la lista de equipos");
    Q_EMIT cambia();
}
