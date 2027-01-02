#pragma once
// One shared clipboard for both computers: text and images. Files go separately (files.h). Format in ../../docs/protocol.md
#include <QElapsedTimer>
#include <QMimeData>
#include <QObject>
#include <QTimer>
#include <QPointer>
#include <functional>
#include <memory>

// System clipboard backend, when Qt's isn't enough
class ClipboardBackend : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    virtual void set(std::unique_ptr<QMimeData> m) = 0;
    virtual void read(std::function<void(const QMimeData *)> done) = 0; // null if empty or placed by Pontella
    virtual void checkNow() {} // emits changed() right away for a copy not noticed yet, if the backend polls
Q_SIGNALS:
    void changed();
};

class Clipboard : public QObject
{
    Q_OBJECT
public:
    explicit Clipboard(ClipboardBackend *backend = nullptr, QObject *parent = nullptr);
    void read(); // sends whatever is currently copied
    void resend(); // fresh connection: what was sent on the previous one may not have arrived
    void setMuted(bool on); // anything copied meanwhile will never be sent, not even later
    void receive(const QByteArray &d);
    void setFiles(const QStringList &paths);
    int changes() const { return m_changes; } // how many times distinct content was copied, here or there
    static constexpr qint64 MaxSize = 100 << 20;

    struct Part { QString type; QByteArray data; };
    struct Clip { bool secret = false; QList<Part> parts; };
    static QByteArray pack(const Clip &c);
    static bool unpack(const QByteArray &d, Clip *c);
    static std::unique_ptr<QMimeData> toMime(const Clip &c, const QStringList &paths = {});
Q_SIGNALS:
    void copied(const QByteArray &d);
    void files(const QStringList &paths);
    void otherContent();
private:
    void onChanged();
    void sendMime(const QMimeData *m, bool copiedMuted);
    bool isNew(const QByteArray &hash, bool copiedMuted);
    void applyMime(std::unique_ptr<QMimeData> m);
    const bool m_customBackend;
    QPointer<ClipboardBackend> m_backend;
    QTimer m_debounce;
    QByteArray m_lastHash; // prevents bounce-back
    QByteArray m_filesHash, m_mutedHash, m_privateRevision;
    QElapsedTimer m_since;
    int m_seq = 0, m_changes = 0;
    bool m_muted = false, m_resend = false;
    bool m_copiedMuted = false; // whether what is copied now was copied while muted: reading it takes a while
};
