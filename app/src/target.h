#pragma once
// What the USING computer does: creates virtual displays (or mirrors its own), encodes them and moves its keyboard and mouse.
#include "monitor.h"
#include <QObject>
#include <memory>
class ClipboardBackend;

class Target : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    static bool available();
    static std::unique_ptr<Target> create(const QString &dir);
    virtual bool hasPermission() = 0;
    // Named ones already exist and are mirrored: they go first. The rest are created
    virtual bool open(const QList<Monitor> &l, QString *error) = 0;
    virtual void close() = 0;
    virtual void startVideo(int n) = 0;         // start fresh with a keyframe
    virtual void stopVideo(int n) = 0;
    virtual void setPaused(int n, bool on) = 0; // the network can't keep up
    virtual void movePointer(int dx, int dy) = 0;
    virtual void mouseButton(quint16 evdev, bool pressed) = 0;
    virtual void mouseWheel(int v, int h) = 0;  // 120 per step, as on Windows; up and right are positive
    virtual void keyEvent(quint16 evdev, bool pressed) = 0;
    virtual void setControl(bool here) = 0;     // the peer's keyboard and mouse are here
    // Moving the pointer on entry requires a separate mouse grant.
    virtual void setRemoteInput(bool here, bool mouse) { if (!here || mouse) setControl(here); }
    virtual void setCompatibleEncode(bool) {} // Baseline H.264 for a peer that cannot decode Main/High
    virtual ClipboardBackend *clipboardBackend() { return nullptr; } // if the clipboard runs on its own; valid until close()
Q_SIGNALS:
    void packet(int n, bool keyframe, const QByteArray &h264);
    void cursor(int x, int y, bool visible);
#ifdef Q_OS_MACOS
    void systemAudio(const QByteArray &pcm); // ScreenCaptureKit delivers it with the first display
#endif
    void lost(const QString &reason);
};
