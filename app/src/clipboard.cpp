#include "clipboard.h"
#include <QBuffer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QThreadPool>
#include <QUrl>
#include <QtEndian>
#if defined(PONTELLA_KDE) || defined(PONTELLA_HYPRLAND)
#include <KSystemClipboard>
#endif

static const QString Marker = QStringLiteral("application/x-pontella");
static const QString PrivateRevision = QStringLiteral("application/x-pontella-private-revision");
// What password managers set so entries stay out of clipboard history
static const QString KdeSecretMime = QStringLiteral("x-kde-passwordManagerHint");
static QString winMime(const char *n) { return QStringLiteral("application/x-qt-windows-mime;value=\"%1\"").arg(QLatin1String(n)); }

// KSystemClipboard can use Wayland data control even when our windows have no focus.
#if defined(PONTELLA_KDE) || defined(PONTELLA_HYPRLAND)
static const QMimeData *peekClipboard() { return KSystemClipboard::instance()->mimeData(QClipboard::Clipboard); }
static void setClipboard(QMimeData *m) { KSystemClipboard::instance()->setMimeData(m, QClipboard::Clipboard); }
#else
static const QMimeData *peekClipboard() { return QGuiApplication::clipboard()->mimeData(); }
static void setClipboard(QMimeData *m) { QGuiApplication::clipboard()->setMimeData(m); }
#endif

static QByteArray hashClip(const Clipboard::Clip &c)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    for (const auto &p : c.parts) { for (const auto &d : {p.type.toUtf8(), QByteArray::number(p.data.size()), p.data}) { h.addData(d); h.addData("\n"); } }
    return h.result();
}

Clipboard::Clipboard(ClipboardBackend *backend, QObject *parent) : QObject(parent), m_customBackend(backend), m_backend(backend)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120); // some apps update it several times in a row
    connect(&m_debounce, &QTimer::timeout, this, &Clipboard::read);
    if (backend) { connect(backend, &ClipboardBackend::changed, this, &Clipboard::onChanged); return; }
#if defined(PONTELLA_KDE) || defined(PONTELLA_HYPRLAND)
    connect(KSystemClipboard::instance(), &KSystemClipboard::changed, this, [this](QClipboard::Mode m) { if (m == QClipboard::Clipboard) onChanged(); });
#else
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &Clipboard::onChanged);
#endif
}

void Clipboard::onChanged()
{
    m_copiedMuted = m_muted;
    m_debounce.start();
}

void Clipboard::setMuted(bool on)
{
    if (!on && m_muted && m_backend) m_backend->checkNow(); // while still muted
    m_muted = on;
}

QByteArray Clipboard::pack(const Clip &c)
{
    QJsonArray a;
    for (const auto &p : c.parts) a << QJsonObject{{"tipo", p.type}, {"largo", p.data.size()}};
    const QByteArray j = QJsonDocument(QJsonObject{{"secreto", c.secret}, {"partes", a}}).toJson(QJsonDocument::Compact);
    QByteArray d(4, 0);
    qToLittleEndian(quint32(j.size()), d.data());
    d += j;
    for (const auto &p : c.parts) d += p.data;
    return d;
}

bool Clipboard::unpack(const QByteArray &d, Clip *c)
{
    const quint32 n = d.size() >= 4 ? qFromLittleEndian<quint32>(d.constData()) : 0;
    if (!n || n > d.size() - 4) return false;
    const auto o = QJsonDocument::fromJson(d.mid(4, n)).object();
    c->secret = o["secreto"].toBool();
    qint64 i = 4 + qint64(n);
    for (const auto &q : o["partes"].toArray()) {
        const auto v = q.toObject();
        const qint64 k = v["largo"].toInteger(-1);
        if (k < 0 || k > d.size() - i) return false;
        c->parts << Part{v["tipo"].toString(), d.mid(i, k)};
        i += k;
    }
    return !c->parts.isEmpty();
}

std::unique_ptr<QMimeData> Clipboard::toMime(const Clip &c, const QStringList &paths)
{
    auto m = std::make_unique<QMimeData>();
    bool any = false;
    for (const auto &p : c.parts) {
        if (p.type == "texto") m->setText(QString::fromUtf8(p.data));
        else if (p.type == "html") m->setHtml(QString::fromUtf8(p.data));
        else if (p.type == "png") {
            QImage i;
            if (!i.loadFromData(p.data, "PNG")) continue;
            m->setData("image/png", p.data);
#ifdef Q_OS_WIN
            m->setImageData(i); // almost no Windows app understands PNG
#endif
        } else continue;
        any = true;
    }
    if (!paths.isEmpty()) {
        QList<QUrl> u;
        for (const auto &r : paths) u << QUrl::fromLocalFile(r);
        m->setUrls(u);
        any = true;
    }
    if (!any) return nullptr;
    m->setData(Marker, "1");
    if (c.secret) {
#ifdef Q_OS_WIN
        m->setData(winMime("ExcludeClipboardContentFromMonitorProcessing"), "1");
        for (const char *n : {"CanIncludeInClipboardHistory", "CanUploadToCloudClipboard"}) m->setData(winMime(n), QByteArray(4, 0));
#else
        m->setData(KdeSecretMime, "secret");
#endif
    }
    return m;
}

void Clipboard::read()
{
    if (!m_customBackend) { sendMime(peekClipboard(), m_copiedMuted); return; }
    if (m_backend) m_backend->read([self = QPointer<Clipboard>(this), muted = m_copiedMuted](const QMimeData *m) { if (self) self->sendMime(m, muted || self->m_copiedMuted); });
}

void Clipboard::resend()
{
    if (m_lastHash != m_filesHash) m_lastHash.clear(); // files already track whether they arrived
    m_resend = true;
    read();
}

// Records what was copied and reports whether it should be sent
bool Clipboard::isNew(const QByteArray &h, bool copiedMuted)
{
    m_lastHash = h;
    ++m_changes;
    if (m_muted || copiedMuted) { m_mutedHash = h; return false; }
    if (h == m_mutedHash) return false;
    m_mutedHash.clear();
    return true;
}

void Clipboard::sendMime(const QMimeData *m, bool copiedMuted)
{
    const bool resendNow = std::exchange(m_resend, false);
    if (!m || m->hasFormat(Marker)) return; // empty or placed by Pontella
    bool concealed = false;
#ifdef PONTELLA_HYPRLAND
    concealed = qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(':').contains("Hyprland", Qt::CaseInsensitive)
                && (m->data(KdeSecretMime) == "secret" || m->hasFormat("application/x-keepassxc"));
#endif
    if (concealed || (m->data(KdeSecretMime) == "secret" && !m->hasText() && !m->hasImage() && !m->hasUrls() && !m->hasFormat("image/png"))) {
        // The backend saw a concealed item without exposing its contents. It still supersedes older content,
        // including incoming files, but there is nothing to send.
        const QByteArray revision = m->data(PrivateRevision);
        if (!revision.isEmpty() && revision == m_privateRevision) return; // same item read again on reconnect
        m_privateRevision = revision;
        ++m_seq;
        ++m_changes;
        m_lastHash.clear();
        m_filesHash.clear();
        m_mutedHash.clear();
        Q_EMIT otherContent();
        return;
    }
    const auto urls = m->hasUrls() ? m->urls() : QList<QUrl>();
    QStringList paths;
    QCryptographicHash h(QCryptographicHash::Sha256);
    bool isFiles = !urls.isEmpty(), hasDir = false;
    for (const auto &u : urls) {
        const QFileInfo f(u.toLocalFile());
        if (!(isFiles = u.isLocalFile() && f.exists())) break;
        hasDir = hasDir || f.isDir();
        paths << f.filePath();
        h.addData((f.filePath() + '\n' + QString::number(f.size()) + '\n' + QString::number(f.lastModified().toMSecsSinceEpoch()) + '\n').toUtf8());
    }
    if (isFiles) {
        ++m_seq;
        // We can't tell if a folder's contents changed: copying it again sends it again
        if (h.result() == m_lastHash && (resendNow || !hasDir || m_since.elapsed() < 2000)) return;
        m_since.start();
        m_filesHash = h.result();
        if (isNew(m_filesHash, copiedMuted)) Q_EMIT this->files(paths);
        return;
    }
    Clip c;
    c.secret = m->data(KdeSecretMime) == "secret" || m->hasFormat(winMime("ExcludeClipboardContentFromMonitorProcessing")) || m->hasFormat(winMime("Clipboard Viewer Ignore"));
    QImage image;
    if (m->hasText() && !m->text().isEmpty()) {
        c.parts << Part{"texto", m->text().toUtf8()};
        if (m->hasHtml()) c.parts << Part{"html", m->html().toUtf8()};
    } else if (m->hasFormat("image/png")) c.parts << Part{"png", m->data("image/png")};
    else if (m->hasImage()) image = qvariant_cast<QImage>(m->imageData());
    // Compressing an image can take time: do it off the UI thread
    QThreadPool::globalInstance()->start([self = QPointer<Clipboard>(this), seq = ++m_seq, c, image, copiedMuted]() mutable {
        if (!image.isNull()) {
            QBuffer b;
            b.open(QIODevice::WriteOnly);
            if (image.save(&b, "PNG", 80)) c.parts << Part{"png", b.data()};
        }
        if (c.parts.isEmpty() || c.parts[0].data.isEmpty()) return;
        const auto h = hashClip(c), d = pack(c);
        QMetaObject::invokeMethod(qApp, [self, seq, h, d, copiedMuted] {
            if (!self || seq != self->m_seq || h == self->m_lastHash) return;
            const bool sendIt = self->isNew(h, copiedMuted);
            Q_EMIT self->otherContent();
            if (sendIt && self && d.size() <= MaxSize + (1 << 20)) Q_EMIT self->copied(d);
        }, Qt::QueuedConnection);
    });
}

void Clipboard::applyMime(std::unique_ptr<QMimeData> m)
{
    ++m_changes;
    m_mutedHash.clear();
    if (!m_customBackend) setClipboard(m.release()); else if (m_backend) m_backend->set(std::move(m));
}

void Clipboard::setFiles(const QStringList &paths)
{
    ++m_seq;
    m_lastHash.clear(); // previous content can be copied again
    applyMime(toMime({}, paths));
}

void Clipboard::receive(const QByteArray &d)
{
    QThreadPool::globalInstance()->start([self = QPointer<Clipboard>(this), seq = ++m_seq, d] {
        Clip c;
        if (!unpack(d, &c)) return;
        const auto h = hashClip(c);
        QMetaObject::invokeMethod(qApp, [self, seq, c, h] {
            if (!self || seq != self->m_seq) return;
            auto m = toMime(c);
            if (!m) return;
            self->m_lastHash = h;
            Q_EMIT self->otherContent();
            if (self) self->applyMime(std::move(m));
        }, Qt::QueuedConnection);
    });
}
