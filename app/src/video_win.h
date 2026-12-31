#pragma once
// Captures what is shown on a local Windows monitor and encodes it, on its own thread
#include <QByteArray>
#include <QMutex>
#include <QObject>
#include <QSize>
#include <atomic>
#include <thread>

class WinVideo : public QObject
{
    Q_OBJECT
public:
    WinVideo(const QString &monitor, QSize size = {}, bool baseline = false); // "\\.\DISPLAY5"; without size, uses whatever it has at the moment
    ~WinVideo() override;
    void setActive(bool on) { m_keyframe = on; m_active = on; }
    void setPaused(bool on) { m_paused = on; }
Q_SIGNALS:
    void packet(bool keyframe, const QByteArray &h264); // from the other thread
    void pointer(int x, int y, bool visible);
private:
    void run();
    void queuePacket(bool keyframe, const QByteArray &h264);
    void flushPacket();
    const QString m_monitor;
    const QSize m_size;
    const bool m_baseline;
    std::atomic<bool> m_stop = false, m_active = false, m_paused = false, m_keyframe = false;
    std::thread m_thread;
    QMutex m_out;
    QByteArray m_pending, m_follow;
    bool m_pendingKey = false, m_followKey = false, m_posted = false;
};
