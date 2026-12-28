#include "actualizador.h"
#include "firma.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <QWinEventNotifier>
#endif

Actualizador::Actualizador(const QString &sistema, QObject *padre) : QObject(padre), m_sistema(sistema)
{
    m_cada.setInterval(24 * 3600 * 1000);
    connect(&m_cada, &QTimer::timeout, this, &Actualizador::mirar);
    m_otra.setSingleShot(true);
    connect(&m_otra, &QTimer::timeout, this, &Actualizador::mirar);
    if (vale()) QDir(carpeta()).removeRecursively(); // lo de la vez anterior
}

QString Actualizador::carpeta() { return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/pontella/actualizacion"; }

QString Actualizador::instalado()
{
    const QString yo = QCoreApplication::applicationFilePath();
#ifdef Q_OS_WIN
    return QFileInfo::exists(QFileInfo(yo).path() + "/unins000.exe") ? QStringLiteral("windows") : QString();
#else
    if (yo != "/usr/bin/pontella" || !QFileInfo::exists("/usr/lib/pontella/pontella-actualizar")) return {};
    QHash<QString, QString> d;
    QFile f("/etc/os-release");
    if (f.open(QIODevice::ReadOnly)) for (const auto &l : QString::fromUtf8(f.readAll()).split('\n')) d[l.section('=', 0, 0)] = l.section('=', 1).remove('"').trimmed();
    if (d["ID"] == "arch" || d["ID_LIKE"].split(' ').contains("arch")) return QStringLiteral("arch");
    const QString u = "ubuntu" + d["VERSION_ID"];
    return d["ID"] == "ubuntu" && (u == "ubuntu24.04" || u == "ubuntu26.04") ? u : QString();
#endif
}

QNetworkReply *Actualizador::pedir(const QString &que)
{
    QNetworkRequest r(QUrl(m_base + que)); // las redirecciones nunca bajan de https a http
    r.setHeader(QNetworkRequest::UserAgentHeader, "Pontella"); // nada de este equipo, ni su versión
    r.setRawHeader("Accept-Encoding", "identity");
    r.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    r.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    r.setTransferTimeout(30000);
    auto *q = m_web.get(r);
    q->setReadBufferSize(1 << 20);
    return q;
}

void Actualizador::buscar(bool si)
{
    if (!vale()) return;
    if (si) { m_cada.start(); mirar(); return; }
    m_cada.stop();
    m_otra.stop();
    if (m_estado == Estado::Hay) pasar(Estado::Nada);
}

void Actualizador::mirar()
{
    if (m_estado == Estado::Bajando || m_estado == Estado::Poniendo) return;
    auto *q = pedir("/latest/download/actualizar.json");
    connect(q, &QNetworkReply::readyRead, q, [q] { if (q->bytesAvailable() > 65536) q->abort(); });
    connect(q, &QNetworkReply::finished, this, [this, q] {
        q->deleteLater();
        if (!m_cada.isActive()) return;
        if (q->error() == QNetworkReply::NoError) { m_fallidas = 0; mirado(q->readAll()); return; }
        // Al encender puede no haber red todavía, y Windows baja el certificado raíz la primera vez que hace falta, pero tarde para esa conexión
        static constexpr int esperas[] = {30, 300, 3600};
        m_otra.start(esperas[std::min(m_fallidas++, 2)] * 1000);
    });
}

// Solo se anuncia lo que lleva una firma buena para este sistema
void Actualizador::mirado(const QByteArray &d)
{
    if (m_estado == Estado::Bajando || m_estado == Estado::Poniendo) return;
    const auto o = QJsonDocument::fromJson(d).object();
    const auto p = o["paquetes"].toObject()[m_sistema].toObject();
    const QString v = o["version"].toString(), n = p["nombre"].toString(), s = p["sha256"].toString(), f = p["firma"].toString();
    const qint64 b = p["bytes"].toInteger();
    static const QRegularExpression bueno(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._+-]{0,150}\\z"));
    if (pontella_version(v.toUtf8().constData()) <= pontella_version(m_actual.toUtf8().constData()) || !bueno.match(n).hasMatch() || b < 1 || b > Tope) return;
    if (!pontella_firma_buena(v.toUtf8().constData(), m_sistema.toUtf8().constData(), s.toUtf8().constData(), f.toUtf8().constData())) { qWarning("la firma de la versión nueva no es buena"); return; }
    m_version = v;
    m_nombre = n;
    m_sha = s;
    m_firma = f;
    m_bytes = b;
    pasar(Estado::Hay);
}

void Actualizador::poner()
{
    if (m_estado != Estado::Hay) return;
    m_fallo = Fallo::Ninguno;
    QDir(carpeta()).removeRecursively();
    QDir().mkpath(carpeta());
    m_f.setFileName(carpeta() + '/' + m_nombre);
    if (!m_f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { fallar(Fallo::Instalar); return; }
    m_suma.reset();
    m_hecho = 0;
    m_baja = pedir("/download/v" + m_version + '/' + m_nombre);
    const auto coger = [this, q = m_baja.data()] {
        const auto d = q->readAll();
        m_hecho += d.size();
        if (m_hecho > m_bytes || m_f.write(d) != d.size()) { q->abort(); return; }
        m_suma.addData(d);
        Q_EMIT cambia();
    };
    connect(m_baja, &QNetworkReply::readyRead, this, coger);
    connect(m_baja, &QNetworkReply::finished, this, [this, q = m_baja.data(), coger] {
        q->deleteLater();
        if (q != m_baja) return; // se ha parado
        if (q->error() == QNetworkReply::NoError) coger();
        m_baja = nullptr;
        m_f.close();
        if (q->error() != QNetworkReply::NoError || m_f.error() != QFile::NoError) fallar(Fallo::Red); else bajado();
    });
    pasar(Estado::Bajando);
}

void Actualizador::parar()
{
    if (m_estado != Estado::Bajando) return;
    auto *q = m_baja.data();
    m_baja = nullptr;
    if (q) q->abort();
    m_f.close();
    QDir(carpeta()).removeRecursively();
    pasar(Estado::Hay);
}

void Actualizador::fallar(Fallo f)
{
    m_fallo = f;
    QDir(carpeta()).removeRecursively();
    pasar(Estado::Hay);
}

void Actualizador::bajado()
{
    if (m_hecho != m_bytes || m_suma.result().toHex() != m_sha.toLatin1()) { fallar(Fallo::Firma); return; }
    pasar(Estado::Poniendo);
    if (m_instala) m_instala(m_f.fileName()); else instalar();
}

void Actualizador::instalada(bool bien)
{
    if (!bien) { fallar(Fallo::Instalar); return; }
    QDir(carpeta()).removeRecursively();
    QCoreApplication::exit(Reabrir);
}

#ifdef Q_OS_WIN
void Actualizador::instalar()
{
    const QString ruta = QDir::toNativeSeparators(m_f.fileName()), con = "/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS /NORESTARTAPPLICATIONS /ACTUALIZAR=si";
    // Abierto sin dejar que nadie lo cambie, se comprueba otra vez y se ejecuta: lo comprobado es lo que se instala
    const HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(ruta.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { fallar(Fallo::Instalar); return; }
    QCryptographicHash s(QCryptographicHash::Sha256);
    QByteArray b(1 << 20, 0);
    for (DWORD n = 0; ReadFile(h, b.data(), DWORD(b.size()), &n, nullptr) && n;) s.addData(QByteArrayView(b.constData(), n));
    if (s.result().toHex() != m_sha.toLatin1()) { CloseHandle(h); fallar(Fallo::Firma); return; }
    SHELLEXECUTEINFOW e{};
    e.cbSize = sizeof e;
    e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    e.lpFile = reinterpret_cast<LPCWSTR>(ruta.utf16());
    e.lpParameters = reinterpret_cast<LPCWSTR>(con.utf16());
    e.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&e) || !e.hProcess) { CloseHandle(h); fallar(Fallo::Instalar); return; }
    // El instalador cierra Pontella y la vuelve a abrir. Si acaba y seguimos aquí, es que no ha podido o no se le ha dado permiso
    auto *fin = new QWinEventNotifier(e.hProcess, this);
    connect(fin, &QWinEventNotifier::activated, this, [this, fin, h, p = e.hProcess] {
        fin->setEnabled(false);
        fin->deleteLater();
        CloseHandle(p);
        CloseHandle(h);
        fallar(Fallo::Instalar);
    });
}
#else
void Actualizador::instalar()
{
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); instalada(false); } });
    connect(p, &QProcess::finished, this, [this, p](int r, QProcess::ExitStatus e) { p->deleteLater(); instalada(e == QProcess::NormalExit && !r); });
    p->start("/usr/bin/pkexec", {"/usr/lib/pontella/pontella-actualizar", m_version, m_sistema, m_firma, m_f.fileName()});
}
#endif
