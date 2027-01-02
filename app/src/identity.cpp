#include "identity.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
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

Identity::Identity(const QString &dir, QObject *parent)
    : QObject(parent), m_dir(dir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/pontella" : dir)
{
    m_name = sanitize(QSysInfo::machineHostName());
    if (m_name.isEmpty()) m_name = tr("Unnamed computer");
}

QString Identity::system()
{
#ifdef Q_OS_WIN
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QString Identity::sanitize(const QString &name)
{
    QString s;
    for (const QChar c : name) {
        if (c.category() == QChar::Other_Format || c.category() == QChar::Other_Control) continue; // nothing that alters text direction
        s += c.isSpace() ? QChar(' ') : c;
        if (s.size() == 40) break;
    }
    return s.trimmed();
}

bool Identity::writeFile(const QString &name, const QByteArray &data) const
{
    QSaveFile f(m_dir + '/' + name);
    if (!f.open(QIODevice::WriteOnly)) return false;
    // On Windows the user's folder is already private
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    return f.write(data) == data.size() && f.commit();
}

template<auto F> struct Deleter { template<class T> void operator()(T *p) const { F(p); } };
template<class T, auto F> using Owned = std::unique_ptr<T, Deleter<F>>;

static QByteArray bioToPem(BIO *b)
{
    char *p = nullptr;
    const long n = BIO_get_mem_data(b, &p);
    return QByteArray(p, n);
}

// Self-signed certificate: trust comes from pairing, not a CA
bool Identity::create(QString *error)
{
    const auto fail = [error] { *error = tr("This computer's identity could not be created."); return false; };
    Owned<EVP_PKEY, EVP_PKEY_free> k(EVP_EC_gen("P-256"));
    Owned<X509, X509_free> x(X509_new());
    unsigned char serial[16];
    if (!k || !x || RAND_bytes(serial, sizeof serial) != 1) return fail();
    serial[0] = (serial[0] & 0x7f) | 0x40; // positive and without leading zeros
    Owned<BIGNUM, BN_free> n(BN_bin2bn(serial, sizeof serial, nullptr));
    Owned<X509_NAME, X509_NAME_free> subj(X509_NAME_new());
    if (!n || !subj || !X509_set_version(x.get(), 2) || !BN_to_ASN1_INTEGER(n.get(), X509_get_serialNumber(x.get()))
        || !X509_gmtime_adj(X509_getm_notBefore(x.get()), -86400L) || !X509_time_adj_ex(X509_getm_notAfter(x.get()), 365 * 30, 0, nullptr)
        || !X509_NAME_add_entry_by_txt(subj.get(), "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>("pontella"), -1, -1, 0)
        || !X509_set_subject_name(x.get(), subj.get()) || !X509_set_issuer_name(x.get(), subj.get())
        || !X509_set_pubkey(x.get(), k.get()) || !X509_sign(x.get(), k.get(), EVP_sha256()))
        return fail();
    Owned<BIO, BIO_free_all> bk(BIO_new(BIO_s_mem())), bx(BIO_new(BIO_s_mem()));
    if (!bk || !bx || !PEM_write_bio_PrivateKey(bk.get(), k.get(), nullptr, nullptr, 0, nullptr, nullptr) || !PEM_write_bio_X509(bx.get(), x.get())) return fail();
    // In a single file, so one is never left without the other
    if (!writeFile("identity.pem", bioToPem(bk.get()) + bioToPem(bx.get()))) { *error = tr("Cannot write to %1.").arg(QDir::toNativeSeparators(m_dir)); return false; }
    return true;
}

bool Identity::prepare(QString *error)
{
    // Same encryption on all systems; Windows treats keys and certificates differently
    if (QSslSocket::activeBackend() != "openssl" && !QSslSocket::setActiveBackend("openssl")) { *error = tr("OpenSSL is missing. Reinstall Pontella."); return false; }
    if (!QDir().mkpath(m_dir)) { *error = tr("Cannot create %1.").arg(QDir::toNativeSeparators(m_dir)); return false; }
    // Migrate in place, before creating any new credentials. Move the identity last
    // so an interrupted migration can resume. Never combine two different profiles.
    const QDir profile(m_dir);
    if (!profile.exists("identity.pem") && profile.exists("identidad.pem")) {
        const struct { const char *oldName, *newName; } files[] = {
            {"ajustes.json", "settings.json"}, {"equipos.json", "peers.json"},
            {"sitio.json", "layout.json"}, {"camara.json", "camera.json"},
            {"sonido-elegido", "audio-selected"}, {"silencio", "muted"},
            {"identidad.pem", "identity.pem"}
        };
        for (const auto &file : files) {
            const QString from = profile.filePath(file.oldName), to = profile.filePath(file.newName);
            if (!QFile::exists(from)) continue;
            if (QFileInfo(from).isSymLink() || !QFile::rename(from, to)) {
                *error = tr("Cannot write to %1.").arg(QDir::toNativeSeparators(to));
                return false;
            }
        }
    }
    QFile f(m_dir + "/identity.pem");
    if (!f.exists() && !create(error)) return false;
    // If it exists but can't be read, don't overwrite it: every peer would have to be paired again
    const QByteArray d = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    m_cert = QSslCertificate(d, QSsl::Pem);
    m_key = QSslKey(d, QSsl::Ec, QSsl::Pem);
    if (m_cert.isNull() || m_key.isNull()) { *error = tr("Cannot read %1.").arg(QDir::toNativeSeparators(f.fileName())); return false; }
    m_fingerprint = m_cert.digest(QCryptographicHash::Sha256);

    QFile s(m_dir + "/settings.json");
    if (s.open(QIODevice::ReadOnly)) {
        const auto o = QJsonDocument::fromJson(s.readAll()).object();
        m_camera = o["camara"].toString();
        m_checkUpdates = o["actualizar"].toBool(true);
        m_language = o["idioma"].toString();
    }
    QFile l(m_dir + "/peers.json");
    if (l.open(QIODevice::ReadOnly)) {
        for (const auto &v : QJsonDocument::fromJson(l.readAll()).array()) {
            const auto o = v.toObject();
            // Up to 0.2.1 it was an all-or-nothing toggle: we don't know what it was granted for, so ask again
            const auto roles = o["automatico"].toArray();
            Peer p{QByteArray::fromHex(o["huella"].toString().toLatin1()), sanitize(o["nombre"].toString()), o["sistema"].toString(), o["direccion"].toString(), quint16(o["puerto"].toInt()), {roles.contains("prestar"), roles.contains("usar")}, Monitor::toMode(o["modo"].toString()), o["papel"].toString()};
            if (p.fingerprint.size() == 32) m_peers << p;
        }
    }
    return true;
}

void Identity::saveSettings() const
{
    if (!writeFile("settings.json", QJsonDocument(QJsonObject{{"camara", m_camera}, {"actualizar", m_checkUpdates}, {"idioma", m_language}}).toJson())) qWarning("could not save settings");
}

const Peer *Identity::peer(const QByteArray &fingerprint) const
{
    for (const auto &p : m_peers) if (p.fingerprint == fingerprint) return &p;
    return nullptr;
}

void Identity::save(const Peer &updated)
{
    if (updated.fingerprint.size() != 32) return;
    bool found = false;
    for (auto &p : m_peers) if (p.fingerprint == updated.fingerprint) { p = updated; found = true; }
    if (!found) m_peers << updated;
    saveList();
}

void Identity::forget(const QByteArray &fingerprint)
{
    const QByteArray fp = fingerprint; // may come from the list itself
    m_peers.removeIf([&fp](const Peer &p) { return p.fingerprint == fp; });
    saveList();
}

void Identity::saveList()
{
    QJsonArray a;
    for (const auto &p : m_peers) {
        QJsonArray roles;
        for (const auto r : {Role::Lend, Role::Use}) if (p.autoAccept[int(r)]) roles << toText(r);
        a << QJsonObject{{"huella", QString::fromLatin1(p.fingerprint.toHex())}, {"nombre", p.name}, {"sistema", p.system}, {"direccion", p.address}, {"puerto", p.port}, {"automatico", roles}, {"modo", Monitor::toText(p.mode)}, {"papel", p.role}};
    }
    if (!writeFile("peers.json", QJsonDocument(a).toJson())) qWarning("could not save peer list");
    Q_EMIT changed();
}
