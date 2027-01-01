#pragma once
// Copied files and folders, from one peer to another. Sent on a separate channel in chunks, staying only slightly ahead of what
// the peer has written to disk: never loaded whole into memory and never stalls the mouse. Format in ../../docs/protocol.md
#include "channel.h"
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QThread>
#include <atomic>
#include <functional>
#include <memory>

class DiskWorker;

class FileTransfer : public QObject
{
    Q_OBJECT
public:
    static constexpr qint64 AutoMax = 100 << 20; // up to this size it's sent automatically; larger transfers wait for confirmation
    static constexpr int AutoCount = 1000, MaxCount = 1000000, ChunkSize = 128 << 10, MaxInFlight = 4, MaxQueue = 8 << 20;
    struct Entry { QString path, source; qint64 size = 0, mtime = 0; bool isDir = false; };
    struct Summary { int count = 0; QString name; qint64 bytes = 0; }; // how many were copied, and the name of the first
    struct Listing : Summary { QList<Entry> entries; int skipped = 0; bool tooMany = false; };
    struct Progress : Summary { bool active = false; qint64 done = 0, bytesPerSec = 0; };
    enum class Notice { None, Sent, Ready, ReadyAside, Canceled, NoSpace, WriteError, ReadError, Dropped, Disabled, TooMany };

    explicit FileTransfer(const QString &base = defaultDir(), QObject *parent = nullptr);
    ~FileTransfer() override;
    void setChannel(Channel *c, bool ready = false); // null on disconnect
    void setEnabled(bool on);        // otherwise neither sends nor receives
    void offer(const QStringList &paths);
    void clearOffer();
    void sendPending();
    void cancelSend();
    void cancelReceive();
    void pasteAside();               // what arrived after something else was copied here

    bool waiting() const { return m_listing && !m_listing->entries.isEmpty() && !m_sending.active; }
    bool scanning() const { return bool(m_cancelScan); }
    Summary pending() const { return m_listing ? static_cast<Summary>(*m_listing) : Summary(); }
    const Progress &sending() const { return m_sending; }
    const Progress &receiving() const { return m_receiving; }
    Notice notice() const { return m_notice; }
    const Summary &noticeItem() const { return m_noticeItem; }
    bool remoteError() const { return m_remoteError; }
    int skipped() const { return m_skipped; }
    bool wasSlow() const { return m_slow; } // the last arrival took a while: worth a system notification

    static QString defaultDir();
    static void cleanup(const QString &base); // older than a day
    // A name can take 255 UTF-16 units on Windows, but 255 bytes of UTF-8 on Linux and macOS
#ifdef Q_OS_WIN
    static constexpr bool NamesLimitedInBytes = false;
#else
    static constexpr bool NamesLimitedInBytes = true;
#endif
    static QString sanitizeName(const QString &n, bool limitBytes = NamesLimitedInBytes);
    static Listing scan(const QStringList &paths, const std::atomic<bool> &stop);
    std::function<int()> clipboardSeq = [] { return 0; }; // changes every time something is copied
Q_SIGNALS:
    void changed();
    void readyFiles(const QStringList &paths);
    void finished();
private:
    void onMessage(char t, const QByteArray &d);
    void startSending();
    void stopSending(bool notifyPeer);
    void stopReceiving();
    void notify(Notice n, const Summary &s, bool remote = false);
    void updateProgress(Progress &p, qint64 done);
    void sendPacket(char t, quint32 id, const QByteArray &d = {}) const;
    static QByteArray encodeId(quint32 n);

    const QString m_base;
    QPointer<Channel> m_channel;
    QThread m_thread;
    DiskWorker *m_disk;
    std::shared_ptr<Listing> m_listing;         // last copied, while not yet sent
    std::shared_ptr<Listing> m_nextListing;     // copied while something else that was requested is being sent
    std::shared_ptr<std::atomic<bool>> m_cancelScan;
    Progress m_sending, m_receiving;
    QElapsedTimer m_sendClock, m_recvClock;
    QTimer m_refresh;
    Notice m_notice = Notice::None;
    Summary m_noticeItem;
    QStringList m_aside;
    quint32 m_sendId = 0, m_recvId = 0;
    int m_recvSeq = 0, m_skipped = 0;
    bool m_ready = false, m_auto = false, m_autoSending = false, m_enabled = true, m_slow = false, m_remoteError = false;
    friend class Tests;
};

// Reads and writes on its own thread: a slow disk won't stall anything else
class DiskWorker : public QObject
{
    Q_OBJECT
public:
    explicit DiskWorker(const QString &base) : m_base(base) {}
    ~DiskWorker() override { abortReceive(0); }
    std::atomic<qint64> queued = 0; // received bytes not yet started writing
    void startRead(quint32 id, std::shared_ptr<FileTransfer::Listing> l);
    void readChunk(quint32 id);
    void startWrite(quint32 id, qint64 bytes);
    void writeChunk(quint32 id, const QByteArray &d);
    void finishWrite(quint32 id);
    void abortReceive(quint32 id); // 0: whatever is available
Q_SIGNALS:
    void chunkRead(quint32 id, const QByteArray &d, bool eof);
    void readFailed(quint32 id);
    void written(quint32 id, qint64 done);
    void received(quint32 id, const QStringList &paths);
    void writeFailed(quint32 id, bool noSpace);
private:
    bool processBuffer();
    bool openEntry(const QByteArray &header);
    bool closeEntry();
    const QString m_base;
    std::shared_ptr<FileTransfer::Listing> m_listing;
    quint32 m_sendId = 0;
    qsizetype m_index = 0;
    QFile m_inFile;
    qint64 m_remaining = 0;
    quint32 m_recvId = 0;
    QString m_destDir;
    QHash<QString, QString> m_dirs; // its name on the peer, and its path here
    QStringList m_paths;
    QByteArray m_buf;
    QFile m_outFile;
    qint64 m_left = 0, m_mtime = 0, m_done = 0, m_expectedBytes = 0;
    int m_count = 0;
    bool m_inFileOpen = false;
};
