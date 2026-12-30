#pragma once
// Who this computer is (its own certificate, created on first run) and which peers it is paired with.
#include "monitor.h"
#include <QList>
#include <QObject>
#include <QSslCertificate>
#include <QSslKey>
#include <array>

enum class Role { Lend, Use }; // what this computer does: lend its monitors and keyboard, or use the peer's
inline Role opposite(Role r) { return r == Role::Lend ? Role::Use : Role::Lend; }
inline QString toText(Role r) { return r == Role::Lend ? QStringLiteral("prestar") : QStringLiteral("usar"); }

struct Peer {
    QByteArray fingerprint; // SHA-256 of its certificate: this is what identifies it, not the name
    QString name, system, address;
    quint16 port = 0;
    // Can connect without asking, depending on this computer's role: lending monitors is not giving away control
    std::array<bool, 2> autoAccept = {};
    Mode mode = Mode::Extend;
    QString role = {}; // and what this computer did: prestar, usar; empty if not chosen yet
};

class Identity : public QObject
{
    Q_OBJECT
public:
    explicit Identity(const QString &dir = {}, QObject *parent = nullptr);
    bool prepare(QString *error);
    const QSslCertificate &certificate() const { return m_cert; }
    const QSslKey &key() const { return m_key; }
    QByteArray fingerprint() const { return m_fingerprint; }
    QString dir() const { return m_dir; }
    QString camera() const { return m_camera; } // chosen camera to lend; empty means the first
    void selectCamera(const QString &id) { m_camera = id; saveSettings(); }
    bool checkUpdates() const { return m_checkUpdates; }
    void setCheckUpdates(bool on) { m_checkUpdates = on; saveSettings(); }
    QString language() const { return m_language; } // empty: the system's
    void setLanguage(const QString &code) { m_language = code; saveSettings(); }
    QString name() const { return m_name; }
    bool autoAccept(const QByteArray &fingerprint, Role r) const { const auto *p = peer(fingerprint); return p && p->autoAccept[int(r)]; }
    static QString system();
    static QString peerSystem(const QString &s) { return s == "windows" || s == "macos" || s == "android" ? s : QStringLiteral("linux"); }
    static QString sanitize(const QString &name); // remote name, safe to display

    const QList<Peer> &peers() const { return m_peers; }
    const Peer *peer(const QByteArray &fingerprint) const;
    void save(const Peer &p);
    void forget(const QByteArray &fingerprint);
Q_SIGNALS:
    void changed();

private:
    bool create(QString *error);
    bool writeFile(const QString &name, const QByteArray &data) const;
    void saveList();
    void saveSettings() const;
    QString m_dir, m_name, m_camera;
    bool m_checkUpdates = true;
    QString m_language;
    QSslCertificate m_cert;
    QSslKey m_key;
    QByteArray m_fingerprint;
    QList<Peer> m_peers;
    friend class Tests;
    friend class MacTests;
};
