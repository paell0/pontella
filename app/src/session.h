#pragma once
// What is shared while two computers are connected. Lives between Network::opened and Network::closed.
#include "capture.h"
#include "clipboard.h"
#include "devices.h"
#include "files.h"
#include "local_input.h"
#include "network.h"
#include "target.h"
#include <QSet>
#include <QTimer>
#include <functional>
class DisplayWindow;

class Session : public QObject
{
    Q_OBJECT
public:
    // System pieces can be swapped out in tests
    struct Parts {
        std::function<QList<Monitor>()> monitors = &Capture::monitors;
        std::function<std::unique_ptr<Capture>()> capture = &Capture::create;
        std::function<std::unique_ptr<Target>()> target;
        // Whatever is missing isn't shared
        std::function<std::unique_ptr<AudioOutput>()> speakers;
        std::function<std::unique_ptr<AudioInput>()> microphone;
        std::function<std::unique_ptr<Camera>()> camera;
        std::function<std::unique_ptr<VirtualAudio>()> virtualAudio;
        std::function<std::unique_ptr<VirtualCamera>()> virtualCamera;
        std::function<std::unique_ptr<LocalInput>()> localInput; // on the using side
        bool clipboard = false;
        QString receiveDir = FileTransfer::defaultDir();
        std::function<void(const QString &title, const QString &text)> notify;
        bool fastWifi = false; // disable Wi-Fi power saving while active
        bool mirrorOnly = false;
        bool hidden = false;   // keep windows off-screen
    };
    Session(Network *net, const Parts &p, QObject *parent = nullptr);
    ~Session() override;
    Role role() const { return m_role; }
    QByteArray peerFingerprint() const { return m_peerFp; }
    int monitorCount() const { return int(m_role == Role::Lend ? m_displays.size() : m_mons.size()); }
    Mode mode() const { return m_mode; }
    bool remoteControl() const { return m_remote; } // lender's keyboard and mouse are routed to the peer
    void switchControl(bool remote) { if (m_capture) m_capture->switchControl(remote); }
    // Lender's mouse and keyboard reach the peer if both sides allow it
    void allowInput(bool mouse, bool keyboard);
    bool allowMouse() const { return m_allowMouse; }
    bool allowKeyboard() const { return m_allowKeyboard; }
    bool peerAllowsMouse() const { return m_peerAllows & 1; }
    bool peerAllowsKeyboard() const { return m_peerAllows & 2; }
    void setShareClipboard(bool on);
    bool shareClipboard() const { return m_shareClip; }
    bool peerSharesClipboard() const { return m_peerShareClip; }
    FileTransfer *fileTransfer() const { return m_files.get(); } // null if no clipboard
    bool localInputActive() const { return m_localTimer.isActive(); } // using side touched its own input: its owner is in charge
    bool watchesLocalInput() const { return bool(m_localInput); }
    static constexpr int LocalGraceMs = 3000;                         // how long until control returns to the peer
    bool cameraActive() const { return m_camOn; }
    bool micActive() const { return m_micOn; }
    QList<DisplayWindow *> displays() const { return m_displays; }
Q_SIGNALS:
    void changed();
    void failed(const QString &reason); // already asked to close the connection
private:
    void startLending();
    void showMonitors(const QList<Monitor> &remote);
    void onMouseMoved(int x, int y);
    void startUsing(const QList<Monitor> &l);
    void onData(char t, const QByteArray &d);
    bool isAllowed(char t, quint16 c = 0, bool pressed = true);
    bool mouseAllowed() const { return m_allowMouse && !localInputActive(); }
    bool keyboardAllowed() const { return m_allowKeyboard && !localInputActive(); }
    void updateRules(); // changed: release anything held and notify the peer
    void openChannels();
    void openChannel(const QString &type, int n);
    void attachVideo(Channel *c);
    void attachAudio(Channel *c);
    void attachCamera(Channel *c);
    void attachClipboard(Channel *c);
    void attachFiles(Channel *c);
    static void setWifiFast(bool fast);
    void attachChannel(Channel *c);
    void fail(const QString &reason);
    Network *m_net;
    QPointer<Link> m_link;
    Parts m_parts;
    Role m_role;
    QByteArray m_peerFp;
    Mode m_mode;
    double m_remX = 0, m_remY = 0;
    QList<Monitor> m_mons;
    std::unique_ptr<Capture> m_capture;
    std::unique_ptr<Target> m_target;
    QList<DisplayWindow *> m_displays;
    QPointer<Channel> m_video[Monitor::Max], m_audioCh, m_camCh, m_clipCh, m_filesCh;
    std::unique_ptr<AudioOutput> m_speakers;
    std::unique_ptr<AudioInput> m_mic;
    std::unique_ptr<Camera> m_camera;
    std::unique_ptr<VirtualAudio> m_virtAudio;
    std::unique_ptr<VirtualCamera> m_virtCam;
    std::unique_ptr<Clipboard> m_clipboard;
    std::unique_ptr<FileTransfer> m_files;
    std::shared_ptr<void> m_awake; // on Linux, keeps the screen awake while alive
    std::unique_ptr<LocalInput> m_localInput;
    QTimer m_localTimer;
    QSet<quint16> m_heldKeys, m_heldButtons;
    bool m_allowMouse = true, m_allowKeyboard = true, m_shareClip = true, m_peerShareClip = true;
    int m_peerAllows = 3;
    bool m_paused[Monitor::Max] = {};
    bool m_remote = false, m_closing = false, m_camOn = false, m_micOn = false, m_camDrop = false;
    friend class Tests;
};
