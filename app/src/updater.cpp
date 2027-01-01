#include "updater.h"
#include "signature.h"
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

Updater::Updater(const QString &system, QObject *parent) : QObject(parent), m_system(system)
{
    m_daily.setInterval(24 * 3600 * 1000);
    connect(&m_daily, &QTimer::timeout, this, [this] { check(); });
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] { check(); });
    if (available()) QDir(cacheDir()).removeRecursively(); // from the previous run
}

QString Updater::cacheDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/pontella/actualizacion"; }

QString Updater::installedPackage()
{
#ifdef Q_OS_MACOS
    // This local DMG has no signed release channel. Users replace the app manually.
    return {};
#else
    const QString exe = QCoreApplication::applicationFilePath();
#ifdef Q_OS_WIN
    return QFileInfo::exists(QFileInfo(exe).path() + "/unins000.exe") ? QStringLiteral("windows") : QString();
#else
    if (exe != "/usr/bin/pontella" || !QFileInfo::exists("/usr/lib/pontella/pontella-update")) return {};
    QHash<QString, QString> d;
    QFile f("/etc/os-release");
    if (f.open(QIODevice::ReadOnly)) for (const auto &l : QString::fromUtf8(f.readAll()).split('\n')) d[l.section('=', 0, 0)] = l.section('=', 1).remove('"').trimmed();
    if (d["ID"] == "arch" || d["ID_LIKE"].split(' ').contains("arch")) return QStringLiteral("arch");
    const QString u = "ubuntu" + d["VERSION_ID"];
    return d["ID"] == "ubuntu" && (u == "ubuntu24.04" || u == "ubuntu26.04") ? u : QString();
#endif
#endif
}

QNetworkReply *Updater::request(const QString &path)
{
    QNetworkRequest r(QUrl(m_baseUrl + path)); // redirects never downgrade from https to http
    r.setHeader(QNetworkRequest::UserAgentHeader, "Pontella"); // nothing about this computer, not even its version
    r.setRawHeader("Accept-Encoding", "identity");
    r.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    r.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    r.setTransferTimeout(30000);
    auto *q = m_net.get(r);
    q->setReadBufferSize(1 << 20);
    return q;
}

void Updater::setEnabled(bool on)
{
    if (!available()) return;
    if (on) { m_daily.start(); check(); return; }
    m_daily.stop();
    m_retry.stop();
    if (m_state == State::Available) setState(State::Idle);
}

void Updater::checkIfEnabled() { if (m_daily.isActive()) check(); }
void Updater::checkNow() { if (available()) check(true); }

void Updater::check(bool manual)
{
    if (m_state == State::Downloading || m_state == State::Installing) return;
    auto *q = request("/latest/download/update.json");
    connect(q, &QNetworkReply::readyRead, q, [q] { if (q->bytesAvailable() > 65536) q->abort(); });
    connect(q, &QNetworkReply::finished, this, [this, q, manual] {
        q->deleteLater();
        if (!manual && !m_daily.isActive()) return;
        const bool ok = q->error() == QNetworkReply::NoError;
        const auto r = ok ? onManifest(q->readAll()) : CheckResult::Failed;
        if (manual) Q_EMIT checked(r);
        if (ok) { m_failures = 0; m_retry.stop(); return; }
        if (!m_daily.isActive()) return;
        // At boot the network may not be up yet, and Windows downloads the root cert the first time it's needed, too late for that connection
        static constexpr int delays[] = {30, 300, 3600};
        m_retry.start(delays[std::min(m_failures++, 2)] * 1000);
    });
}

// Only announce releases with a valid signature for this system
Updater::CheckResult Updater::onManifest(const QByteArray &d)
{
    if (m_state == State::Downloading || m_state == State::Installing) return CheckResult::Found;
    const auto o = QJsonDocument::fromJson(d).object();
    const auto p = o["paquetes"].toObject()[m_system].toObject();
    const QString v = o["version"].toString(), n = p["nombre"].toString(), s = p["sha256"].toString(), f = p["firma"].toString();
    const qint64 b = p["bytes"].toInteger();
    static const QRegularExpression validName(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9._+-]{0,150}\\z"));
    const auto latest = pontella_version(v.toUtf8().constData());
    if (latest >= 0 && latest <= pontella_version(m_current.toUtf8().constData())) return CheckResult::UpToDate;
    if (latest < 0 || !validName.match(n).hasMatch() || b < 1 || b > MaxBytes) return CheckResult::Failed;
    if (!pontella_verify_signature(v.toUtf8().constData(), m_system.toUtf8().constData(), s.toUtf8().constData(), f.toUtf8().constData())) { qWarning("update: invalid signature"); return CheckResult::Failed; }
    m_version = v;
    m_filename = n;
    m_sha = s;
    m_sig = f;
    m_totalBytes = b;
    setState(State::Available);
    return CheckResult::Found;
}

void Updater::install()
{
    if (m_state != State::Available) return;
    m_error = Error::None;
    QDir(cacheDir()).removeRecursively();
    QDir().mkpath(cacheDir());
    m_file.setFileName(cacheDir() + '/' + m_filename);
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) { fail(Error::Install); return; }
    m_hash.reset();
    m_received = 0;
    m_reply = request("/download/v" + m_version + '/' + m_filename);
    const auto take = [this, q = m_reply.data()] {
        const auto d = q->readAll();
        m_received += d.size();
        if (m_received > m_totalBytes || m_file.write(d) != d.size()) { q->abort(); return; }
        m_hash.addData(d);
        Q_EMIT changed();
    };
    connect(m_reply, &QNetworkReply::readyRead, this, take);
    connect(m_reply, &QNetworkReply::finished, this, [this, q = m_reply.data(), take] {
        q->deleteLater();
        if (q != m_reply) return;
        if (q->error() == QNetworkReply::NoError) take();
        m_reply = nullptr;
        m_file.close();
        if (q->error() != QNetworkReply::NoError || m_file.error() != QFile::NoError) fail(Error::Network); else onDownloaded();
    });
    setState(State::Downloading);
}

void Updater::cancel()
{
    if (m_state != State::Downloading) return;
    auto *q = m_reply.data();
    m_reply = nullptr;
    if (q) q->abort();
    m_file.close();
    QDir(cacheDir()).removeRecursively();
    setState(State::Available);
}

void Updater::fail(Error e)
{
    m_error = e;
    QDir(cacheDir()).removeRecursively();
    setState(State::Available);
}

void Updater::onDownloaded()
{
    if (m_received != m_totalBytes || m_hash.result().toHex() != m_sha.toLatin1()) { fail(Error::Signature); return; }
    setState(State::Installing);
    if (m_installHook) m_installHook(m_file.fileName()); else runInstaller();
}

void Updater::onInstalled(bool ok)
{
    if (!ok) { fail(Error::Install); return; }
    QDir(cacheDir()).removeRecursively();
    QCoreApplication::exit(RestartExitCode);
}

#ifdef Q_OS_WIN
void Updater::runInstaller()
{
    const QString path = QDir::toNativeSeparators(m_file.fileName()), args = "/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS /NORESTARTAPPLICATIONS /ACTUALIZAR=si";
    // Opened without letting anyone modify it, verified again and executed: what was verified is what runs
    const HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { fail(Error::Install); return; }
    QCryptographicHash s(QCryptographicHash::Sha256);
    QByteArray b(1 << 20, 0);
    for (DWORD n = 0; ReadFile(h, b.data(), DWORD(b.size()), &n, nullptr) && n;) s.addData(QByteArrayView(b.constData(), n));
    if (s.result().toHex() != m_sha.toLatin1()) { CloseHandle(h); fail(Error::Signature); return; }
    SHELLEXECUTEINFOW e{};
    e.cbSize = sizeof e;
    e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    e.lpFile = reinterpret_cast<LPCWSTR>(path.utf16());
    e.lpParameters = reinterpret_cast<LPCWSTR>(args.utf16());
    e.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&e) || !e.hProcess) { CloseHandle(h); fail(Error::Install); return; }
    // The installer closes Pontella and relaunches it. If it exits and we're still here, it failed or was denied permission
    auto *done = new QWinEventNotifier(e.hProcess, this);
    connect(done, &QWinEventNotifier::activated, this, [this, done, h, p = e.hProcess] {
        done->setEnabled(false);
        done->deleteLater();
        CloseHandle(p);
        CloseHandle(h);
        fail(Error::Install);
    });
}
#elif defined(Q_OS_MACOS)
void Updater::runInstaller() { fail(Error::Install); }
#else
void Updater::runInstaller()
{
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::ForwardedChannels);
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); onInstalled(false); } });
    connect(p, &QProcess::finished, this, [this, p](int r, QProcess::ExitStatus e) { p->deleteLater(); onInstalled(e == QProcess::NormalExit && !r); });
    p->start("/usr/bin/pkexec", {"/usr/lib/pontella/pontella-update", m_version, m_system, m_sig, m_file.fileName()});
}
#endif
