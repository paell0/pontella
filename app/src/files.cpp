#include "files.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>
#include <QtEndian>

enum RejectReason : char { ByUser = 1, NoSpace, DiskError, Disabled };

QString FileTransfer::defaultDir() { return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/pontella/portapapeles"; }

void FileTransfer::cleanup(const QString &base)
{
    for (const auto &v : QDir(base).entryInfoList(QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot)) if (v.lastModified().secsTo(QDateTime::currentDateTime()) > 86400) QDir(v.filePath()).removeRecursively();
}

// Works for both systems: nothing escaping the folder or disallowed by Windows
QString FileTransfer::sanitizeName(const QString &n, bool limitBytes)
{
    QString s;
    for (const QChar c : n) s += c.unicode() < 32 || QStringLiteral("<>:\"/\\|?*").contains(c) ? QChar('_') : c;
    while (s.endsWith('.') || s.endsWith(' ')) s.chop(1);
    // Too long: cut out the middle, keeping the start and the extension, without splitting a character.
    // The limits leave room to number duplicates
    if (s.size() > 200 || (limitBytes && s.toUtf8().size() > 240)) {
        const auto u = s.toStdU32String();
        int units = 0, bytes = 0;
        const auto take = [&](char32_t c, int maxUnits, int maxBytes) {
            const int k = QChar::requiresSurrogates(c) ? 2 : 1, b = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
            if (units + k > maxUnits || (limitBytes && bytes + b > maxBytes)) return false;
            units += k;
            bytes += b;
            return true;
        };
        size_t head = 0, tail = u.size();
        while (tail && take(u[tail - 1], 50, 60)) --tail;
        while (head < tail && take(u[head], 200, 240)) ++head;
        s = QString::fromStdU32String(u.substr(0, head) + u.substr(tail));
    }
    const QString stem = s.section('.', 0, 0).trimmed().toUpper();
    static const QStringList reserved{"CON", "PRN", "AUX", "NUL"};
    if (reserved.contains(stem) || (stem.size() == 4 && (stem.startsWith("COM") || stem.startsWith("LPT")) && stem[3].isDigit())) s.prepend('_');
    return s.isEmpty() ? QStringLiteral("_") : s;
}

// Symlinks inside are not followed: they could point outside what was copied, or loop
FileTransfer::Listing FileTransfer::scan(const QStringList &paths, const std::atomic<bool> &stop)
{
    Listing r;
    QSet<QString> used;
    QList<QPair<QFileInfo, QString>> stack;
    const auto add = [&](const QFileInfo &f, const QString &relPath) {
        if (f.isShortcut() || (!f.isDir() && !f.isFile()) || !f.isReadable()) { ++r.skipped; return; }
        const bool isDir = f.isDir();
        r.entries << Entry{relPath, f.filePath(), isDir ? 0 : f.size(), f.lastModified().toMSecsSinceEpoch(), isDir};
        if (isDir) stack << qMakePair(f, relPath); else r.bytes += f.size();
    };
    for (const auto &q : paths) {
        const QFileInfo f(QDir::cleanPath(q));
        const QString n = sanitizeName(f.fileName().isEmpty() ? f.filePath() : f.fileName()); // "C:/" has no name
        QString unique = n;
        for (int i = 2; used.contains(unique.toLower()); ++i) unique = QStringLiteral("%1 %2").arg(i).arg(n);
        const auto before = r.entries.size();
        add(f, unique);
        if (r.entries.size() == before) continue;
        used << unique.toLower();
        if (!r.count++) r.name = unique;
    }
    while (!stack.isEmpty() && !stop) {
        const auto [d, relPath] = stack.takeLast();
        for (const auto &f : QDir(d.filePath()).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)) {
            if (f.isSymbolicLink() || f.isJunction()) ++r.skipped; else add(f, relPath + '/' + f.fileName());
            if (r.entries.size() > MaxCount) { r.tooMany = true; return r; }
        }
    }
    return r;
}

// Outgoing, on the disk thread. One after another: 4-byte length, JSON header and contents
void DiskWorker::startRead(quint32 id, std::shared_ptr<FileTransfer::Listing> l)
{
    m_inFile.close();
    m_listing = std::move(l);
    m_sendId = id;
    m_index = 0;
    m_remaining = 0;
}

void DiskWorker::readChunk(quint32 id)
{
    if (id != m_sendId || !m_listing) return;
    QByteArray d;
    const auto fail = [&] { startRead(0, nullptr); Q_EMIT readFailed(id); };
    while (d.size() < FileTransfer::ChunkSize) {
        if (m_remaining) {
            const auto b = m_inFile.read(std::min<qint64>(m_remaining, FileTransfer::ChunkSize - d.size()));
            if (b.isEmpty()) { fail(); return; } // shrank since it was copied, or is gone
            d += b;
            m_remaining -= b.size();
            continue;
        }
        m_inFile.close();
        if (m_index == m_listing->entries.size()) break;
        const auto &e = m_listing->entries[m_index++];
        if (!e.isDir) {
            m_inFile.setFileName(e.source);
            if (!m_inFile.open(QIODevice::ReadOnly)) { fail(); return; }
            m_remaining = e.size;
        }
        const auto j = QJsonDocument(e.isDir ? QJsonObject{{"ruta", e.path}, {"carpeta", true}} : QJsonObject{{"ruta", e.path}, {"largo", e.size}, {"fecha", e.mtime}}).toJson(QJsonDocument::Compact);
        QByteArray n(4, 0);
        qToLittleEndian(quint32(j.size()), n.data());
        d += n + j;
    }
    const bool eof = !m_remaining && m_index == m_listing->entries.size();
    if (eof) startRead(0, nullptr);
    Q_EMIT chunkRead(id, d, eof);
}

// Incoming. Nothing the peer sends may escape the folder or exceed the announced size
void DiskWorker::startWrite(quint32 id, qint64 bytes)
{
    abortReceive(0);
    m_recvId = id;
    m_expectedBytes = bytes;
    FileTransfer::cleanup(m_base);
    QDir().mkpath(m_base);
    const QStorageInfo s(m_base);
    if (s.isValid() && s.bytesAvailable() - (200 << 20) < bytes) { abortReceive(id); Q_EMIT writeFailed(id, true); return; }
    auto t = QDateTime::currentMSecsSinceEpoch();
    while (!QDir().mkdir(m_destDir = m_base + '/' + QString::number(t))) if (++t - QDateTime::currentMSecsSinceEpoch() > 1000) { m_destDir.clear(); abortReceive(id); Q_EMIT writeFailed(id, false); return; }
    QFile::setPermissions(m_destDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}

void DiskWorker::writeChunk(quint32 id, const QByteArray &d)
{
    queued -= d.size();
    if (id != m_recvId) return;
    m_buf += d;
    if (!processBuffer()) {
        const bool noSpace = QStorageInfo(m_base).bytesAvailable() < (4 << 20);
        abortReceive(id);
        Q_EMIT writeFailed(id, noSpace);
        return;
    }
    Q_EMIT written(id, m_done);
}

bool DiskWorker::processBuffer()
{
    qsizetype i = 0;
    for (;;) {
        if (m_inFileOpen) {
            const auto n = std::min<qint64>(m_left, m_buf.size() - i);
            if (n && m_outFile.write(m_buf.constData() + i, n) != n) return false;
            i += n;
            m_done += n;
            m_left -= n;
            if (m_left) break;
            if (!closeEntry()) return false;
            continue;
        }
        if (m_buf.size() - i < 4) break;
        const auto n = qFromLittleEndian<quint32>(m_buf.constData() + i);
        if (!n || n > 262144) return false;
        if (m_buf.size() - i - 4 < qsizetype(n)) break;
        if (!openEntry(m_buf.mid(i + 4, n))) return false;
        i += 4 + n;
    }
    m_buf.remove(0, i);
    return true;
}

bool DiskWorker::openEntry(const QByteArray &header)
{
    const auto o = QJsonDocument::fromJson(header).object();
    const QString relPath = o["ruta"].toString(), parent = relPath.section('/', 0, -2);
    if (relPath.isEmpty() || ++m_count > FileTransfer::MaxCount + 1 || (relPath.contains('/') && !m_dirs.contains(parent))) return false;
    const QString d = relPath.contains('/') ? m_dirs[parent] : m_destDir, n = FileTransfer::sanitizeName(relPath.section('/', -1));
    QString r = d + '/' + n;
    for (int i = 2; QFileInfo::exists(r); ++i) r = d + QStringLiteral("/%1 %2").arg(i).arg(n); // two that end up with the same name here
    if (o["carpeta"].toBool()) {
        if (m_dirs.contains(relPath) || !QDir().mkdir(r)) return false;
        m_dirs[relPath] = r;
    } else {
        m_left = o["largo"].toInteger(-1);
        m_mtime = o["fecha"].toInteger();
        if (m_left < 0 || m_left > m_expectedBytes - m_done) return false;
        m_outFile.setFileName(r);
        if (!m_outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return false;
        m_inFileOpen = true;
    }
    if (!relPath.contains('/')) m_paths << r;
    return true;
}

bool DiskWorker::closeEntry()
{
    m_inFileOpen = false;
    const bool ok = m_outFile.flush();
    if (m_mtime > 0) m_outFile.setFileTime(QDateTime::fromMSecsSinceEpoch(m_mtime), QFile::FileModificationTime);
    m_outFile.close();
    return ok;
}

void DiskWorker::finishWrite(quint32 id)
{
    if (id != m_recvId) return;
    if (m_inFileOpen || !m_buf.isEmpty() || m_done != m_expectedBytes || m_paths.isEmpty()) { abortReceive(id); Q_EMIT writeFailed(id, false); return; }
    const auto r = m_paths;
    m_destDir.clear(); // now belongs to the user
    abortReceive(id);
    Q_EMIT received(id, r);
}

void DiskWorker::abortReceive(quint32 id)
{
    if (id && id != m_recvId) return;
    m_outFile.close();
    if (!m_destDir.isEmpty()) QDir(m_destDir).removeRecursively();
    m_destDir.clear();
    m_dirs.clear();
    m_paths.clear();
    m_buf.clear();
    m_inFileOpen = false;
    m_left = m_done = m_expectedBytes = 0;
    m_count = 0;
    m_recvId = 0;
}

FileTransfer::FileTransfer(const QString &base, QObject *parent) : QObject(parent), m_base(base), m_disk(new DiskWorker(base))
{
    m_disk->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_disk, &QObject::deleteLater);
    connect(m_disk, &DiskWorker::chunkRead, this, [this](quint32 id, const QByteArray &d, bool eof) {
        if (id != m_sendId) return;
        if (!d.isEmpty()) sendPacket('b', id, d);
        if (eof) sendPacket('z', id);
    });
    connect(m_disk, &DiskWorker::readFailed, this, [this](quint32 id) {
        if (id != m_sendId) return;
        const Summary s = m_sending;
        m_listing.reset();
        stopSending(true);
        notify(Notice::ReadError, s);
    });
    connect(m_disk, &DiskWorker::written, this, [this](quint32 id, qint64 done) {
        if (id != m_recvId) return;
        updateProgress(m_receiving, done);
        QByteArray d(8, 0);
        qToLittleEndian(done, d.data());
        sendPacket('y', id, d);
    });
    connect(m_disk, &DiskWorker::writeFailed, this, [this](quint32 id, bool noSpace) {
        if (id != m_recvId) return;
        const Summary s = m_receiving;
        sendPacket('n', id, QByteArray(1, noSpace ? NoSpace : DiskError));
        stopReceiving();
        notify(noSpace ? Notice::NoSpace : Notice::WriteError, s);
    });
    connect(m_disk, &DiskWorker::received, this, [this](quint32 id, const QStringList &paths) {
        if (id != m_recvId) return;
        const Summary s = m_receiving;
        sendPacket('l', id);
        m_slow = m_recvClock.elapsed() > 4000;
        m_receiving = {};
        m_recvId = 0;
        // If something else was copied meanwhile, don't overwrite it
        const bool current = clipboardSeq() == m_recvSeq;
        m_aside = current ? QStringList() : paths;
        if (current) Q_EMIT readyFiles(paths);
        notify(current ? Notice::Ready : Notice::ReadyAside, s);
    });
    m_refresh.setSingleShot(true);
    m_refresh.setInterval(150);
    connect(&m_refresh, &QTimer::timeout, this, &FileTransfer::changed);
    m_thread.setObjectName("files");
    m_thread.start();
    QThreadPool::globalInstance()->start([base] { cleanup(base); });
}

FileTransfer::~FileTransfer()
{
    if (m_cancelScan) *m_cancelScan = true;
    m_disk->disconnect(this);
    m_thread.quit();
    m_thread.wait(); // and DiskWorker deletes anything left half-written
}

QByteArray FileTransfer::encodeId(quint32 n)
{
    QByteArray d(4, 0);
    qToLittleEndian(n, d.data());
    return d;
}
void FileTransfer::sendPacket(char t, quint32 id, const QByteArray &d) const { if (m_channel) m_channel->send(t, encodeId(id) + d); }

void FileTransfer::notify(Notice n, const Summary &s, bool remote)
{
    m_remoteError = remote;
    m_notice = n;
    m_noticeItem = s;
    if (n != Notice::Sent) m_skipped = 0;
    Q_EMIT changed();
    Q_EMIT finished();
}

void FileTransfer::updateProgress(Progress &p, qint64 done)
{
    p.done = std::clamp<qint64>(done, p.done, p.bytes);
    const auto ms = (&p == &m_sending ? m_sendClock : m_recvClock).elapsed();
    p.bytesPerSec = ms > 500 ? p.done * 1000 / ms : 0;
    if (!m_refresh.isActive()) m_refresh.start();
}

void FileTransfer::setChannel(Channel *c, bool ready)
{
    m_channel = c;
    m_ready = ready;
    if (c) {
        connect(c, &Channel::message, this, [this, c](char t, const QByteArray &d) { if (c == m_channel) onMessage(t, d); });
        connect(c, &Channel::ready, this, [this, c] { if (c != m_channel) return; m_ready = true; if (m_auto) startSending(); });
        if (ready && m_auto) QMetaObject::invokeMethod(this, [this] { if (m_auto) startSending(); }, Qt::QueuedConnection);
        return;
    }
    if (!m_sending.active && !m_receiving.active) return;
    const Summary s = m_sending.active ? m_sending : m_receiving;
    stopSending(false); // what was being sent goes back to waiting
    stopReceiving();
    notify(Notice::Dropped, s);
}

void FileTransfer::setEnabled(bool on)
{
    m_enabled = on;
    if (on) return;
    stopSending(true);
    if (m_receiving.active) sendPacket('n', m_recvId, QByteArray(1, Disabled));
    stopReceiving();
    clearOffer();
    m_notice = Notice::None;
    Q_EMIT changed();
}

void FileTransfer::clearOffer()
{
    if (m_cancelScan) *m_cancelScan = true;
    m_cancelScan.reset();
    m_nextListing.reset();
    m_auto = false;
    if (!m_sending.active) m_listing.reset(); // and if it's already on the way, let it arrive
    if (m_notice == Notice::Ready || m_notice == Notice::Sent) m_notice = Notice::None;
    Q_EMIT changed();
}

void FileTransfer::offer(const QStringList &paths)
{
    if (!m_enabled) return;
    if (m_sending.active && m_autoSending) stopSending(true); // it was small and something else has already been copied
    clearOffer();
    m_cancelScan = std::make_shared<std::atomic<bool>>(false);
    QThreadPool::globalInstance()->start([self = QPointer<FileTransfer>(this), paths, cancel = m_cancelScan] {
        auto l = std::make_shared<Listing>(scan(paths, *cancel));
        QMetaObject::invokeMethod(qApp, [self, l, cancel] {
            if (!self || *cancel || self->m_cancelScan != cancel) return;
            self->m_cancelScan.reset();
            if (l->tooMany || l->entries.isEmpty()) {
                if (!self->m_sending.active) self->m_listing.reset();
                self->notify(l->tooMany ? Notice::TooMany : Notice::ReadError, *l);
                return;
            }
            if (self->m_sending.active) { self->m_nextListing = l; return; }
            self->m_listing = l;
            self->m_auto = l->bytes <= AutoMax && l->entries.size() <= AutoCount;
            if (self->m_auto) self->startSending(); else Q_EMIT self->changed();
        }, Qt::QueuedConnection);
    });
    Q_EMIT changed();
}

void FileTransfer::sendPending() { if (!waiting()) return; m_auto = true; startSending(); m_autoSending = false; } // what was requested isn't dropped when something else is copied

void FileTransfer::startSending()
{
    if (!m_channel || !m_ready || !m_enabled || !waiting()) { Q_EMIT changed(); return; }
    static quint32 lastId = 0;
    m_sendId = ++lastId;
    m_autoSending = std::exchange(m_auto, false);
    m_sending = {};
    static_cast<Summary &>(m_sending) = *m_listing;
    m_sending.active = true;
    m_skipped = m_listing->skipped;
    m_notice = Notice::None;
    m_sendClock.start();
    sendPacket('o', m_sendId, QJsonDocument(QJsonObject{{"n", m_listing->count}, {"nombre", m_listing->name}, {"bytes", m_listing->bytes}}).toJson(QJsonDocument::Compact));
    QMetaObject::invokeMethod(m_disk, [d = m_disk, id = m_sendId, l = m_listing] { d->startRead(id, l); for (int i = 0; i < MaxInFlight; ++i) d->readChunk(id); });
    Q_EMIT changed();
}

// Keep copied items available in case they are sent again
void FileTransfer::stopSending(bool notifyPeer)
{
    if (!m_sending.active) return;
    if (notifyPeer) sendPacket('x', m_sendId);
    QMetaObject::invokeMethod(m_disk, [d = m_disk] { d->startRead(0, nullptr); });
    m_sending = {};
    m_sendId = 0;
    if (m_nextListing) m_listing = std::exchange(m_nextListing, nullptr);
}

void FileTransfer::stopReceiving()
{
    if (!m_receiving.active) return;
    QMetaObject::invokeMethod(m_disk, [d = m_disk, id = m_recvId] { d->abortReceive(id); });
    m_receiving = {};
    m_recvId = 0;
}

void FileTransfer::cancelSend()
{
    if (!m_sending.active) return;
    const Summary s = m_sending;
    stopSending(true);
    notify(Notice::Canceled, s);
}

void FileTransfer::cancelReceive()
{
    if (!m_receiving.active) return;
    const Summary s = m_receiving;
    sendPacket('n', m_recvId, QByteArray(1, ByUser));
    stopReceiving();
    notify(Notice::Canceled, s);
}

void FileTransfer::pasteAside()
{
    if (m_aside.isEmpty()) return;
    Q_EMIT readyFiles(std::exchange(m_aside, {}));
    m_notice = Notice::Ready;
    Q_EMIT changed();
}

void FileTransfer::onMessage(char t, const QByteArray &m)
{
    if (m.size() < 4) return;
    const auto id = qFromLittleEndian<quint32>(m.constData());
    const QByteArray d = m.mid(4);
    const auto toDisk = [this](auto f) { QMetaObject::invokeMethod(m_disk, f); };
    if (t == 'o') {
        if (!m_enabled) { sendPacket('n', id, QByteArray(1, Disabled)); return; }
        stopReceiving();
        const auto o = QJsonDocument::fromJson(d).object();
        const qint64 bytes = o["bytes"].toInteger(-1);
        if (!id || bytes < 0 || o["n"].toInt() < 1) { sendPacket('n', id, QByteArray(1, DiskError)); return; }
        m_recvId = id;
        m_receiving.active = true;
        m_receiving.count = o["n"].toInt();
        m_receiving.name = sanitizeName(o["nombre"].toString());
        m_receiving.bytes = bytes;
        m_recvSeq = clipboardSeq();
        m_notice = Notice::None;
        m_aside.clear();
        m_recvClock.start();
        toDisk([k = m_disk, id, bytes] { k->startWrite(id, bytes); });
        Q_EMIT changed();
    } else if (id && id == m_recvId) {
        if (t == 'b' && m_disk->queued + d.size() > MaxQueue) { // sends without waiting for writes: would fill up memory
            const Summary s = m_receiving;
            sendPacket('n', id, QByteArray(1, DiskError));
            stopReceiving();
            notify(Notice::WriteError, s);
        } else if (t == 'b') { m_disk->queued += d.size(); toDisk([k = m_disk, id, d] { k->writeChunk(id, d); }); }
        else if (t == 'z') toDisk([k = m_disk, id] { k->finishWrite(id); });
        else if (t == 'x') { const Summary s = m_receiving; stopReceiving(); notify(Notice::Canceled, s); }
    } else if (id && id == m_sendId) {
        if (t == 'y' && d.size() == 8) {
            updateProgress(m_sending, qFromLittleEndian<qint64>(d.constData()));
            toDisk([k = m_disk, id] { k->readChunk(id); });
        } else if (t == 'l') {
            const Summary s = m_sending;
            m_sending = {};
            m_sendId = 0;
            m_listing = std::exchange(m_nextListing, nullptr);
            notify(Notice::Sent, s);
            if (m_listing && m_listing->bytes <= AutoMax && m_listing->entries.size() <= AutoCount) { m_auto = true; startSending(); }
        } else if (t == 'n' && !d.isEmpty()) {
            const Summary s = m_sending;
            stopSending(false);
            notify(d[0] == NoSpace ? Notice::NoSpace : d[0] == DiskError ? Notice::WriteError : d[0] == Disabled ? Notice::Disabled : Notice::Canceled, s, true);
        }
    }
}
