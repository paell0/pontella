#pragma once
// Receives frames of a virtual display over PipeWire and encodes them. Drops intermediate frames if behind.
#include "devices.h"
#include <QByteArray>
#include <QObject>
#include <QSize>
#include <condition_variable>
#include <mutex>
#include <thread>
struct pw_thread_loop;
struct pw_context;
struct pw_core;
struct pw_stream;
struct spa_pod;
struct spa_meta;

class PwVideo : public QObject
{
    Q_OBJECT
public:
    enum class Memory { Shared, LinearDmaBuf };
    PwVideo(quint32 node, QSize size, bool existing = false, QObject *parent = nullptr, Memory memory = Memory::Shared); // existing: it sets its own size and rate
    ~PwVideo() override;
    bool valid() const { return m_stream; }
    void setActive(bool on); // starts (with a keyframe) or pauses encoding; the display keeps existing
    void setPaused(bool on);
    void onProcess();        // from PipeWire, on its thread
    void onFormat(quint32 id, const spa_pod *p);
    // GNOME sends the cursor separately: version 50 sends no new frames when only the cursor moves
    struct Cursor { bool visible = false; int x = 0, y = 0, dx = 0, dy = 0, w = 0, h = 0; std::vector<uint8_t> bitmap; }; // premultiplied RGBA
    static void drawCursor(std::vector<uint8_t> &bgrx, QSize size, const Cursor &c);
Q_SIGNALS:
    void packet(bool keyframe, const QByteArray &h264);
    void failed(const QString &reason);
    void disconnected(); // GNOME stops delivering frames if the monitor changes resolution: request it again
private:
    void run();
    bool readCursor(const spa_meta *m);
    QSize m_size, m_lastSize; // guarded by m_mu; the first is only modified on the PipeWire thread
    pw_thread_loop *m_loop = nullptr;
    pw_context *m_ctx = nullptr;
    pw_core *m_core = nullptr;
    pw_stream *m_stream = nullptr;
    struct Listener;
    std::unique_ptr<Listener> m_listener;
    std::mutex m_mu;
    std::condition_variable m_ready;
    std::vector<uint8_t> m_lastFrame, m_workFrame; // BGRx, no row padding
    Cursor m_cursor;
    bool m_started = false; // PipeWire thread only
    bool m_dirty = false, m_active = false, m_paused = false, m_keyframe = false, m_stop = false;
    std::thread m_worker;
};
